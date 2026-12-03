#pragma once
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <WiFiClientSecure.h>
#include "Config.h"
#include "RotationEngine.h"
#include "StorageManager.h"

struct AppState {
  Settings settings = defaultSettings();
  std::vector<GameInfo> games;
  volatile bool forceSync = false;   // web: sync remote config now
  volatile bool forceOta = false;    // web: check + install firmware now
  volatile bool updating = false;    // firmware flash in progress (renderer shows UPDATING)
  volatile bool apMode = false;
  volatile bool settingsChanged = false;
  String remoteStatus = "not checked yet";
  String fetchStatus = "starting";
  uint32_t lastFetchMs = 0;
};
inline AppState& app() {
  static AppState a;
  return a;
}

class RemoteUpdater {
 public:
  StorageManager& storage;
  explicit RemoteUpdater(StorageManager& s) : storage(s) {}

  static void setStatus(const String& s) {
    LockGuard g;
    app().remoteStatus = s;
    logf("remote: %s", s.c_str());
  }

  static bool getJson(const char* url, JsonDocument& doc) {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.useHTTP10(true);
    http.setTimeout(10000);
    if (!http.begin(client, url)) return false;
    http.addHeader("Cache-Control", "no-cache");
    int code = http.GET();
    if (code != 200) {
      http.end();
      setStatus(String("HTTP ") + code);
      return false;
    }
    DeserializationError e = deserializeJson(doc, http.getStream());
    http.end();
    return !e;
  }

  // Applies GitHub config.json when its configVersion is newer. Never touches WiFi.
  bool syncConfig() {
    JsonDocument doc;
    if (!getJson(REMOTE_CONFIG_URL, doc)) return false;
    LockGuard g;
    bool applied = storage.applyRemoteConfig(app().settings, doc);
    app().settingsChanged = applied;
    app().remoteStatus = applied ? String("config v") + app().settings.configVersion + " applied"
                                 : String("config up to date (v") + app().settings.configVersion + ")";
    logf("remote: %s", app().remoteStatus.c_str());
    return true;
  }

  static bool newer(const char* a, const char* b) {  // a > b ?
    int a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0;
    sscanf(a, "%d.%d.%d", &a1, &a2, &a3);
    sscanf(b, "%d.%d.%d", &b1, &b2, &b3);
    if (a1 != b1) return a1 > b1;
    if (a2 != b2) return a2 > b2;
    return a3 > b3;
  }

  // Returns true if the check was deferred (live game) so the caller can retry soon.
  bool checkFirmware(bool force) {
    JsonDocument doc;
    if (!getJson(REMOTE_VERSION_URL, doc)) return false;
    const char* ver = doc["version"] | "0.0.0";
#if USE_HUB75
    const char* url = doc["url_hub75"] | "";
#else
    const char* url = doc["url_sim"] | "";
#endif
    if (!newer(ver, FW_VERSION) || !strlen(url)) {
      setStatus(String("firmware up to date (") + FW_VERSION + ")");
      return false;
    }
    bool live;
    {
      LockGuard g;
      live = RotationEngine::hasLiveImportant(app().games);
    }
    if (live && !force) {
      setStatus(String("firmware ") + ver + " deferred: live game in progress");
      return true;
    }
    setStatus(String("installing firmware ") + ver);
    app().updating = true;
    delay(300);
    WiFiClientSecure client;
    client.setInsecure();
    httpUpdate.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    httpUpdate.rebootOnUpdate(true);
    t_httpUpdate_return r = httpUpdate.update(client, url);
    app().updating = false;
    setStatus(String("firmware update failed: ") + httpUpdate.getLastErrorString());
    (void)r;
    return false;
  }
};
