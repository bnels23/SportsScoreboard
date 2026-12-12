#include <Arduino.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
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
static bool g_otaConfirmed = false;
static uint32_t splashUntil = 0, bootPressStart = 0, apStartMs = 0, wifiDownSince = 0, bootStartMs = 0;
static volatile uint32_t g_wifiStableSince = 0;
static char g_bootIp[20] = "";

static const char* resetReasonStr(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "poweron";
    case ESP_RST_EXT: return "ext";
    case ESP_RST_SW: return "sw";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "int_wdt";
    case ESP_RST_TASK_WDT: return "task_wdt";
    case ESP_RST_WDT: return "wdt";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "sdio";
    default: return "other";
  }
}

static void applyTimezone() {
  String tz;
  {
    LockGuard g;
    tz = app().settings.tzPosix;
  }
  setenv("TZ", tz.c_str(), 1);
  tzset();
}

static bool inTimeWindow(bool enabled, int startMin, int endMin) {
  if (!enabled) return false;
  time_t now = time(nullptr);
  if (now < 100000) return false;
  struct tm t;
  localtime_r(&now, &t);
  int m = t.tm_hour * 60 + t.tm_min;
  if (startMin == endMin) return false;
  if (startMin < endMin) return m >= startMin && m < endMin;
  return m >= startMin || m < endMin;
}

static bool isWifiStableForOta() {
  if (WiFi.status() != WL_CONNECTED) return false;
  if (WiFi.localIP() == IPAddress(0, 0, 0, 0)) return false;
  uint32_t since = g_wifiStableSince;
  return since != 0 && (millis() - since >= 3000UL);
}

static void netTask(void*) {
  SportsFetcher fetcher;
  RemoteUpdater remote(storage);
  uint32_t nextFullFetch = 0, nextFastFetch = 0, nextRemote = 0;
  bool didFastBoot = false, didFullBoot = false, didBootRemote = false;
  int consecutivePollFails = 0;
  kickNetWatchdog();
  // Wait up to 10s for WiFi stability (>=3s connected) + NTP clock sync before power-on GitHub check.
  for (int i = 0; i < 100; i++) {
    kickNetWatchdog();
    if (WiFi.status() != WL_CONNECTED) break;
    if (RemoteUpdater::clockReady() && isWifiStableForOta()) break;
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  for (;;) {
    kickNetWatchdog();
    vTaskDelay(pdMS_TO_TICKS(150));
    if (WiFi.status() != WL_CONNECTED) continue;
    uint32_t now = millis();
    // Pause background ESPN polling briefly while the user is saving settings in the Web Portal.
    uint32_t pauseUntil = app().netPauseUntilMs;
    if (pauseUntil != 0 && (int32_t)(now - pauseUntil) < 0) {
      fetcher.resetConnection();
      continue;
    }
    bool autoSync;
    {
      LockGuard g;
      autoSync = app().settings.autoRemoteSync;
    }
    if (g_refetch) {
      g_refetch = false;
      nextFullFetch = 0;
      nextFastFetch = 0;
      fetcher.resetConnection();
    }

    if (app().forceOta) {
      app().forceOta = false;
      fetcher.resetConnection();
      if (ESP.getMaxAllocHeap() < MIN_EXTRA_BOARD_HEAP) fetcher.freeSecondaryCaches();
      remote.checkFirmware(true);
    }
    if (!didBootRemote && RemoteUpdater::clockReady() && isWifiStableForOta()) {
      // Power-on GitHub firmware OTA check once WiFi is stable (board settings are strictly per-device).
      didBootRemote = true;
      if (autoSync) {
        fetcher.resetConnection();
        if (ESP.getMaxAllocHeap() < MIN_EXTRA_BOARD_HEAP) fetcher.freeSecondaryCaches();
        RemoteUpdater::OtaResult otaRes = remote.checkFirmware(true);
        nextRemote = millis() + (otaRes != RemoteUpdater::OtaResult::Failed ? 6UL * 3600 * 1000 : 10UL * 60 * 1000);
      } else {
        nextRemote = millis() + 6UL * 3600 * 1000;
      }
    } else if (autoSync && didBootRemote && didFullBoot && RemoteUpdater::clockReady() && isWifiStableForOta() &&
               (int32_t)(now - nextRemote) >= 0) {
      fetcher.resetConnection();
      if (ESP.getMaxAllocHeap() < MIN_EXTRA_BOARD_HEAP) fetcher.freeSecondaryCaches();
      RemoteUpdater::OtaResult otaRes = remote.checkFirmware(false);
      nextRemote = millis() + (otaRes == RemoteUpdater::OtaResult::Failed ? 10UL * 60 * 1000
                               : (otaRes == RemoteUpdater::OtaResult::Deferred ? 15UL * 60 * 1000 : 6UL * 3600 * 1000));
    }

    if ((int32_t)(millis() - nextFullFetch) >= 0) {
      Settings s;
      bool hasLiveNow = false;
      {
        LockGuard g;
        s = app().settings;
        for (const auto& gm : app().games) {
          if (gm.state == GS_LIVE || gm.state == GS_BREAK) { hasLiveNow = true; break; }
        }
      }
      std::vector<GameInfo> out;
      bool fast = !didFastBoot && !didFullBoot;
      bool liveOnly = didFullBoot && hasLiveNow;
      bool ok = fetcher.poll(s, out, fast, liveOnly);
      bool pausedAbort = (!ok && fetcher.lastError == "paused");
      {
        LockGuard g;
        if (ok) {
          if (!fast || !out.empty()) {
            app().games = out;
            app().lastFetchMs = millis();
            app().fetchStatus = String("ok, ") + (int)out.size() + " games";
          }
        } else if (!pausedAbort) {
          app().fetchStatus = fetcher.lastError.length() ? fetcher.lastError : String("error");
        }
      }
      char pinCopy[18] = "";
      {
        LockGuard g;
        copyStr(pinCopy, sizeof(pinCopy), app().pinnedGameKey);
      }
      if (ok && fast) {
        consecutivePollFails = 0;
        // If a focus live game is on, immediately pull its single-event endpoint (~150ms) so cold boots
        // show the up-to-the-second score/clock before the slower multi-league background sweep runs.
        bool fastChanged = false;
        if (!out.empty() && fetcher.pollFastFocus(out, fastChanged, pinCopy)) {
          LockGuard g;
          if (!g_refetch) {
            app().games = out;
            app().lastFetchMs = millis();
            app().fetchStatus = String("live, ") + (int)out.size() + " games";
          }
        }
        didFastBoot = true;
        nextFullFetch = millis() + 200;  // run the full poll right away in the background
        nextFastFetch = 0;
      } else {
        if (ok && !didFullBoot) {
          didFullBoot = true;
          app().resetRotation = true;
        }
        if (ok) {
          consecutivePollFails = 0;
          uint32_t tNow = millis();
          nextFullFetch = tNow + SportsFetcher::nextFullPollMs(out, pinCopy);
          uint32_t fastMs = SportsFetcher::fastFocusPollMs(out, pinCopy);
          nextFastFetch = fastMs ? (tNow + fastMs) : 0;
        } else if (pausedAbort) {
          // Aborted intentionally because the user opened/saved settings; resume immediately after pause expires.
          nextFullFetch = millis() + 200;
          nextFastFetch = 0;
        } else {
          if (!fetcher.lastError.startsWith("waiting") && WiFi.status() == WL_CONNECTED) {
            consecutivePollFails++;
            bool hardFail = (fetcher.lastError == "net fail");
            if ((hardFail && consecutivePollFails == 1) || (!hardFail && consecutivePollFails == 2)) {
              logf("WiFi/lwIP stall detected (%s, strike=%d), bouncing WiFi",
                   fetcher.lastError.c_str(), consecutivePollFails);
              fetcher.resetConnection();
              WiFi.disconnect(false);
              vTaskDelay(pdMS_TO_TICKS(400));
              WiFi.reconnect();
              nextFullFetch = millis() + 6000;
              nextFastFetch = 0;
              continue;
            } else if ((hardFail && consecutivePollFails >= 2) || consecutivePollFails >= 4) {
              logf("WiFi/lwIP unrecoverable (%s, strike=%d), rebooting to recover",
                   fetcher.lastError.c_str(), consecutivePollFails);
              vTaskDelay(pdMS_TO_TICKS(150));
              ESP.restart();
            }
          }
          nextFullFetch = millis() + (fetcher.lastError.startsWith("waiting") ? 500 : 15000);
          nextFastFetch = 0;
        }
      }
    } else if (didFullBoot && nextFastFetch != 0 && (int32_t)(millis() - nextFastFetch) >= 0) {
      // Ultra-fast single-event live poll (3s solo / 4s multi-focus) over reused TLS socket.
      // Copy ONLY the 1-4 focus games (not the entire 48-game board!) to save ~10 KB of peak heap.
      std::vector<GameInfo> focusOnly;
      char pinCopy[18] = "";
      {
        LockGuard g;
        copyStr(pinCopy, sizeof(pinCopy), app().pinnedGameKey);
        auto idxs = SportsFetcher::getFocusLiveIndices(app().games, pinCopy);
        focusOnly.reserve(idxs.size());
        for (int idx : idxs) focusOnly.push_back(app().games[idx]);
      }
      if (focusOnly.empty()) {
        nextFastFetch = 0;
        continue;
      }
      bool stateChanged = false;
      bool ok = fetcher.pollFastFocus(focusOnly, stateChanged, pinCopy);
      if (ESP.getFreeHeap() < 60000) fetcher.resetConnection();
      if (ok) {
        uint32_t fastMs = 0;
        {
          LockGuard g;
          if (!g_refetch) {
            for (const auto& fg : focusOnly) {
              for (auto& ag : app().games) {
                if (strEq(ag.key, fg.key)) { ag = fg; break; }
              }
            }
            app().lastFetchMs = millis();
            app().fetchStatus = String("live, ") + (int)app().games.size() + " games";
          }
          fastMs = SportsFetcher::fastFocusPollMs(app().games, pinCopy);
        }
        uint32_t tNow = millis();
        nextFastFetch = fastMs ? (tNow + fastMs) : 0;
        if (stateChanged) {
          // Focus game hit end-of-quarter, halftime, or final: refresh full board right away.
          nextFullFetch = tNow + 200;
        }
      } else {
        // Retry shortly; full background sweep will also recover automatically.
        nextFastFetch = millis() + 5000UL;
      }
    }
  }
}

void setup() {
  Serial.begin(921600);
  delay(200);
  app().resetReason = resetReasonStr(esp_reset_reason());
  logf("Scoreboard fw %s starting (hub75=%d, reset=%s, heap=%u, maxBlk=%u)", FW_VERSION, USE_HUB75,
       app().resetReason, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  Serial.flush();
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
  bootStartMs = t0;
  splashUntil = t0 + 1500;
  uint32_t ipShowUntil = 0;
  bool connected = false;
  bool ntpStarted = false;
  if (g_hasSavedWifi) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(app().settings.hostname.c_str());
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);
    WiFi.begin(ssid.c_str(), pass.c_str());
    logf("Connecting to '%s'", ssid.c_str());
  }
  while (millis() - t0 < 20000) {
    if (g_hasSavedWifi && !ntpStarted && WiFi.status() == WL_CONNECTED) {
      configTzTime(app().settings.tzPosix.c_str(), "time.google.com", "pool.ntp.org", "time.nist.gov");
      ntpStarted = true;
      connected = true;
      g_wifiStableSince = millis() ? millis() : 1;
      copyStr(g_bootIp, sizeof(g_bootIp), WiFi.localIP().toString().c_str());
      // Briefly show the IP along the bottom of the splash screen (~2.5s) before moving to games.
      ipShowUntil = millis() + 2500;
    }
    renderer.splash(millis() - t0, 1.0f, g_bootIp[0] ? g_bootIp : nullptr);
    fb.flush(app().settings.brightness);
    if (connected && (int32_t)(millis() - ipShowUntil) >= 0 && millis() > splashUntil) break;
    if (!g_hasSavedWifi && millis() > splashUntil) break;
    delay(33);
  }
  if (g_hasSavedWifi && WiFi.status() == WL_CONNECTED) {
    connected = true;
    if (!g_wifiStableSince) g_wifiStableSince = millis() ? millis() : 1;
    if (!g_bootIp[0]) copyStr(g_bootIp, sizeof(g_bootIp), WiFi.localIP().toString().c_str());
  }

  if (connected) {
    String host;
    {
      LockGuard g;
      host = app().settings.hostname;
    }
    logf("WiFi connected, IP %s (http://%s.local)", g_bootIp, host.c_str());
    if (!ntpStarted) configTzTime(app().settings.tzPosix.c_str(), "time.google.com", "pool.ntp.org", "time.nist.gov");
    portal.startMdns(host);
    kickNetWatchdog();
    xTaskCreatePinnedToCore(netTask, "net", 16384, nullptr, 1, nullptr, 0);
  } else {
    portal.startAp();
    apStartMs = millis();
  }
  portal.begin();
  // Enable 30s hardware task watchdog on loopTask (auto-reboots if Core 1 ever locks up).
  esp_task_wdt_init(30, true);
  esp_task_wdt_add(nullptr);
}

void loop() {
  esp_task_wdt_reset();
  // Confirm running OTA slot only after stable runtime so hardware bootloader rollback reverts a bad OTA.
  if (!g_otaConfirmed) {
    uint32_t minStableMs = portal.apMode ? 10000UL : 20000UL;
    if (millis() - bootStartMs >= minStableMs) {
      g_otaConfirmed = true;
      esp_ota_mark_app_valid_cancel_rollback();
      logf("OTA firmware %s confirmed valid", FW_VERSION);
    }
  }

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
      if (wifiDownSince != 0) {
        wifiDownSince = 0;
        g_wifiStableSince = now ? now : 1;
        String host;
        {
          LockGuard g;
          host = app().settings.hostname;
        }
        portal.startMdns(host);
      } else if (!g_wifiStableSince) {
        g_wifiStableSince = now ? now : 1;
      }
    } else {
      g_wifiStableSince = 0;
      if (!wifiDownSince) wifiDownSince = now ? now : 1;
      if (now - wifiDownSince > 10UL * 60 * 1000) {
        logf("WiFi offline >10m, rebooting to recover");
        ESP.restart();
      }
    }
    // Network task watchdog: reboot cleanly if Core 0 netTask stalls >90s (e.g. wedged TLS/DNS).
    uint32_t hb = netWatchdogMs();
    if (hb != 0 && (now - hb > 90000UL)) {
      logf("netTask watchdog timeout (>90s), rebooting");
      delay(100);
      ESP.restart();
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
  struct {
    bool quietHoursEnabled;
    int quietStartMin, quietEndMin;
    bool dimModeEnabled;
    int dimStartMin, dimEndMin, dimBrightness;
  } schedCopy;
  {
    LockGuard g;
    brightness = app().settings.brightness;
    schedCopy.quietHoursEnabled = app().settings.quietHoursEnabled;
    schedCopy.quietStartMin = app().settings.quietStartMin;
    schedCopy.quietEndMin = app().settings.quietEndMin;
    schedCopy.dimModeEnabled = app().settings.dimModeEnabled;
    schedCopy.dimStartMin = app().settings.dimStartMin;
    schedCopy.dimEndMin = app().settings.dimEndMin;
    schedCopy.dimBrightness = app().settings.dimBrightness;
  }
  if (inTimeWindow(schedCopy.dimModeEnabled, schedCopy.dimStartMin, schedCopy.dimEndMin)) {
    brightness = min(brightness, schedCopy.dimBrightness);
  }

  if (portal.apMode) {
    int page = (now / 3000) % 4;
    if (page == 0) renderer.message("SETUP", "WIFI");
    else if (page == 1) renderer.message("JOIN", "SCOREBOARD", "SETUP");
    else if (page == 2) renderer.message("PASSWORD", portal.apPass, "", 0x4CD4FF);
    else renderer.message("OPEN", "192.168", ".4.1");
  } else if (wifiDownSince && (now - wifiDownSince > 45000)) {
    renderer.message("WIFI", "OFFLINE", "RETRYING", 0xFF6644);
  } else {
    GameInfo g;
    uint32_t slotElapsed = 0;
    bool have;
    bool favLive;
    bool hasMultiple = false;
    uint32_t dwell, slotDwell = 0;
    {
      LockGuard lg;
      dwell = app().settings.rotationSec * 1000UL;
      bool stepNext = app().forceNextGame;
      app().forceNextGame = false;
      bool resetRot = app().resetRotation;
      app().resetRotation = false;
      if (stepNext) app().pinnedGameKey[0] = '\0';
      have = rotation.current(app().games, now, dwell, g, slotElapsed, &hasMultiple, stepNext, &slotDwell,
                              app().pinnedGameKey, app().settings.leagueOrder, resetRot);
      copyStr(app().activeGameKey, sizeof(app().activeGameKey), have ? g.key : "");
      favLive = RotationEngine::hasLiveFavorite(app().games);
    }
    if (inTimeWindow(schedCopy.quietHoursEnabled, schedCopy.quietStartMin, schedCopy.quietEndMin) && !favLive) {
      renderer.blank();
    } else if (have) {
      renderer.drawGame(g, now, slotElapsed, slotDwell, hasMultiple);
    } else {
      bool loaded;
      {
        LockGuard lg;
        loaded = app().lastFetchMs != 0;
      }
      if (loaded) renderer.drawIdleClock();
      else renderer.splash(now, 1.0f, g_bootIp[0] ? g_bootIp : nullptr);
    }
  }
  fb.flush(brightness);
}
