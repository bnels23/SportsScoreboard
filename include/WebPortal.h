#pragma once
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <algorithm>
#include <esp_task_wdt.h>
#include "CaptiveDns.h"
#include "FrameBuffer.h"
#include "GolfJson.h"
#include "RemoteUpdater.h"
#include "PortalGzip.h"

static const char SETUP_HTML[] PROGMEM = R"rawliteral(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Scoreboard WiFi Setup</title>
<style>
*{box-sizing:border-box}
body{margin:0;background:#080e1a;color:#f4f7fc;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",system-ui,sans-serif;font-size:15px;line-height:1.45}
.wrap{max-width:460px;margin:0 auto;padding:20px 16px 40px}
.hdr{margin:0 0 14px}
.hdr h1{margin:0;font-size:1.3rem;letter-spacing:-0.02em}
.hdr p{margin:4px 0 0;font-size:0.875rem;color:#bccada}
.card{background:#111b2e;border:1px solid #273752;border-radius:4px;padding:18px;display:flex;flex-direction:column;gap:14px}
.field{display:flex;flex-direction:column;gap:6px}
label{font-weight:600;font-size:0.9rem}
.row{display:flex;gap:8px;align-items:center}
.row .grow{flex:1 1 0;min-width:0}
input,select{font-family:inherit;font-size:16px;color:#f4f7fc;background:#111b2e;border:1px solid #3c5070;border-radius:4px;padding:10px 12px;min-height:44px;width:100%}
input:focus,select:focus{outline:none;border-color:#c4fb5e;box-shadow:0 0 0 3px rgba(196,30,58,0.14)}
.pw{position:relative;display:flex;align-items:center}
.pw input{padding-right:64px}
.pw button{position:absolute;right:6px;background:transparent;border:0;padding:8px;font-size:0.85rem;font-weight:600;color:#bccada;cursor:pointer}
.btn{font-family:inherit;font-size:15px;font-weight:600;padding:10px 16px;min-height:44px;border-radius:4px;border:1px solid #3c5070;background:#111b2e;color:#f4f7fc;cursor:pointer;white-space:nowrap}
.btn-primary{background:#c4fb5e;border-color:#c4fb5e;color:#080e1a;width:100%}
.btn-primary:active{background:#a3162e}
.st{margin:0;font-size:0.875rem;color:#bccada;min-height:1.25em}
.st.ok{color:#46e39b;font-weight:600}
.st.err{color:#ffb397;font-weight:600}
.foot{margin-top:16px;text-align:center;font-size:0.85rem}
.foot a{color:#bccada}
</style>
</head>
<body>
<main class="wrap">
  <div class="hdr">
    <h1>Sports Scoreboard WiFi</h1>
    <p>Add a 2.4 GHz network</p>
  </div>
  <section id="wifi" class="card">
    <div class="field">
      <label for="ssid">WiFi network</label>
      <div class="row">
        <select id="ssid" class="grow"><option value="">Loading networks...</option></select>
        <button type="button" class="btn" onclick="scan(true)">Rescan</button>
      </div>
      <input type="text" id="ssidCustom" placeholder="Or type network name manually" autocomplete="off" autocorrect="off" autocapitalize="none">
    </div>
    <div class="field">
      <label for="pass">Password</label>
      <div class="pw">
        <input id="pass" type="password" autocomplete="current-password">
        <button type="button" onclick="togglePass(this)">Show</button>
      </div>
    </div>
    <button id="go" type="button" class="btn btn-primary" onclick="saveWifi()">Save &amp; connect</button>
    <p id="wf" class="st" aria-live="polite"></p>
  </section>
  <p class="foot"><a href="/dashboard">Open full scoreboard settings</a></p>
</main>
<script>
const $=id=>document.getElementById(id);
function esc(t){return String(t||'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
function togglePass(b){const p=$('pass'),s=p.type==='password';p.type=s?'text':'password';b.textContent=s?'Hide':'Show'}
let tmr=null;
function scan(fresh,tries){
  tries=tries||0;
  clearTimeout(tmr);
  if(tries===0){$('wf').className='st';$('wf').textContent=fresh?'Scanning nearby networks...':'Loading nearby networks...';}
  fetch(fresh&&tries===0?'/api/wifi/scan?fresh=1':'/api/wifi/scan').then(r=>r.json()).then(res=>{
    if(res&&res.scanning){
      if(tries<15)tmr=setTimeout(()=>scan(false,tries+1),800);
      else{$('wf').className='st err';$('wf').textContent='Scan timed out. You can type your network name above.';}
      return;
    }
    const l=(res&&res.networks)?res.networks:[];
    $('ssid').innerHTML=l.length?l.map(n=>`<option value="${esc(n)}">${esc(n)}</option>`).join(''):'<option value="">No networks found (type below)</option>';
    $('wf').className='st';
    $('wf').textContent=l.length?(l.length+' networks found'):'No networks found. Type your network name above.';
  }).catch(()=>{$('wf').className='st err';$('wf').textContent='Could not scan networks. Type your network name above.';});
}
function saveWifi(){
  const net=$('ssidCustom').value.trim()||$('ssid').value;
  const pw=$('pass').value;
  if(!net){$('wf').className='st err';$('wf').textContent='Choose or type a WiFi network name first.';return}
  if(pw.length>0&&pw.length<8){$('wf').className='st err';$('wf').textContent='WiFi password must be at least 8 characters (or blank for open WiFi).';return}
  $('go').disabled=true;
  $('wf').className='st';$('wf').textContent='Saving WiFi settings...';
  fetch('/api/wifi/save',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({ssid:net,pass:pw})})
    .then(r=>r.json()).then(r=>{
      if(r&&r.ok){
        $('wf').className='st ok';
        $('wf').textContent='Saved! Trying '+net+'. Reconnect your phone to '+net+', then open http://'+(r.hostname||'scoreboard')+'.local';
      }else{
        $('go').disabled=false;
        $('wf').className='st err';
        $('wf').textContent=(r&&r.err)?('Failed: '+r.err):'Failed to save WiFi settings.';
      }
    }).catch(()=>{
      $('go').disabled=false;
      $('wf').className='st err';
      $('wf').textContent='Connection lost while saving. Try again.';
    });
}
scan(false,0);
</script>
</body>
</html>)rawliteral";

// A single gzip member is served directly from flash. The ROM inflater handles
// clients that require identity encoding using the build's 4 KiB history window.
#include <esp32/rom/miniz.h>
#include <memory>


// Copies src into dst JSON-escaped (drops control chars, escapes quote/backslash). Always NUL-terminates.
static void jsonEscapeCopy(char* dst, size_t dstLen, const char* src) {
  size_t o = 0;
  for (size_t i = 0; src && src[i] && o + 2 < dstLen; i++) {
    unsigned char c = (unsigned char)src[i];
    if (c < 0x20 || c > 0x7E) continue;
    if (c == '"' || c == '\\') dst[o++] = '\\';
    dst[o++] = (char)c;
  }
  if (dstLen) dst[o] = '\0';
}

class WebPortal {
 public:
  WebServer server{80};
  CaptiveDnsServer dns;
  FrameBuffer& fb;
  StorageManager& storage;
  bool apMode = false, apReady = false, quietFrame = false;

  String apPass;
  bool pendingReboot = false;
  uint32_t rebootAtMs = 0;
  std::vector<String> cachedNets;
  bool hasCachedNets = false;

  WebPortal(FrameBuffer& f, StorageManager& s) : fb(f), storage(s) {}

  void cacheScanResults(int n) {
    struct NetEntry {
      String ssid;
      int32_t rssi;
    };
    std::vector<NetEntry> nets;
    for (int i = 0; i < n; i++) {
      String s = WiFi.SSID(i);
      if (!s.length()) continue;
      int32_t r = WiFi.RSSI(i);
      bool found = false;
      for (auto& e : nets) {
        if (e.ssid == s) {
          if (r > e.rssi) e.rssi = r;
          found = true;
          break;
        }
      }
      if (!found) nets.push_back({s, r});
    }
    std::sort(nets.begin(), nets.end(), [](const NetEntry& a, const NetEntry& b) { return a.rssi > b.rssi; });
    cachedNets.clear();
    for (size_t i = 0; i < nets.size() && i < 32; i++) cachedNets.push_back(nets[i].ssid);
    hasCachedNets = true;
  }

  void sendCachedNetsJson() {
    JsonDocument d;
    d["scanning"] = false;
    JsonArray a = d["networks"].to<JsonArray>();
    for (const auto& s : cachedNets) a.add(s);
    String out;
    serializeJson(d, out);
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", out);
  }

  void sendCaptiveRedirect() {
    String url = String("http://") + WiFi.softAPIP().toString() + "/";
    server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
    server.sendHeader("Pragma", "no-cache");
    server.sendHeader("Location", url);
    server.send(302, "text/html",
                "<!doctype html><html><head><meta http-equiv=\"refresh\" content=\"0;url=" + url +
                "\"><title>WiFi Setup</title></head><body><a href=\"" + url +
                "\">Open Sports Scoreboard WiFi Setup</a></body></html>");
  }

  void startAp() {
    apMode = true;
    app().apMode = true;
    apPass = "";
    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    for (int i = 0; i < 8; ++i) apPass += alphabet[esp_random() & 31];
    // Stop any failed STA auto-reconnect so it never channel-hops away from the SoftAP.
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false);
    // Pre-scan nearby networks BEFORE starting SoftAP so phones get the list instantly
    // without radio channel-hopping mid-connection.
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    int n = WiFi.scanNetworks(false, false, false, 180);
    if (n >= 0) cacheScanResults(n);
    WiFi.scanDelete();

    IPAddress apIp(192, 168, 4, 1);
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false);
    apReady = apPass.length() == 8 && WiFi.softAPConfig(apIp, apIp, IPAddress(255, 255, 255, 0)) &&
              WiFi.softAP("Scoreboard-Setup", apPass.c_str(), 1, false, 4) && dns.start(53, WiFi.softAPIP());
    logf("Setup network %s", apReady ? "started" : "failed");
  }

  void startMdns(const String& host = "scoreboard") {
    String h = sanitizeHostname(host.c_str());
    MDNS.end();
    if (MDNS.begin(h.c_str())) {
      MDNS.addService("http", "tcp", 80);
      MDNS.addServiceTxt("http", "tcp", "fw", FW_VERSION);
      logf("mDNS started: http://%s.local", h.c_str());
    } else {
      logf("mDNS start failed");
    }
  }

  static String originHost(const String& origin) {
    int scheme = origin.indexOf("://");
    if (scheme < 0) return "";
    int start = scheme + 3;
    int slash = origin.indexOf('/', start);
    return (slash > start) ? origin.substring(start, slash) : origin.substring(start);
  }

  // Blocks cross-site browser POSTs (CSRF) and oversized payloads.
  bool requireValidPost(size_t maxBody = 4096, bool requireStation = true) {
    if (requireStation && apMode) {
      server.send(403, "application/json", R"({"ok":false,"err":"Unavailable in setup mode"})");
      return false;
    }
    if (server.hasHeader("Origin")) {
      String orig = originHost(server.header("Origin"));
      String host = server.header("Host");
      if (!orig.length() || !host.length() || !orig.equalsIgnoreCase(host)) {
        server.send(403, "application/json", "{\"ok\":false,\"err\":\"forbidden origin\"}");
        return false;
      }
    }
    if (server.arg("plain").length() > maxBody) {
      server.send(413, "application/json", "{\"ok\":false,\"err\":\"payload too large\"}");
      return false;
    }
    return true;
  }

  void requestUpdate(OtaRequest request) {
    if (!requireValidPost(256)) return;
    JsonDocument d;
    if (request == OtaRequest::Install &&
        deserializeJson(d, server.arg("plain"), DeserializationOption::NestingLimit(2))) {
      server.send(400, "application/json", R"({"ok":false,"err":"Missing firmware version"})");
      return;
    }
    const char* error = nullptr;
    {
      LockGuard g;
      if (app().otaBusy || app().updating) error = "An update is already in progress";
      else if (request == OtaRequest::Install &&
               (app().otaVersion.isEmpty() || app().otaVersion != (d["version"] | "")))
        error = "Update changed. Check again.";
      else {
        app().remoteStatus = request == OtaRequest::Install ? "Preparing installation…" : "Checking for updates…";
        app().otaBusy = true;
        app().otaRequest = request;
      }
    }
    server.sendHeader("Connection", "close");
    if (error) server.send(409, "application/json", String("{\"ok\":false,\"err\":\"") + error + "\"}");
    else server.send(202, "application/json", "{\"ok\":true}");
  }

  void serveDashboard() {
    app().lastTransportOk = millis();
    // Let the current handshake finish. Stop subsequent ones briefly while the
    // dashboard loads its HTML and initial settings on the other core.
    app().portalUntilMs = millis() + 2400UL;
    uint32_t start = millis();
    while (app().netTlsBusy && millis() - start < 1400UL) delay(10);
    server.client().setTimeout(2);
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Connection", "close");
    server.sendHeader("Vary", "Accept-Encoding");
    String enc = server.header("Accept-Encoding");
    if (enc.indexOf("gzip") >= 0 && enc.indexOf("gzip;q=0") < 0) {
      server.sendHeader("Content-Encoding", "gzip");
      server.send_P(200, "text/html", (const char*)PORTAL_GZIP, sizeof(PORTAL_GZIP));
    } else {
      struct DecodeBuffer { tinfl_decompressor decoder; uint8_t ring[4096]; };
      std::unique_ptr<DecodeBuffer> buf(new (std::nothrow) DecodeBuffer);
      if (!buf) { server.send(503, "text/plain", "Retry shortly"); return; }
      tinfl_init(&buf->decoder);
      const uint8_t* src = PORTAL_GZIP + 10;
      size_t left = sizeof(PORTAL_GZIP) - 18;
      server.setContentLength(PORTAL_SIZE);
      server.send(200, "text/html", "");
      while (server.client().connected()) {
        size_t consumed = left, n = sizeof(buf->ring);
        tinfl_status result = tinfl_decompress(&buf->decoder, src, &consumed,
            buf->ring, buf->ring, &n, 0);
        if (n) server.sendContent((const char*)buf->ring, n);
        if (result != TINFL_STATUS_HAS_MORE_OUTPUT || !n) break;
        src += consumed;
        left -= consumed;
        esp_task_wdt_reset();
      }
    }
  }

  void begin() {
    const char* hdrKeys[] = {"Origin", "Host", "Accept-Encoding"};
    server.collectHeaders(hdrKeys, 3);
    server.on("/api/wifi/profiles", HTTP_POST, [this]() {
      if (!requireValidPost(128)) return;
      WifiProfiles list;
      if (!storage.getWifiProfiles(list)) { server.send(503); return; }
      JsonDocument d;
      d["current"] = WiFi.SSID();
      JsonArray a = d["networks"].to<JsonArray>();
      for (uint8_t i = 0; i < list.count; ++i) a.add(list.entries[i].ssid);
      String out;
      out.reserve(measureJson(d));
      serializeJson(d, out);
      server.sendHeader("Cache-Control", "no-store");
      server.send(200, "application/json", out);
    });
    server.on("/api/wifi/forget", HTTP_POST, [this]() {
      if (!requireValidPost(256)) return;
      JsonDocument d;
      deserializeJson(d, server.arg("plain"), DeserializationOption::NestingLimit(2));
      String ssid = d["ssid"] | "";
      if (!ssid.length() || ssid == WiFi.SSID() || !storage.forgetWifi(ssid)) {
        server.send(400, "application/json", R"({"ok":false,"err":"Cannot forget this network"})");
        return;
      }
      server.send(200, "application/json", R"({"ok":true})");
    });
    server.on("/api/wifi/setup", HTTP_POST, [this]() {
      if (!requireValidPost(128)) return;
      server.send(200, "application/json", R"({"ok":true})");
      app().setupRequested = true;
    });

    server.on("/", HTTP_GET, [this]() {
      if (!apMode) { serveDashboard(); return; }
      server.sendHeader("Cache-Control", "no-store");
      server.sendHeader("Connection", "close");
      server.send_P(200, "text/html", SETUP_HTML);
    });
    server.on("/dashboard", HTTP_GET, [this]() { serveDashboard(); });
    server.on("/favicon.ico", HTTP_GET, [this]() { server.send(204, "image/x-icon", ""); });

    // Explicit OS captive portal probe endpoints (Apple CNA, Android, Windows NCSI, Firefox).
    auto captiveProbe = [this]() {
      if (apMode) sendCaptiveRedirect();
      else server.send(404, "text/plain", "not found");
    };
    const char* probePaths[] = {
        "/hotspot-detect.html", "/library/test/success.html", "/generate_204",
        "/gen_204",             "/connecttest.txt",           "/ncsi.txt",
        "/redirect",            "/fwlink",                    "/canonical.html",
        "/success.txt",         "/mobile/status.php",
    };
    for (const char* p : probePaths) server.on(p, HTTP_GET, captiveProbe);

    server.on("/api/frame", HTTP_GET, [this]() {
      server.client().setTimeout(2);
      server.sendHeader("Cache-Control", "no-store");
      server.sendHeader("Connection", "close");
      if (apMode || (app().netTlsBusy && ESP.getFreeHeap() < 65000) || ESP.getFreeHeap() < 46000) {
        server.send(204, "text/plain", "");
        return;
      }
      // The portal runs on the renderer's task, so the frame stays stable while sent.
      server.sendHeader("X-Game", app().activeGameKey);
      if (quietFrame) server.sendHeader("X-Quiet", "1");
      constexpr int rows = 8;
      static_assert(MATRIX_H % rows == 0, "incomplete frame block");
      uint8_t buf[MATRIX_W * rows * 2];
      server.setContentLength(MATRIX_W * MATRIX_H * 2);
      server.send(200, "application/octet-stream", "");
      for (int y = 0; y < MATRIX_H && server.client().connected(); y += rows) {
        fb.toRgb565(buf, y, rows);
        server.sendContent((const char*)buf, sizeof(buf));
      }
    });

    server.on("/api/state", HTTP_GET, [this]() {
      app().lastTransportOk = millis();
      server.client().setTimeout(2);
      JsonDocument d;
      {
        LockGuard g;
        d["fw"] = FW_VERSION;
        d["hostname"] = app().settings.hostname;
        d["ip"] = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
        d["rssi"] = WiFi.RSSI();
        d["apMode"] = apMode;
        uint32_t now = millis();
        d["mode"] = apMode ? "SETUP" : !RemoteUpdater::clockReady() ? "WAITING FOR TIME" :
                    !hasEnabledLeague(app().settings) ? "IDLE" :
                    staleBoard(now, app().lastFetchMs, app().games) ? "STALE" :
                    app().partial || (!app().startup.canRotate() && (app().startup.startedLive || app().startup.fastIdleReady)) ? "PARTIAL" :
                    !app().startup.canRotate() || !app().lastFetchMs ? "LOADING" : "LIVE ESPN";
        d["target"] = USE_HUB75 ? "hub75" : "sim";
        d["uptimeSec"] = (uint64_t)esp_timer_get_time() / 1000000ULL;
        d["ready"] = app().hardwareReady;
        d["linkRecoveries"] = app().linkRecoveries;
        d["fetchAgeSec"] = app().lastFetchMs ? (int)((now - app().lastFetchMs) / 1000) : -1;
        d["sweepAgeSec"] = app().lastSweepMs ? (int)((now - app().lastSweepMs) / 1000) : -1;
        d["games"] = (int)app().games.size();
        d["fetch"] = app().fetchStatus;
        d["remote"] = app().remoteStatus;
        d["otaBusy"] = app().otaBusy;
        d["otaVersion"] = app().otaVersion;
        d["activeKey"] = app().activeGameKey;
        d["pinnedKey"] = app().pinnedGameKey;
        d["loopStackFree"] = (uint32_t)uxTaskGetStackHighWaterMark(nullptr);
        d["heap"] = (uint32_t)ESP.getFreeHeap();
        d["maxAlloc"] = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        d["minHeap"] = (uint32_t)ESP.getMinFreeHeap();
        d["reset"] = app().resetReason;
      }
      String out;
      out.reserve(measureJson(d));
      serializeJson(d, out);
      server.sendHeader("Cache-Control", "no-store");
      server.sendHeader("Connection", "close");
      server.send(200, "application/json", out);
    });

    // Batched chunked streaming: peak heap stays minimal and short socket timeout prevents Core 1 WDT stalls.
    server.on("/api/games", HTTP_GET, [this]() {
      server.client().setTimeout(2);
      server.sendHeader("Cache-Control", "no-store");
      server.sendHeader("Connection", "close");
      if (app().netTlsBusy || ESP.getFreeHeap() < 55000) {
        app().queueWaiting = true;
        server.send(204, "text/plain", "");
        return;
      }
      server.setContentLength(CONTENT_LENGTH_UNKNOWN);
      server.send(200, "application/json", "");
      size_t n = 0;
      {
        LockGuard g;
        n = app().games.size();
      }
      char batch[1408];
      size_t blen = 0;
      batch[blen++] = '[';
      auto flushBatch = [&]() -> bool {
        if (blen == 0) return true;
        if (!server.client().connected()) return false;
        batch[blen] = '\0';
        server.sendContent(batch, blen);
        blen = 0;
        esp_task_wdt_reset();
        return server.client().connected();
      };
      for (size_t i = 0; i < n; i++) {
        GameInfo gm;
        {
          LockGuard g;
          if (i >= app().games.size()) break;
          gm = app().games[i];
        }
        const char* st = gm.state == GS_PRE ? "pre" : (gm.state == GS_FINAL ? "final" : (gm.state == GS_BREAK ? "break" : "live"));
        char chunk[512];
        int clen;
        if (gm.league == L_PGA) {
          const size_t prefix = i ? 1 : 0;
          if (prefix) chunk[0] = ',';
          clen = writeGolfGame(gm, st, chunk + prefix, sizeof(chunk) - prefix);
          if (!clen) break;
          clen += prefix;
        } else {
          char key[40], away[20], home[20], status[40], bc[20];
          jsonEscapeCopy(key, sizeof(key), gm.key);
          jsonEscapeCopy(away, sizeof(away), gm.awayAbbr);
          jsonEscapeCopy(home, sizeof(home), gm.homeAbbr);
          jsonEscapeCopy(status, sizeof(status), gm.statusText);
          jsonEscapeCopy(bc, sizeof(bc), gm.broadcast);
          clen = snprintf(chunk, sizeof(chunk),
                   "%s{\"key\":\"%s\",\"league\":\"%s\",\"away\":\"%s\",\"home\":\"%s\",\"awayScore\":%d,\"homeScore\":%d,"
                   "\"awayId\":\"%s\",\"homeId\":\"%s\",\"awayRank\":%d,\"homeRank\":%d,\"awayColor\":\"#%06X\",\"homeColor\":\"#%06X\",\"status\":\"%s\","
                   "\"state\":\"%s\",\"fav\":%s,\"primetime\":%s,\"crunch\":%s,\"upset\":%s,\"priority\":%d,\"broadcast\":\"%s\","
                   "\"syncing\":%s,\"syncDelaySec\":%u}",
                   i ? "," : "", key, leagueInfo(gm.league).tag, away, home, gm.awayScore, gm.homeScore, isValidTeamId(gm.awayId) ? gm.awayId : "", isValidTeamId(gm.homeId) ? gm.homeId : "", gm.awayRank,
                   gm.homeRank, (unsigned)(gm.awayColor & 0xFFFFFF), (unsigned)(gm.homeColor & 0xFFFFFF), status, st,
                   gm.isFavorite ? "true" : "false", gm.isPrimetime ? "true" : "false", gm.isCrunchTime ? "true" : "false",
                   gm.isUpsetAlert ? "true" : "false", gm.priority, bc, gm.syncing ? "true" : "false", (unsigned)gm.syncDelaySec);
        }
        if (clen <= 0) continue;
        if ((size_t)clen >= sizeof(chunk)) clen = (int)sizeof(chunk) - 1;
        if (blen + (size_t)clen + 2 >= sizeof(batch)) {
          if (!flushBatch()) break;
        }
        memcpy(batch + blen, chunk, (size_t)clen);
        blen += (size_t)clen;
      }
      if (server.client().connected()) {
        if (blen + 2 >= sizeof(batch)) flushBatch();
        batch[blen++] = ']';
        flushBatch();
        if (server.client().connected()) server.sendContent("", 0);
      }
    });

    server.on("/api/rotation/next", HTTP_POST, [this]() {
      if (!requireValidPost(256)) return;
      app().forceNextGame = true;
      server.sendHeader("Connection", "close");
      server.send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/pin", HTTP_POST, [this]() {
      if (!requireValidPost(256)) return;
      JsonDocument d;
      if (deserializeJson(d, server.arg("plain"), DeserializationOption::NestingLimit(4))) {
        server.sendHeader("Connection", "close");
        server.send(400, "application/json", "{\"ok\":false}");
        return;
      }
      const char* key = d["key"] | "";
      {
        LockGuard g;
        const bool changed = !strEq(app().pinnedGameKey, key);
        copyStr(app().pinnedGameKey, sizeof(app().pinnedGameKey), key);
        if (changed) app().focusRequested = key[0] != '\0';
      }
      server.sendHeader("Connection", "close");
      server.send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/settings", HTTP_GET, [this]() {
      server.client().setTimeout(2);
      JsonDocument d;
      {
        LockGuard g;
        settingsToJson(app().settings, d);
      }
      String out;
      out.reserve(measureJson(d));
      serializeJson(d, out);
      server.sendHeader("Cache-Control", "no-store");
      server.sendHeader("Connection", "close");
      server.send(200, "application/json", out);
    });

    server.on("/api/settings", HTTP_POST, [this]() {
      server.client().setTimeout(3);
      if (!requireValidPost(4096)) return;
      pauseNetwork(1200UL);
      JsonDocument d;
      if (deserializeJson(d, server.arg("plain"), DeserializationOption::NestingLimit(12))) {
        server.sendHeader("Connection", "close");
        server.send(400, "application/json", "{\"ok\":false,\"err\":\"invalid json\"}");
        return;
      }
      if (d.overflowed() || !d.is<JsonObject>() || (!d["favorites"].isNull() && !d["favorites"].is<JsonArray>()) ||
          d["favorites"].size() > 40) {
        server.send(400, "application/json", R"({"ok":false,"err":"Expected settings with up to 40 favorites"})");
        return;
      }
      for (JsonVariantConst fav : d["favorites"].as<JsonArrayConst>()) {
        const int league = leagueFromKey(fav["l"] | "");
        if (league < 0 || league == L_PGA || !isValidTeamId(fav["id"] | "")) {
          server.send(400, "application/json", R"({"ok":false,"err":"Invalid league or team ID"})");
          return;
        }
      }
      bool persist = d["persist"].is<bool>() ? d["persist"].as<bool>() : true;
      bool hostChanged = false;
      bool savedOk = true;
      String newHost;
      {
        LockGuard g;
        Settings cur = app().settings;
        String prevTz = cur.tzPosix;
        String prevHost = cur.hostname;
        int prevMax = cur.maxGames;
        uint8_t prevScope = cur.collegeScope;
        uint8_t prevConf = cur.prefConfMask;
        bool prevLeagues[L_COUNT];
        uint8_t prevOrder[L_COUNT];
        for (int i = 0; i < L_COUNT; i++) {
          prevLeagues[i] = cur.leagueOn[i];
          prevOrder[i] = cur.leagueOrder[i];
        }
        auto hashFavs = [](const std::vector<FavoriteTeam>& v) -> uint32_t {
          uint32_t h = 2166136261u;
          h = (h ^ (uint32_t)v.size()) * 16777619u;
          for (const auto& f : v) {
            h = (h ^ (uint32_t)f.league) * 16777619u;
            for (size_t k = 0; k < f.teamId.length(); k++) h = (h ^ (uint8_t)f.teamId[k]) * 16777619u;
          }
          return h;
        };
        uint32_t prevFavHash = hashFavs(cur.favorites);
        if (!settingsFromJson(cur, d, false)) {
          server.send(400, "application/json", R"({"ok":false,"err":"Check game priority and broadcast delay rules"})");
          return;
        }
        d.clear();  // free the incoming document BEFORE storage.save() builds its own
        bool orderChanged = false;
        for (int i = 0; i < L_COUNT; i++) {
          if (prevOrder[i] != cur.leagueOrder[i]) { orderChanged = true; break; }
        }
        bool favsChanged = (prevFavHash != hashFavs(cur.favorites));
        bool needRefetch = prevTz != cur.tzPosix || prevMax != cur.maxGames || prevScope != cur.collegeScope ||
                           prevConf != cur.prefConfMask || favsChanged || orderChanged ||
                           cur.gamePriority != app().settings.gamePriority;
        for (int i = 0; i < L_COUNT && !needRefetch; i++) needRefetch = prevLeagues[i] != cur.leagueOn[i];
        if (cur.hostname != prevHost) {
          hostChanged = true;
          newHost = cur.hostname;
        }
        if (persist) {
          cur.userCustomized = true;
          savedOk = storage.save(cur);
          logf("settings %s: %d favs, host=%s, heap=%u", savedOk ? "saved" : "SAVE FAILED",
               (int)cur.favorites.size(), cur.hostname.c_str(), (unsigned)ESP.getFreeHeap());
        }
        if (savedOk) {
          app().settings = std::move(cur);
          app().broadcasts.configure(app().games, app().settings.broadcastSync, millis());
          if (favsChanged) app().resetOnPublish = true;
          else if (orderChanged) app().resetRotation = true;
          if (needRefetch) app().settingsChanged = true;
        }
      }
      int savedFavs = 0;
      {
        LockGuard g;
        savedFavs = (int)app().settings.favorites.size();
      }
      server.sendHeader("Connection", "close");
      if (!savedOk) {
        server.send(500, "application/json", "{\"ok\":false,\"err\":\"flash write failed\"}");
        return;
      }
      char resp[64];
      snprintf(resp, sizeof(resp), "{\"ok\":true,\"favs\":%d}", savedFavs);
      server.send(200, "application/json", resp);
      if (hostChanged && !apMode) {
        WiFi.setHostname(newHost.c_str());
        startMdns(newHost);
      }
    });

    // Non-blocking async WiFi scan so Core 1 display and HTTP responses never freeze.
    // In AP mode, returns the pre-scanned cached list immediately unless ?fresh=1 is requested.
    server.on("/api/wifi/scan", HTTP_GET, [this]() {
      if (!apMode) { server.send(403); return; }
      bool fresh = server.hasArg("fresh");
      int n = WiFi.scanComplete();
      if (!fresh && apMode && hasCachedNets && n != WIFI_SCAN_RUNNING && n < 0) {
        sendCachedNetsJson();
        return;
      }
      if (fresh && n >= 0) {
        WiFi.scanDelete();
        n = WIFI_SCAN_FAILED;
      }
      if (n == WIFI_SCAN_FAILED) {
        WiFi.scanNetworks(true);
        server.sendHeader("Cache-Control", "no-store");
        server.send(202, "application/json", "{\"scanning\":true}");
        return;
      }
      if (n == WIFI_SCAN_RUNNING) {
        server.sendHeader("Cache-Control", "no-store");
        server.send(202, "application/json", "{\"scanning\":true}");
        return;
      }
      cacheScanResults(n);
      WiFi.scanDelete();
      sendCachedNetsJson();
    });

    server.on("/api/wifi/save", HTTP_POST, [this]() {
      if (!apMode || !apReady || server.client().localIP() != WiFi.softAPIP()) { server.send(403); return; }
      if (!requireValidPost(512, false)) return;
      JsonDocument d;
      if (deserializeJson(d, server.arg("plain"), DeserializationOption::NestingLimit(6)) || !d["ssid"].is<const char*>()) {
        server.send(400, "application/json", "{\"ok\":false,\"err\":\"invalid json\"}");
        return;
      }
      String ssid = d["ssid"].as<String>();
      String pass = d["pass"] | "";
      if (ssid.length() < 1 || ssid.length() > 32 || strlen(ssid.c_str()) != ssid.length()) {
        server.send(400, "application/json", "{\"ok\":false,\"err\":\"SSID must be 1-32 chars\"}");
        return;
      }
      if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63)) {
        server.send(400, "application/json", "{\"ok\":false,\"err\":\"password must be 8-63 chars\"}");
        return;
      }
      if (!storage.setWifi(ssid, pass)) {
        server.send(500, "application/json", R"({"ok":false,"err":"WiFi save failed. Check the network or free a slot (8 maximum)."})");
        return;
      }
      server.send(200, "application/json", String("{\"ok\":true,\"hostname\":\"") + sanitizeHostname(app().settings.hostname.c_str()) + "\"}");
      pendingReboot = true;
      rebootAtMs = millis() + 600;
    });

    server.on("/api/ota/check", HTTP_POST, [this]() { requestUpdate(OtaRequest::Check); });
    server.on("/api/ota/install", HTTP_POST, [this]() { requestUpdate(OtaRequest::Install); });

    server.onNotFound([this]() {
      if (apMode) {  // captive portal redirect
        sendCaptiveRedirect();
      } else {
        server.send(404, "text/plain", "not found");
      }
    });
    server.begin();
  }

  void loop() {
    if (apMode) dns.processNextRequest();
    server.handleClient();
    if (pendingReboot && (int32_t)(millis() - rebootAtMs) >= 0) {
      pendingReboot = false;
      ESP.restart();
    }
  }
};
