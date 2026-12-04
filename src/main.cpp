#include <Arduino.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <time.h>
#include "Config.h"
#include "DisplayRenderer.h"
#include "FrameBuffer.h"
#include "RemoteUpdater.h"
#include "RotationEngine.h"
#include "SportsFetcher.h"
#include "StorageManager.h"
#include "WebPortal.h"

static FrameBuffer fb;
static StorageManager storage;
static DisplayRenderer renderer(fb);
static WebPortal portal(fb, storage);
static RotationEngine rotation;
static volatile bool g_refetch = false;
static bool g_hasSavedWifi = false;
static bool g_showToast = false;
static uint32_t splashUntil = 0, toastUntil = 0, bootPressStart = 0, apStartMs = 0, wifiDownSince = 0;
static String g_ip;

static void applyTimezone() {
  String tz;
  {
    LockGuard g;
    tz = app().settings.tzPosix;
  }
  setenv("TZ", tz.c_str(), 1);
  tzset();
}

static bool inQuietHours(const Settings& s) {
  if (!s.quietHoursEnabled) return false;
  time_t now = time(nullptr);
  if (now < 100000) return false;
  struct tm t;
  localtime_r(&now, &t);
  int m = t.tm_hour * 60 + t.tm_min;
  if (s.quietStartMin == s.quietEndMin) return false;
  if (s.quietStartMin < s.quietEndMin) return m >= s.quietStartMin && m < s.quietEndMin;
  return m >= s.quietStartMin || m < s.quietEndMin;
}

static void netTask(void*) {
  SportsFetcher fetcher;
  RemoteUpdater remote(storage);
  uint32_t nextFetch = 0, nextRemote = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(300));
    if (WiFi.status() != WL_CONNECTED) continue;
    uint32_t now = millis();
    bool autoSync;
    {
      LockGuard g;
      autoSync = app().settings.autoRemoteSync;
    }
    if (g_refetch) { g_refetch = false; nextFetch = 0; }

    if (app().forceSync) { app().forceSync = false; remote.syncConfig(); }
    if (app().forceOta) { app().forceOta = false; remote.checkFirmware(true); }
    if (autoSync && RemoteUpdater::clockReady() && (int32_t)(now - nextRemote) >= 0) {
      bool ok = remote.syncConfig();
      bool deferred = ok ? remote.checkFirmware(false) : false;
      nextRemote = millis() + (!ok ? 10 * 60 * 1000UL : (deferred ? 15 * 60 * 1000UL : 6UL * 3600 * 1000));
    }

    if ((int32_t)(millis() - nextFetch) >= 0) {
      Settings s;
      {
        LockGuard g;
        s = app().settings;
      }
      std::vector<GameInfo> out;
      bool ok = fetcher.poll(s, out);
      {
        LockGuard g;
        if (ok) {
          app().games = out;
          app().lastFetchMs = millis();
          app().fetchStatus = String("ok, ") + (int)out.size() + " games";
        } else {
          app().fetchStatus = fetcher.lastError.length() ? fetcher.lastError : String("error");
        }
      }
      nextFetch = millis() + (ok ? SportsFetcher::nextPollMs(out) : (fetcher.lastError.startsWith("waiting") ? 3000 : 20000));
    }
  }
}

void setup() {
  Serial.begin(921600);
  delay(200);
  logf("Scoreboard fw %s starting (hub75=%d)", FW_VERSION, USE_HUB75);
  pinMode(Pins::BOOT_BTN, INPUT_PULLUP);
  fb.begin();
  storage.begin();
  {
    LockGuard g;
    app().settings = storage.load();
  }
  applyTimezone();

  String ssid, pass;
  g_hasSavedWifi = storage.getWifi(ssid, pass);
  uint32_t t0 = millis();
  splashUntil = t0 + 2500;
  bool connected = false;
  if (g_hasSavedWifi) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("scoreboard");
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid.c_str(), pass.c_str());
    logf("Connecting to '%s'", ssid.c_str());
  }
  while (millis() - t0 < 20000) {
    renderer.splash(millis() - t0);
    fb.flush(app().settings.brightness);
    if (g_hasSavedWifi && WiFi.status() == WL_CONNECTED && millis() > splashUntil) { connected = true; break; }
    if (!g_hasSavedWifi && millis() > splashUntil) break;
    delay(33);
  }
  if (g_hasSavedWifi && WiFi.status() == WL_CONNECTED) connected = true;

  if (connected) {
    g_ip = WiFi.localIP().toString();
    logf("WiFi connected, IP %s", g_ip.c_str());
    configTzTime(app().settings.tzPosix.c_str(), "pool.ntp.org", "time.nist.gov");
    portal.startMdns();
    toastUntil = millis() + 3000;
    g_showToast = true;
    xTaskCreatePinnedToCore(netTask, "net", 20480, nullptr, 1, nullptr, 0);
  } else {
    portal.startAp();
    apStartMs = millis();
  }
  portal.begin();
  // Confirm running OTA slot as valid when bootloader rollback is enabled.
  esp_ota_mark_app_valid_cancel_rollback();
}

void loop() {
  // While OTA flash writes are in progress on Core 0, render once and stay quiet to avoid flash cache contention.
  static bool showedUpdating = false;
  if (app().updating) {
    if (!showedUpdating) {
      showedUpdating = true;
      int brightness;
      {
        LockGuard g;
        brightness = app().settings.brightness;
      }
      renderer.message("UPDATING", "DO NOT", "UNPLUG", 0xFFAA22);
      fb.flush(brightness);
    }
    delay(50);
    return;
  }
  showedUpdating = false;

  portal.loop();

  // Hold BOOT 5s: forget WiFi and reboot into setup mode.
  if (digitalRead(Pins::BOOT_BTN) == LOW) {
    if (!bootPressStart) bootPressStart = millis();
    if (millis() - bootPressStart > 5000) {
      renderer.message("WIFI RESET", "REBOOTING");
      fb.flush(160);
      storage.clearWifi();
      delay(800);
      ESP.restart();
    }
  } else {
    bootPressStart = 0;
  }

  // In setup mode with saved credentials (e.g. router still booting after a power outage): retry by rebooting.
  if (portal.apMode && g_hasSavedWifi && millis() - apStartMs > 5UL * 60 * 1000) ESP.restart();

  // Track post-boot WiFi drops in STA mode and auto-recover if disconnected too long.
  uint32_t now = millis();
  if (!portal.apMode) {
    if (WiFi.status() == WL_CONNECTED) {
      wifiDownSince = 0;
    } else {
      if (!wifiDownSince) wifiDownSince = now ? now : 1;
      if (now - wifiDownSince > 10UL * 60 * 1000) {
        logf("WiFi offline >10m, rebooting to recover");
        ESP.restart();
      }
    }
  }

  static uint32_t lastFrame = 0;
  if (now - lastFrame < 33) {
    delay(1);
    return;
  }
  lastFrame = now;

  if (app().settingsChanged) {
    app().settingsChanged = false;
    applyTimezone();
    g_refetch = true;
  }

  int brightness;
  Settings quietCopy;
  {
    LockGuard g;
    brightness = app().settings.brightness;
    quietCopy.quietHoursEnabled = app().settings.quietHoursEnabled;
    quietCopy.quietStartMin = app().settings.quietStartMin;
    quietCopy.quietEndMin = app().settings.quietEndMin;
  }

  if (g_showToast && (int32_t)(now - toastUntil) >= 0) g_showToast = false;

  if (portal.apMode) {
    int page = (now / 3000) % 4;
    if (page == 0) renderer.message("SETUP", "WIFI");
    else if (page == 1) renderer.message("JOIN", "SCOREBOARD", "SETUP");
    else if (page == 2) renderer.message("PASSWORD", portal.apPass, "", 0x4CD4FF);
    else renderer.message("OPEN", "192.168", ".4.1");
  } else if (g_showToast) {
    int dot1 = g_ip.indexOf('.', g_ip.indexOf('.') + 1);
    renderer.message("ONLINE", g_ip.substring(0, dot1), g_ip.substring(dot1), 0x38EE7C);
  } else if (wifiDownSince && (now - wifiDownSince > 45000)) {
    renderer.message("WIFI", "OFFLINE", "RETRYING", 0xFF6644);
  } else {
    GameInfo g;
    uint32_t slotElapsed = 0;
    bool have;
    bool favLive;
    bool hasMultiple = false;
    uint32_t dwell;
    {
      LockGuard lg;
      dwell = app().settings.rotationSec * 1000UL;
      bool stepNext = app().forceNextGame;
      app().forceNextGame = false;
      have = rotation.current(app().games, now, dwell, g, slotElapsed, &hasMultiple, stepNext);
      app().activeGameKey = have ? g.key : "";
      favLive = RotationEngine::hasLiveFavorite(app().games);
    }
    if (inQuietHours(quietCopy) && !favLive) {
      renderer.blank();
    } else if (have) {
      renderer.drawGame(g, now, slotElapsed, dwell, hasMultiple);
    } else {
      bool loaded;
      {
        LockGuard lg;
        loaded = app().lastFetchMs != 0;
      }
      if (loaded) renderer.message("NO GAMES", "", "", 0x707070);
      else renderer.splash(now, 0.5f);
    }
  }
  fb.flush(brightness);
}
