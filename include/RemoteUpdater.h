#pragma once
#include <ArduinoJson.h>
#include <atomic>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <time.h>
#include "Config.h"
#include "BroadcastSync.h"
#include "RootCerts.h"
#include "ReleaseRules.h"
#include "RotationEngine.h"
#include "StorageManager.h"

struct AppState {
  Settings settings = defaultSettings();
  std::vector<GameInfo> games;
  BroadcastBuffer broadcasts;
  volatile bool forceSync = false;      // web: sync remote config now
  std::atomic<OtaRequest> otaRequest{OtaRequest::None};
  bool otaBusy = false;
  String otaVersion;  // Version offered to the user. Revalidate before installing.
  std::atomic<bool> focusRequested{false}; // wake the network task's idle focus schedule
  volatile bool forceNextGame = false;  // web: advance rotation immediately
  bool resetRotation = false;          // explicit order or favorite edits only
  bool resetOnPublish = false;         // wait for the new favorite flags
  volatile bool updating = false;       // firmware flash in progress (renderer shows UPDATING)
  volatile bool apMode = false;
  volatile bool settingsChanged = false;
  volatile uint32_t netPauseUntilMs = 0;  // pause background ESPN fetches while settings are being saved
  volatile uint32_t portalUntilMs = 0;
  volatile uint32_t linkRecoveries = 0;
  volatile uint32_t lastTransportOk = 0;
  volatile bool queueWaiting = false;
  volatile bool netTlsBusy = false;       // true while Core 0 holds an active outbound TLS socket
  char activeGameKey[18] = "";
  char pinnedGameKey[18] = "";
  String remoteStatus = "not checked yet";
  String fetchStatus = "starting";
  uint32_t lastFetchMs = 0;
  uint32_t lastSweepMs = 0;
  bool partial = false;
  BoardStartup startup;
  bool hardwareReady = false;
  bool setupRequested = false;
  const char* resetReason = "unknown";
};
inline AppState& app() {
  static AppState a;
  return a;
}

inline void pauseNetwork(uint32_t duration) {
  LockGuard lock;
  app().netPauseUntilMs = millis() + duration;
}

inline bool networkPaused() {
  LockGuard lock;
  uint32_t deadline = app().netPauseUntilMs;
  if (deadline && !deadlineDue(millis(), deadline)) return true;
  app().netPauseUntilMs = 0;
  return false;
}

// Yield between ESPN requests so a manual update doesn't wait for a full sweep.
inline bool scoresPaused() {
  return app().otaRequest.load() != OtaRequest::None || networkPaused();
}

class RemoteUpdater {
 public:
  enum class OtaResult : uint8_t { UpToDate, Available, Deferred, Failed };
  StorageManager& storage;
  explicit RemoteUpdater(StorageManager& s) : storage(s) {}

  static void setStatus(const String& s) {
    LockGuard g;
    app().remoteStatus = s;
    logf("remote: %s", s.c_str());
  }

  static bool clockReady() { return time(nullptr) >= MIN_VALID_EPOCH; }

  static bool tlsReady() {
    const auto block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return ESP.getMaxAllocHeap() >= MIN_TLS_CONTIG_HEAP && tlsBuffersFit(block, ESP.getFreeHeap());
  }

  static bool isValidSha256Hex(const char* s) {
    if (!s || strlen(s) != 64) return false;
    for (int i = 0; i < 64; i++) {
      char c = s[i];
      bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
      if (!hex) return false;
    }
    return true;
  }

  static bool isAllowedOtaHost(const String& url) {
    if (!url.startsWith("https://")) return false;
    int hostStart = 8;
    int slash = url.indexOf('/', hostStart);
    String host = (slash > hostStart) ? url.substring(hostStart, slash) : url.substring(hostStart);
    int colon = host.indexOf(':');
    if (colon >= 0) host = host.substring(0, colon);
    host.toLowerCase();
    return host == "github.com" || host == "objects.githubusercontent.com" ||
           host == "release-assets.githubusercontent.com" || host == "codeload.github.com";
  }

  // Appends a changing query param so GitHub's raw CDN never serves a stale version.json/config.json.
  static String cacheBustUrl(const char* url) {
    String u = url;
    u += (u.indexOf('?') >= 0) ? "&t=" : "?t=";
    u += String((unsigned long)time(nullptr));
    return u;
  }

  static bool getJson(const String& url, JsonDocument& doc, bool fullBundle = false) {
    if (!clockReady()) {
      setStatus("waiting for clock sync");
      return false;
    }
    if (!tlsReady()) {
      setStatus("Low memory. Try again shortly.");
      return false;
    }
    WiFiClientSecure client;
    bool smallBundle = !fullBundle && url.startsWith("https://raw.githubusercontent.com/");
    client.setCACert(smallBundle ? FEED_CA : ROOT_CA_CERTS);
    client.setHandshakeTimeout(10);
    HTTPClient http;
    http.useHTTP10(true);
    http.setConnectTimeout(8000);
    http.setTimeout(10000);
    if (!http.begin(client, url)) {
      setStatus("Could not start update check. Try again.");
      return false;
    }
    http.addHeader("Cache-Control", "no-cache");
    http.addHeader("User-Agent", "Mozilla/5.0 ESP32Scoreboard");
    http.addHeader("Accept-Encoding", "identity");
    int code = http.GET();
    if (code != 200) {
      client.stop();
      http.end();
      if (code < 0 && smallBundle) return getJson(url, doc, true);
      if (code == HTTPC_ERROR_CONNECTION_REFUSED) setStatus("Couldn't connect to check for updates. Try again.");
      else setStatus(String("HTTP ") + code);
      return false;
    }
    DeserializationError e = deserializeJson(doc, http.getStream(), DeserializationOption::NestingLimit(16));
    client.stop();
    http.end();
    if (e) {
      setStatus(String("JSON error: ") + e.c_str());
      return false;
    }
    return true;
  }

  // Applies GitHub config.json only for uncustomized boards (or when forced via web UI). Never touches WiFi.
  bool syncConfig(bool force = false) {
    JsonDocument doc;
    if (!getJson(cacheBustUrl(REMOTE_CONFIG_URL), doc)) return false;
    LockGuard g;
    bool applied = storage.applyRemoteConfig(app().settings, doc, force);
    if (applied) app().settingsChanged = true;
    if (applied) {
      app().remoteStatus = String("config v") + app().settings.configVersion + " applied";
    } else if (!force && app().settings.userCustomized) {
      app().remoteStatus = "custom settings preserved";
    } else {
      app().remoteStatus = String("config up to date (v") + app().settings.configVersion + ")";
    }
    logf("remote: %s", app().remoteStatus.c_str());
    return true;
  }

  // Streams firmware over TLS-verified HTTPS into the inactive OTA slot with allowlisted redirects
  // and mandatory SHA-256 verification. Active partition is untouched if WiFi or power is lost mid-update.
  bool downloadAndFlash(const String& startUrl, const char* expectedSha256) {
    if (!esp_ota_get_next_update_partition(nullptr)) {
      setStatus("OTA failed: no inactive partition");
      return false;
    }
    if (!startUrl.startsWith(REMOTE_RELEASE_PREFIX)) {
      setStatus("OTA rejected: untrusted URL");
      return false;
    }
    if (!isValidSha256Hex(expectedSha256)) {
      setStatus("OTA rejected: missing/invalid sha256");
      return false;
    }

    using Step = OtaDownloadStep;
    String curUrl = startUrl;
    auto request = [&]() -> Step {
      kickNetWatchdog();
      // Recheck after a redirect or backoff, before allocating another TLS client.
      if (WiFi.status() != WL_CONNECTED) {
        setStatus("WiFi disconnected. Try again when connected.");
        return Step::Failed;
      }
      if (!tlsReady()) {
        setStatus("Low memory. Try the update again shortly.");
        return Step::Failed;
      }
      if (!isAllowedOtaHost(curUrl)) {
        setStatus("OTA rejected: disallowed redirect host");
        return Step::Failed;
      }
      WiFiClientSecure client;
      client.setCACert(ROOT_CA_CERTS);
      client.setHandshakeTimeout(10);
      HTTPClient http;
      http.useHTTP10(true);
      http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      http.setConnectTimeout(8000);
      http.setTimeout(15000);
      const char* hdrs[] = {"Location"};
      http.collectHeaders(hdrs, 1);
      if (!http.begin(client, curUrl)) {
        setStatus("OTA failed: connect setup");
        return Step::Failed;
      }
      http.addHeader("Cache-Control", "no-cache");
      int code = http.GET();

      if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
        String loc = http.header("Location");
        client.stop();
        http.end();
        if (!loc.length()) {
          setStatus("OTA failed: empty redirect");
          return Step::Failed;
        }
        curUrl = loc;
        return Step::Redirect;
      }

      if (code != 200) {
        client.stop();
        http.end();
        if (code == HTTPC_ERROR_CONNECTION_REFUSED) {
          // HTTPClient maps DNS, socket and TLS connect failures to -1.
          // Never log a signed asset URL.
          char detail[64] = {};
          const int tlsError = client.lastError(detail, sizeof(detail));
          logf("OTA connect failed at %s tls=%d heap=%u dataBlock=%u",
               curUrl == startUrl ? "release" : "asset", tlsError, (unsigned)ESP.getFreeHeap(),
               (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
          return Step::ConnectFailed;
        }
        setStatus(String("OTA HTTP ") + code);
        return Step::Failed;
      }

      int contentLen = http.getSize();
      size_t freeSpace = ESP.getFreeSketchSpace();
      if (contentLen <= 0 || (size_t)contentLen > freeSpace) {
        client.stop();
        http.end();
        setStatus("OTA failed: invalid firmware size");
        return Step::Failed;
      }

      WiFiClient* stream = http.getStreamPtr();
      if (!stream) {
        client.stop();
        http.end();
        setStatus("Firmware download disconnected. Try again.");
        return Step::Failed;
      }
      if (!Update.begin((size_t)contentLen, U_FLASH)) {
        String err = Update.errorString();
        client.stop();
        http.end();
        setStatus(String("OTA begin failed: ") + err);
        return Step::Failed;
      }

      mbedtls_sha256_context sha;
      mbedtls_sha256_init(&sha);
      mbedtls_sha256_starts_ret(&sha, 0);

      uint8_t buf[2048];
      size_t written = 0;
      uint32_t lastReadMs = millis();
      bool ok = true;

      while (written < (size_t)contentLen) {
        kickNetWatchdog();
        if (WiFi.status() != WL_CONNECTED) {
          ok = false;
          break;
        }
        int avail = stream->available();
        if (avail > 0) {
          size_t toRead = min((size_t)avail, min(sizeof(buf), (size_t)contentLen - written));
          // Read a TLS block directly. Stream::readBytes reads one byte at a time.
          int n = stream->read(buf, toRead);
          if (n <= 0) {
            ok = false;
            break;
          }
          lastReadMs = millis();
          mbedtls_sha256_update_ret(&sha, buf, (size_t)n);
          if (Update.write(buf, (size_t)n) != (size_t)n) {
            ok = false;
            break;
          }
          written += (size_t)n;
        } else {
          if (!http.connected() || (millis() - lastReadMs > 15000)) {
            ok = false;
            break;
          }
          delay(1);
        }
      }

      uint8_t digest[32];
      mbedtls_sha256_finish_ret(&sha, digest);
      mbedtls_sha256_free(&sha);
      client.stop();
      http.end();

      if (!ok || written != (size_t)contentLen) {
        Update.abort();
        setStatus("OTA failed: incomplete stream");
        return Step::Failed;
      }

      char hexDigest[65];
      for (int i = 0; i < 32; i++) snprintf(hexDigest + i * 2, 3, "%02x", digest[i]);
      hexDigest[64] = '\0';

      if (strcasecmp(hexDigest, expectedSha256) != 0) {
        Update.abort();
        setStatus("OTA rejected: sha256 mismatch");
        return Step::Failed;
      }

      if (!Update.end(true)) {
        String err = Update.errorString();
        Update.abort();
        setStatus(String("OTA finalize failed: ") + err);
        return Step::Failed;
      }

      setStatus("OTA verified, rebooting");
      delay(300);
      ESP.restart();
      return Step::Installed;
    };

    const auto result = runOtaDownload(request, [](uint32_t waitMs) {
      kickNetWatchdog();
      delay(waitMs);
    });
    if (result == Step::Redirect) setStatus("OTA failed: too many redirects");
    if (result == Step::ConnectFailed) setStatus("Couldn't connect to the firmware download. Try again.");
    return result == Step::Installed;
  }

  OtaResult checkFirmware(OtaTrigger trigger) {
    kickNetWatchdog();
    if (WiFi.status() != WL_CONNECTED) {
      setStatus("OTA skipped: WiFi offline");
      return OtaResult::Failed;
    }
    JsonDocument doc;
    if (!getJson(cacheBustUrl(REMOTE_VERSION_URL), doc)) return OtaResult::Failed;
    const char* ver = doc["version"] | "0.0.0";
#if USE_HUB75
    const char* url = doc["url_hub75"] | "";
    const char* sha = doc["sha256_hub75"] | "";
#else
    const char* url = doc["url_sim"] | "";
    const char* sha = doc["sha256_sim"] | "";
#endif
    if (!strlen(url) || strncmp(url, REMOTE_RELEASE_PREFIX, strlen(REMOTE_RELEASE_PREFIX)) ||
        !isValidSha256Hex(sha) || !doc["version"].is<const char*>() || strlen(ver) > 23) {
      setStatus("Invalid update information. Try again later.");
      return OtaResult::Failed;
    }
    if (!semverNewer(ver, FW_VERSION)) {
      LockGuard g;
      app().otaVersion = "";
      setStatus("Up to date");
      return OtaResult::UpToDate;
    }
    {
      LockGuard g;
      const bool ask = requiresInstallChoice(trigger, app().otaVersion.c_str(), ver);
      app().otaVersion = ver;
      if (ask) {
        setStatus("Update available");
        return OtaResult::Available;
      }
      if (deferForGame(trigger, RotationEngine::hasLiveImportant(app().games))) {
        setStatus("Automatic installation will wait until live play ends.");
        return OtaResult::Deferred;
      }
    }
    setStatus(String("Installing ") + ver);
    app().updating = true;
    delay(300);
    bool ok = downloadAndFlash(String(url), sha);
    if (!ok) app().updating = false;
    return ok ? OtaResult::UpToDate : OtaResult::Failed;
  }
};
