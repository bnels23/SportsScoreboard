#include <Arduino.h>
#include <WiFi.h>
#include <ping/ping_sock.h>
#include <esp_ota_ops.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <time.h>
#include "Config.h"
#include "GameTimeouts.h"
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
static GameTimeouts timeouts;
static volatile bool g_refetch = false;
static bool g_hasSavedWifi = false;
static uint8_t profileCount = 0;
static uint8_t g_wifiProfileIndex = 0;
// Arduino-ESP32 otherwise accepts a pending image before setup() runs.
extern "C" bool verifyRollbackLater() { return true; }
static volatile bool g_otaConfirmed = false;
static bool pendingImage = false, netStarted = false;
static volatile bool netRunning = false;
static TaskHandle_t g_netTaskHandle = nullptr;
static uint32_t healthySince = 0;
RTC_NOINIT_ATTR static uint32_t setupOnce;
static constexpr uint32_t SETUP_ONCE = 0x53534231;
static uint32_t splashStart = 0, bootPressStart = 0, apStartMs = 0, wifiDownSince = 0;
static uint32_t wifiProfileAttemptMs = 0;
static volatile uint32_t g_wifiStableSince = 0;
static char g_bootIp[20] = "";

// A wedged station can report WL_CONNECTED even while it no longer answers ARP.
// Arm recovery only on networks whose router has actually answered our probe.
static volatile uint32_t lastGatewayReply = 0;
static esp_ping_handle_t gatewayMonitor = nullptr;
static IPAddress monitoredRouter;

static constexpr uint32_t WIFI_PROFILE_RETRY_MS = 15000UL;
static constexpr uint32_t WIFI_PROFILE_CONNECT_MS = 5000UL;
static constexpr uint32_t WIFI_FAST_HINT_MS = 2500UL;

static void onSntpSync(struct timeval*) {
  TaskHandle_t h = g_netTaskHandle;
  if (h) xTaskNotifyGive(h);
}

static void startStation(const WifiProfile& entry, const WifiFastHint* hint = nullptr) {
  WiFi.disconnect(false, false);
  if (hint && hint->matches(entry.ssid)) {
    WiFi.begin(entry.ssid, entry.pass, hint->channel, hint->bssid);
  } else {
    WiFi.begin(entry.ssid, entry.pass);
  }
  wifiProfileAttemptMs = millis();
}

// Load on demand. Do not retain credentials in DRAM or revive a forgotten network.
static void tryAnotherStation() {
  WifiProfiles profiles;
  if (!storage.getWifiProfiles(profiles) || !profiles.count) return;
  profileCount = profiles.count;
  g_wifiProfileIndex = (g_wifiProfileIndex + 1) % profileCount;
  startStation(profiles.entries[g_wifiProfileIndex]);
}

static void promoteStation() {
  WifiProfiles profiles;
  if (storage.getWifiProfiles(profiles)) {
    String connected = WiFi.SSID();
    for (uint8_t i = 1; i < profiles.count; ++i) {
      if (connected == profiles.entries[i].ssid && profiles.promote(i)) {
        storage.saveWifiProfiles(profiles);
        break;
      }
    }
  }
  g_wifiProfileIndex = 0;
}

static void tryNextWifiProfile() {
  if (gatewayMonitor) {
    esp_ping_stop(gatewayMonitor);
    esp_ping_delete_session(gatewayMonitor);
    gatewayMonitor = nullptr;
  }
  tryAnotherStation();
}

static void watchGateway() {
  IPAddress router = WiFi.gatewayIP();
  if (!uint32_t(router) || (gatewayMonitor && router == monitoredRouter)) return;
  lastGatewayReply = 0;
  monitoredRouter = router;
  esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
  config.count = ESP_PING_COUNT_INFINITE;
  config.interval_ms = 10000;
  config.timeout_ms = 1200;
  ip_addr_set_ip4_u32(&config.target_addr, uint32_t(router));
  esp_ping_callbacks_t cb = {};
  cb.on_ping_success = [](esp_ping_handle_t, void*) { lastGatewayReply = millis(); };
  if (esp_ping_new_session(&config, &cb, &gatewayMonitor) == ESP_OK) {
    esp_ping_start(gatewayMonitor);
  }
}

static void checkLocalLink() {
  static uint32_t lastAttempt = 0;
  uint32_t reply = lastGatewayReply, transport = app().lastTransportOk;
  uint32_t now = millis();
  if (!linkRecoveryDue(now, reply, transport, lastAttempt)) return;
  lastAttempt = now;
  ++app().linkRecoveries;
  logf("Local gateway and transport silent; reconnecting station");
  g_wifiStableSince = 0;
  wifiDownSince = now;
  tryNextWifiProfile();
}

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

// Caller holds the board lock. Failed focus requests leave an unchanged copy
// in samples, which refreshLive drops before invoking the tracker.
static bool refreshLiveScores(const std::vector<GameInfo>& samples, bool fast) {
  const uint32_t now = millis();
  timeouts.expire(app().games, app().broadcasts, now);
  return app().broadcasts.refreshLive(app().games, samples, app().settings.broadcastSync, now,
      [fast, now](GameInfo& sample) { timeouts.observe(sample, fast, now); });
}

static void netTask(void*) {
  g_netTaskHandle = xTaskGetCurrentTaskHandle();
  SportsFetcher fetcher;
  RemoteUpdater remote(storage);
  {
    std::vector<FavoriteTeam> favs;
    { LockGuard g; favs = app().settings.favorites; }
    fetcher.loadFavoriteGroups(storage.loadFavGroups(), favs);
  }
  uint32_t nextFullFetch = 0, nextFastFetch = 0, nextRemote = 0;
  bool didBootRemote = false;
  // A watchdog, crash or software restart must not override live-game protection.
  const bool powerOn = esp_reset_reason() == ESP_RST_POWERON && app().settings.autoRemoteSync;
  uint32_t nextTimeSync = millis() + 60000UL;
  fetcher.onFavoritesChecked = [&]() {
    LockGuard lock;
    app().startup.favoritesChecked = true;
  };
  fetcher.onLiveFocus = [&](const GameInfo& game) {
    LockGuard lock;
    if (g_refetch || app().settingsChanged || networkPaused() || !app().startup.canStartLive(game, app().settings.gamePriority)) return;
    const uint32_t now = millis();
    GameInfo first = game;
    SportsFetcher::applyLiveTracking(first, nullptr, now);
    // Fast boot: show the live score immediately on startup, then delay subsequent updates.
    if (!app().broadcasts.appendNew(app().games, first, app().settings.broadcastSync, now, true)) return;
    app().startup.startedLive = true;
    app().lastFetchMs = now;
    app().fetchStatus = "live game";
    if (!nextFastFetch && fetcher.fastFocusPollMs(app().games, app().pinnedGameKey)) nextFastFetch = now + 3000UL;
  };
  fetcher.serviceFocus = [&]() {
    if (g_refetch || fetcher.memoryPressure || networkPaused()) return;
    // A new pin can be the first focus game, including midway through a sweep.
    if (!app().focusRequested.exchange(false) && (!nextFastFetch || !deadlineDue(millis(), nextFastFetch))) return;
    // Copy only the selected 1–4 games while the board is locked. Read
    // their latest feed states so a delayed restart stays in the queue.
    std::vector<GameInfo> focusOnly;
    char pinCopy[18] = "";
    {
      LockGuard g;
      copyStr(pinCopy, sizeof(pinCopy), app().pinnedGameKey);
      auto idxs = fetcher.getFocusLiveIndices(app().games, pinCopy);
      timeouts.select(app().games, idxs, app().games, app().broadcasts, millis());
      focusOnly.reserve(idxs.size());
      for (int idx : idxs) focusOnly.push_back(app().broadcasts.latest(app().games[idx], idx));
    }
    if (focusOnly.empty()) {
      nextFastFetch = 0;
      return;
    }
    bool stateChanged = false;
    bool ok = fetcher.pollFastFocus(focusOnly, stateChanged);
    if (ESP.getFreeHeap() < 60000) fetcher.resetConnection();
    {
      uint32_t fastMs = 0;
      {
        LockGuard g;
        if (!g_refetch) {
          refreshLiveScores(focusOnly, true);
          if (ok) {
            app().lastFetchMs = millis();
            app().fetchStatus = String(app().partial ? "partial, " : "live, ") + (int)app().games.size() + " games";
          }
        }
        fastMs = fetcher.fastFocusPollMs(app().games, pinCopy);
      }
      uint32_t tNow = millis();
      nextFastFetch = fastMs ? (tNow + fastMs) : 0;
      if (stateChanged) {
        // Focus game hit end-of-quarter, halftime, or final: refresh full board right away.
        nextFullFetch = tNow + 200;
      }
    }
    if (fetcher.memoryPressure) {
      fetcher.resetConnection();
      nextFastFetch = nextFullFetch = millis() + 5000UL;
    } else if (!ok) {
      // Retry shortly; full background sweep will also recover automatically.
      nextFastFetch = millis() + 5000UL;
    }
  };
  netRunning = true;
  for (;;) {
    kickNetWatchdog();
    const bool bootingNow = app().startup.stage != BoardStartup::Ready;
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(bootingNow ? 25 : 150));
    if (WiFi.status() != WL_CONNECTED) continue;
    uint32_t now = millis();
    fetcher.recoverMemory();
    // Pause background ESPN polling briefly while the user is saving settings in the Web Portal.
    if (networkPaused()) {
      fetcher.resetConnection();
      continue;
    }
    if (!RemoteUpdater::clockReady() && deadlineDue(now, nextTimeSync)) {
      String tz;
      { LockGuard lock; tz = app().settings.tzPosix; }
      configTzTime(tz.c_str(), "time.google.com", "pool.ntp.org", "time.nist.gov");
      nextTimeSync = now + 60000UL;
    }
    bool autoSync;
    {
      LockGuard g;
      autoSync = app().settings.autoRemoteSync;
    }
    if (g_refetch) {
      g_refetch = false;
      fetcher.invalidateSchedule();
      std::vector<FavoriteTeam> favs;
      { LockGuard g; favs = app().settings.favorites; }
      fetcher.loadFavoriteGroups(storage.loadFavGroups(), favs);
      nextFullFetch = now;
      nextFastFetch = 0;
      fetcher.resetConnection();
    }

    // Only the network task advances startup. Display and portal read it under the board lock.
    const bool didFullBoot = app().startup.stage == BoardStartup::Ready;
    const bool due = autoSync && (didFullBoot || now >= 120000UL) && deadlineDue(now, nextRemote);
    if (g_otaConfirmed && (app().otaRequest.load() != OtaRequest::None || due) &&
        RemoteUpdater::clockReady() && isWifiStableForOta()) {
      // Reserve the worker before reading the offered version or starting TLS.
      OtaRequest request;
      {
        LockGuard g;
        request = app().otaRequest.exchange(OtaRequest::None);
        app().otaBusy = true;
        if (request == OtaRequest::None) app().remoteStatus = "Checking for updates…";
      }
      const auto trigger = otaTrigger(request, powerOn, didBootRemote);
      didBootRemote = true;
      fetcher.resetConnection();
      SportsFetcher::TlsBusyGuard otaTls(&fetcher);
      // Check the byte-addressable heap that TLS can use. Instruction
      // memory can otherwise hide a shortage on a busy scoreboard.
      if (SportsFetcher::largestDataBlock() < MIN_EXTRA_BOARD_HEAP) fetcher.freeSecondaryCaches();
      if (request != OtaRequest::None &&
          (SportsFetcher::largestDataBlock() < MIN_TLS_CONTIG_HEAP || !RemoteUpdater::tlsReady())) {
        // Reclaim only refetchable data. The displayed games stay intact.
        fetcher.releaseFeedCaches();
        nextFullFetch = millis();
      }
      RemoteUpdater::OtaResult otaRes = remote.checkFirmware(trigger);
      { LockGuard g; app().otaBusy = false; }
      nextRemote = millis() + (otaRes == RemoteUpdater::OtaResult::Failed ? 10UL * 60 * 1000
                               : (otaRes == RemoteUpdater::OtaResult::Deferred ? 15UL * 60 * 1000 : 6UL * 3600 * 1000));
    }

    if (app().otaRequest.load() != OtaRequest::None) continue;
    if (deadlineDue(millis(), nextFullFetch)) {
      Settings s;
      bool hasFullLiveNow = false;
      const RecapHistory* recap = nullptr;
      {
        LockGuard g;
        s = app().settings;
        hasFullLiveNow = isFullLiveSlate(app().games);
        // Only the released intermission may change which results are
        // requested. The fetcher reads the history under the board lock.
        if (rotation.showingRecap && !rotation.showingPin) recap = &rotation.coveragePass;
      }
      std::vector<GameInfo> out;
      bool fast = app().startup.stage == BoardStartup::Initial;
      bool liveOnly = didFullBoot && hasFullLiveNow;
      bool ok = fetcher.poll(s, out, fast, liveOnly, recap);
      if (fetcher.favGroupsDirty) {
        fetcher.favGroupsDirty = false;
        storage.saveFavGroups(fetcher.exportFavoriteGroups(s.favorites));
      }
      if (g_refetch) continue;
      bool pausedAbort = (!ok && fetcher.lastError == "paused");
      {
        LockGuard g;
        if (ok) {
          if (!fast || !out.empty()) {
            const uint32_t received = millis();
            timeouts.select(out, fetcher.getFocusLiveIndices(out, app().pinnedGameKey),
                            app().games, app().broadcasts, received);
            for (auto& sample : out) timeouts.observe(sample, false, received);
            // During startup discovery, show newly discovered live scores immediately; updates delay normally.
            app().broadcasts.publish(app().games, out, app().settings.broadcastSync, received, !didFullBoot);
            if ((!fast || fetcher.bootComplete) && app().resetOnPublish) {
              app().resetOnPublish = false;
              app().resetRotation = true;
            }
            app().partial = fetcher.partial;
            if (fetcher.hadFreshData) app().lastSweepMs = app().lastFetchMs = millis();
            if (!hasEnabledLeague(s)) {
              app().lastFetchMs = app().lastSweepMs = 0;
              app().fetchStatus = "idle, leagues off";
            } else {
              app().fetchStatus = String(fetcher.partial ? "partial, " : (fetcher.hadFreshData ? "ok, " : "cached, ")) +
                                  (int)out.size() + " games";
            }
          } else if (fetcher.todayFastChecked) {
            app().partial = fetcher.partial;
            app().lastFetchMs = millis();
            app().fetchStatus = "ok, 0 games";
          }
        } else if (!pausedAbort) {
          if (fetcher.memoryPressure && !app().resetOnPublish && refreshLiveScores(out, false)) {
            app().lastFetchMs = millis();
          }
          // Time sync is normal during startup, not a failed scoreboard request.
          app().partial = fetcher.lastError != "waiting for time sync";
          app().fetchStatus = fetcher.lastError.length() ? fetcher.lastError : String("error");
        }
        app().startup.finishPoll(ok, pausedAbort, !app().games.empty(), fetcher.bootComplete, fetcher.todayFastChecked);
      }
      const bool nowFullBoot = app().startup.stage == BoardStartup::Ready;
      if (ok && fast) {
        logf("Fast boot pass finished at %lu ms (%d games, idleReady=%d, complete=%d)",
             (unsigned long)millis(), (int)out.size(), (int)fetcher.todayFastChecked, (int)fetcher.bootComplete);
      }
      if (!didFullBoot && nowFullBoot) {
        fetcher.onLiveFocus = nullptr;
        fetcher.onFavoritesChecked = nullptr;
        logf("Startup discovery finished at %lu ms", (unsigned long)millis());
      }
      char pinCopy[18] = "";
      bool displayStarted = false;
      {
        LockGuard g;
        copyStr(pinCopy, sizeof(pinCopy), app().pinnedGameKey);
        displayStarted = app().startup.startedLive || app().startup.fastIdleReady;
      }
      if (ok && fast && !nowFullBoot) {
        // Release the full output vector before the next TLS handshake. The
        // normal focus service refreshes only the selected games between
        // discovery requests and preserves any existing early-game deadline.
        nextFullFetch = millis() + (displayStarted ? 200 : 50);
        if (!nextFastFetch && fetcher.fastFocusPollMs(out, pinCopy)) nextFastFetch = millis();
      } else {
        if (ok && !didFullBoot && !didBootRemote) nextRemote = millis() + 12000UL;
        if (ok) {
          uint32_t tNow = millis();
          nextFullFetch = tNow + fetcher.nextFullPollMs(out, pinCopy);
          uint32_t fastMs = fetcher.fastFocusPollMs(out, pinCopy);
          nextFastFetch = keepEarlierDeadline(nextFastFetch, tNow, fastMs);
        } else if (pausedAbort) {
          // Aborted intentionally because the user opened/saved settings; resume immediately after pause expires.
          nextFullFetch = millis() + 200;
        } else {
          // An upstream outage is not a local radio failure. Keep the last good board.
          nextFullFetch = millis() + (fetcher.lastError.startsWith("waiting") ? 25 : 15000);
        }
      }
    }
    fetcher.serviceFocus();
  }
}

void setup() {
  Serial.begin(921600);
  delay(20);
  app().resetReason = resetReasonStr(esp_reset_reason());
  logf("Scoreboard fw %s starting (hub75=%d, reset=%s, heap=%u, maxBlk=%u)", FW_VERSION, USE_HUB75,
       app().resetReason, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  Serial.flush();
  pinMode(Pins::BOOT_BTN, INPUT_PULLUP);
  esp_ota_img_states_t state;
  pendingImage = esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
                 state == ESP_OTA_IMG_PENDING_VERIFY;
  bool displayReady = fb.begin();
  // Keep the published board stable when discovery expands the initial queue.
  app().games.reserve(HARD_MAX_BOARD_GAMES);
  storage.begin();
  {
    LockGuard g;
    app().settings = storage.load();
  }
  applyTimezone();

  WifiProfiles profiles;
  storage.getWifiProfiles(profiles);
  WifiProfile trial{};
  bool testing = storage.wifiTrial(trial);
  profileCount = profiles.count;
  g_hasSavedWifi = profileCount > 0;
  WiFi.persistent(false);
  uint32_t t0 = millis();
  bool forceSetup = setupOnce == SETUP_ONCE && esp_reset_reason() == ESP_RST_SW;
  setupOnce = 0;
  bool tryStation = (testing || g_hasSavedWifi) && !forceSetup;
  splashStart = t0;
  uint8_t profileAttempt = 0;
  uint32_t profileStarted = t0;
  WifiFastHint wifiHint{};
  bool usingFastHint = !testing && tryStation && storage.getWifiHint(wifiHint) &&
                       wifiHint.matches(profiles.entries[0].ssid);
  if (tryStation) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(app().settings.hostname.c_str());
    WiFi.setAutoReconnect(false);
    WiFi.setSleep(false);
    startStation(testing ? trial : profiles.entries[0], usingFastHint ? &wifiHint : nullptr);
    logf("Connecting to saved WiFi%s", usingFastHint ? " (fast channel)" : "");
  }
  const uint32_t profileWindow = profileCount > 1 ? WIFI_PROFILE_CONNECT_MS : 20000U;
  const uint32_t connectWindow = profileCount * profileWindow + (testing ? 15000U : 0U) +
                                 (usingFastHint ? WIFI_FAST_HINT_MS : 0U);
  while (millis() - t0 < (tryStation ? connectWindow : 2000U)) {
    if (tryStation && WiFi.status() != WL_CONNECTED) {
      if (usingFastHint && millis() - profileStarted >= WIFI_FAST_HINT_MS) {
        // Cached channel/BSSID did not connect quickly; fall back to full scan on the same SSID.
        usingFastHint = false;
        startStation(profiles.entries[0]);
        profileStarted = millis();
      } else if (!usingFastHint && millis() - profileStarted >= (testing ? 15000U : profileWindow)) {
        if (testing) {
          storage.clearTrial();
          testing = false;
        } else ++profileAttempt;
        if (profileAttempt >= profileCount) break;
        startStation(profiles.entries[profileAttempt]);
        profileStarted = millis();
      }
    }
    if (tryStation && WiFi.status() == WL_CONNECTED) break;
    renderer.splash(millis() - t0);
    fb.flush(app().settings.brightness);
    if (!tryStation && millis() - t0 >= 1500) break;
    delay(20);
  }
  const bool connected = tryStation && WiFi.status() == WL_CONNECTED;
  if (connected) {
    sntp_set_time_sync_notification_cb(onSntpSync);
    configTzTime(app().settings.tzPosix.c_str(), "time.google.com", "pool.ntp.org", "time.nist.gov");
    g_wifiStableSince = millis() ? millis() : 1;
    copyStr(g_bootIp, sizeof(g_bootIp), WiFi.localIP().toString().c_str());
    storage.saveWifiHint(WiFi.SSID().c_str(), (uint8_t)WiFi.channel(), WiFi.BSSID());
    kickNetWatchdog();
    netStarted = xTaskCreatePinnedToCore(netTask, "net", 16384, nullptr, 1, nullptr, 0) == pdPASS;
    if (testing && WiFi.SSID() == trial.ssid) {
      if (profiles.remember(trial.ssid, trial.pass) && storage.saveWifiProfiles(profiles))
        storage.clearTrial();
      else logf("Could not commit WiFi profile");
    } else if (profileAttempt && profiles.promote(profileAttempt)) {
      storage.saveWifiProfiles(profiles);
    }
    profileCount = profiles.count;
    g_hasSavedWifi = profileCount > 0;
    wifiProfileAttemptMs = 0;
    String host;
    {
      LockGuard g;
      host = app().settings.hostname;
    }
    logf("WiFi connected in %lu ms, IP %s (http://%s.local)", (unsigned long)(millis() - t0), g_bootIp, host.c_str());
    portal.startMdns(host);
    watchGateway();
  } else {
    if (testing) storage.clearTrial();
    portal.startAp();
    apStartMs = millis();
  }
  portal.begin();
  // Enable 30s hardware task watchdog on loopTask (auto-reboots if Core 1 ever locks up).
  esp_task_wdt_init(30, true);
  esp_task_wdt_add(nullptr);
  app().hardwareReady = displayReady && (connected ? netStarted : portal.apReady);
  healthySince = millis();
  if (!app().hardwareReady) {
    logf("Local startup failed, display=%d net=%d AP=%d", displayReady, netStarted, portal.apReady);
    if (pendingImage) esp_ota_mark_app_invalid_rollback_and_reboot();
  }
}

void loop() {
  esp_task_wdt_reset();
  if (!g_otaConfirmed && app().hardwareReady) {
    uint32_t heartbeat = netWatchdogMs();
    uint32_t now = millis();
    if (!portal.apMode && (!netRunning || !heartbeat || (int32_t)(now - heartbeat) > 10000)) {
      healthySince = now;
    }
    if (now - healthySince >= (portal.apMode ? 10000UL : 20000UL)) {
      esp_err_t result = pendingImage ? esp_ota_mark_app_valid_cancel_rollback() : ESP_OK;
      if (result == ESP_OK) {
        g_otaConfirmed = true;
        logf("Firmware %s local health checks passed", FW_VERSION);
      } else {
        logf("OTA confirmation failed (%d)", (int)result);
        esp_ota_mark_app_invalid_rollback_and_reboot();
        healthySince = now;
      }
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
  if (app().setupRequested) {
    setupOnce = SETUP_ONCE;
    delay(300);
    ESP.restart();
  }

  // Hold BOOT 5s to enter setup without destroying working credentials.
  if (digitalRead(Pins::BOOT_BTN) == LOW) {
    if (!bootPressStart) bootPressStart = millis();
    if (millis() - bootPressStart > 5000) {
      renderer.message("WIFI SETUP", "REBOOTING");
      fb.flush(160);
      // GPIO 0 must be released before reset or the ROM enters download mode.
      while (digitalRead(Pins::BOOT_BTN) == LOW) {
        esp_task_wdt_reset();
        delay(25);
      }
      setupOnce = SETUP_ONCE;
      delay(100);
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
        if (g_wifiProfileIndex) promoteStation();
        storage.saveWifiHint(WiFi.SSID().c_str(), (uint8_t)WiFi.channel(), WiFi.BSSID());
        wifiProfileAttemptMs = 0;
        String host;
        {
          LockGuard g;
          host = app().settings.hostname;
        }
        portal.startMdns(host);
        watchGateway();
      } else if (!g_wifiStableSince) {
        g_wifiStableSince = now ? now : 1;
      }
      checkLocalLink();
    } else {
      g_wifiStableSince = 0;
      if (!wifiDownSince) wifiDownSince = now ? now : 1;
      if (profileCount && (!wifiProfileAttemptMs || now - wifiProfileAttemptMs >= WIFI_PROFILE_RETRY_MS))
        tryNextWifiProfile();
      if (now - wifiDownSince > 10UL * 60 * 1000) {
        logf("WiFi offline >10m, rebooting to recover");
        ESP.restart();
      }
    }
    // Network task watchdog: reboot cleanly if Core 0 netTask stalls >90s (e.g. wedged TLS/DNS).
    uint32_t hb = netWatchdogMs();
    if (watchdogExpired(millis(), hb)) {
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

  portal.quietFrame = false;
  if (portal.apMode) {
    int page = (now / 3000) % 4;
    if (page == 0) renderer.message("SETUP", "WIFI");
    else if (page == 1) renderer.message("JOIN", "SCOREBOARD", "SETUP");
    else if (page == 2) renderer.message("PASSWORD", portal.apPass, "", 0x4CD4FF);
    else renderer.message("OPEN", "192.168", ".4.1");
  } else if (wifiDownSince && (now - wifiDownSince > 45000)) {
    renderer.message("WIFI", "OFFLINE", "RETRYING", 0xFF6644);
  } else {
    static bool firstGameShown = false;
    bool scoresStale = false;
    GameInfo g;
    uint32_t slotElapsed = 0;
    bool have;
    bool waitingForScore;
    bool favLive;
    bool initialFetchFailed;
    BoardStartup startup;
    bool hasMultiple = false;
    uint32_t dwell, slotDwell = 0;
    {
      LockGuard lg;
      timeouts.expire(app().games, app().broadcasts, now);
      app().broadcasts.release(app().games, now);
      startup = app().startup;
      initialFetchFailed = startup.stage == BoardStartup::Initial && app().partial;
      dwell = app().settings.rotationSec * 1000UL;
      bool stepNext = app().forceNextGame;
      app().forceNextGame = false;
      bool resetRot = app().resetRotation;
      app().resetRotation = false;
      if (stepNext) app().pinnedGameKey[0] = '\0';
      // Keep the chosen game in place without spending its turn behind the splash.
      if (!firstGameShown) rotation.slotStart = now;
      const bool wasRecapping = rotation.showingRecap;
      have = startup.canDisplay(app().games, app().pinnedGameKey) &&
             rotation.current(app().games, now, dwell, g, slotElapsed, &hasMultiple, stepNext, &slotDwell,
                              app().pinnedGameKey, app().settings.leagueOrder, resetRot, 0, !startup.canShowIdle(),
                              app().settings.gamePriority);
      // The initial fast check may have fallen inside the broadcast delay,
      // when the public score was still playing. Re-arm it on release.
      if (!wasRecapping && rotation.showingRecap && loneIntermission(app().games) >= 0)
        app().focusRequested = true;
      waitingForScore = have && !firstGameShown && g.syncing;
      copyStr(app().activeGameKey, sizeof(app().activeGameKey), have && !waitingForScore ? g.key : "");
      favLive = RotationEngine::hasLiveFavorite(app().games);
      scoresStale = have && scoresExpired(now,
          (g.state == GS_LIVE || g.state == GS_BREAK) && g.observedMs ? g.observedMs : app().lastFetchMs,
          g.state == GS_LIVE || g.state == GS_BREAK);
    }
    if (inTimeWindow(schedCopy.quietHoursEnabled, schedCopy.quietStartMin, schedCopy.quietEndMin) && !favLive) {
      portal.quietFrame = true;
      renderer.blank();
    } else if (scoresStale) {
      renderer.message("SCORES", "STALE", "RETRYING", 0xFF6644);
    } else if (have && !waitingForScore) {
      if (!firstGameShown) {
        firstGameShown = true;
        logf("First game on display at %lu ms", (unsigned long)now);
      }
      renderer.drawGame(g, now, slotElapsed, slotDwell, hasMultiple);
    } else if (!have && (startup.canShowIdle() || firstGameShown)) {
      if (!firstGameShown) {
        firstGameShown = true;
        logf("Idle clock on display at %lu ms", (unsigned long)now);
      }
      renderer.drawIdleClock();
    } else if (!have && now - splashStart >= 60000UL && !RemoteUpdater::clockReady()) {
      renderer.message("WAITING", "FOR TIME", "SYNC");
    } else if (!have && initialFetchFailed && now > 30000) {
      renderer.message("NO DATA", "RETRYING");
    } else {
      renderer.splash(now - splashStart, 1.0f, g_bootIp);
    }
  }
  fb.flush(brightness);
}
