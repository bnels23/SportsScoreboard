#pragma once
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include "FrameBuffer.h"
#include "RemoteUpdater.h"

static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Scoreboard</title>
<style>
body{font-family:system-ui,sans-serif;background:#101216;color:#eee;margin:0;padding:12px;max-width:760px;margin:auto}
h1{font-size:20px;text-align:center}h2{font-size:15px;color:#9ab;margin:0 0 8px}
.card{background:#1b1e24;border-radius:10px;padding:12px;margin:10px 0}
canvas{width:100%;background:#000;border-radius:6px;image-rendering:pixelated}
label{display:block;margin:8px 0 2px;font-size:13px;color:#bbb}
input,select,button{font-size:15px;padding:7px;border-radius:6px;border:1px solid #444;background:#262a32;color:#eee}
input[type=range]{width:100%}button{cursor:pointer;background:#2b5fb4;border:0;margin:4px 4px 0 0}
button.red{background:#a33}.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.pill{display:inline-block;background:#262a32;border-radius:14px;padding:4px 10px;margin:3px;font-size:13px}
.pill b{cursor:pointer;color:#f77;margin-left:6px}small{color:#889}
</style></head><body>
<h1>Don's Sports Center</h1>
<div class="card"><canvas id="cv" width="640" height="320"></canvas><small id="st"></small></div>
<div class="card"><h2>Display</h2>
<label>Brightness <span id="bv"></span></label><input type="range" id="brightness" min="10" max="255">
<label>Seconds per game <span id="rv"></span></label><input type="range" id="rotationSec" min="3" max="30">
<label>Max non-favorite games in rotation <span id="mv"></span></label><input type="range" id="maxGames" min="5" max="40">
<label><input type="checkbox" id="quietHoursEnabled"> Quiet hours (blank unless a favorite is live)</label>
<div class="row"><input type="time" id="quietStart"> to <input type="time" id="quietEnd"></div>
<label>Timezone</label><select id="tz"><option value="CST6CDT,M3.2.0,M11.1.0">Central</option>
<option value="EST5EDT,M3.2.0,M11.1.0">Eastern</option><option value="MST7MDT,M3.2.0,M11.1.0">Mountain</option>
<option value="PST8PDT,M3.2.0,M11.1.0">Pacific</option></select>
<label><input type="checkbox" id="demoMode"> Demo mode (fake live games for testing)</label></div>
<div class="card"><h2>Leagues</h2><div id="leagues"></div></div>
<div class="card"><h2>Favorite teams</h2><div id="favs"></div>
<div class="row"><select id="fl"></select><input id="fid" placeholder="ESPN team id" size="9"><input id="fab" placeholder="Abbr" size="6">
<button onclick="addFav()">Add</button></div><small>Find team ids in ESPN team URLs (e.g. espn.com/college-football/team/_/id/66).</small></div>
<div class="card"><button onclick="save()">Save settings</button> <small id="sv"></small></div>
<div class="card"><h2>WiFi</h2><div class="row"><select id="ssid"></select><button onclick="scan()">Scan</button></div>
<label>Password</label><input id="pass" type="password"><br><button onclick="wifi()">Save &amp; reboot</button> <small id="wf"></small></div>
<div class="card"><h2>Remote updates</h2><label><input type="checkbox" id="autoRemoteSync"> Auto-check on boot and every 6 hours</label>
<button onclick="post('/api/remote/sync')">Sync config now</button><button onclick="post('/api/ota/check')">Install firmware update now</button>
<br><small id="rs"></small></div>
<script>
const LG=['nfl','cfb','cbb','wcbb','wnba','mlb','nba','nhl'],LN={nfl:'NFL',cfb:'College Football',cbb:"Men's College BB",wcbb:"Women's College BB",wnba:'WNBA',mlb:'MLB',nba:'NBA',nhl:'NHL'};
let S={};const $=i=>document.getElementById(i);
function post(u,b){return fetch(u,{method:'POST',body:b?JSON.stringify(b):''}).then(r=>r.json()).catch(e=>({}))}
LG.forEach(k=>{$('fl').innerHTML+=`<option value="${k}">${LN[k]}</option>`;
$('leagues').innerHTML+=`<label><input type="checkbox" id="lg_${k}"> ${LN[k]}</label>`});
function renderFavs(){$('favs').innerHTML=S.favorites.map((f,i)=>`<span class="pill">${f.abbr||f.id} <small>${f.l}</small><b onclick="S.favorites.splice(${i},1);renderFavs()">x</b></span>`).join('')}
function addFav(){if(!$('fid').value)return;S.favorites.push({l:$('fl').value,id:$('fid').value.trim(),abbr:$('fab').value.trim().toUpperCase()});$('fid').value='';$('fab').value='';renderFavs()}
function fill(){['brightness','rotationSec','maxGames','quietStart','quietEnd','tz'].forEach(k=>$(k).value=S[k]);
['quietHoursEnabled','demoMode','autoRemoteSync'].forEach(k=>$(k).checked=S[k]);
LG.forEach(k=>$('lg_'+k).checked=S.leagues[k]);$('bv').textContent=S.brightness;$('rv').textContent=S.rotationSec;$('mv').textContent=S.maxGames;renderFavs()}
function save(){['brightness','rotationSec','maxGames'].forEach(k=>S[k]=+$(k).value);['quietStart','quietEnd','tz'].forEach(k=>S[k]=$(k).value);
['quietHoursEnabled','demoMode','autoRemoteSync'].forEach(k=>S[k]=$(k).checked);LG.forEach(k=>S.leagues[k]=$('lg_'+k).checked);
post('/api/settings',S).then(()=>{$('sv').textContent='Saved '+new Date().toLocaleTimeString()})}
['brightness','rotationSec','maxGames'].forEach(k=>$(k).oninput=()=>{$({brightness:'bv',rotationSec:'rv',maxGames:'mv'}[k]).textContent=$(k).value;if(k=='brightness'){S.brightness=+$(k).value;post('/api/settings',{brightness:S.brightness})}});
function scan(){$('wf').textContent='Scanning...';fetch('/api/wifi/scan').then(r=>r.json()).then(l=>{$('ssid').innerHTML=l.map(n=>`<option>${n}</option>`).join('');$('wf').textContent=l.length+' networks'})}
function wifi(){post('/api/wifi/save',{ssid:$('ssid').value,pass:$('pass').value});$('wf').textContent='Saved. Rebooting - reconnect to the new network.'}
function info(){fetch('/api/state').then(r=>r.json()).then(s=>{$('st').textContent=`v${s.fw} | ${s.ip} | RSSI ${s.rssi} | ${s.mode} | ${s.games} games | fetch: ${s.fetch}`;$('rs').textContent=s.remote})}
const cv=$('cv'),cx=cv.getContext('2d');
function frame(){fetch('/api/frame').then(r=>r.arrayBuffer()).then(b=>{const d=new Uint8Array(b);cx.fillStyle='#000';cx.fillRect(0,0,640,320);
for(let y=0;y<32;y++)for(let x=0;x<64;x++){const i=(y*64+x)*2,v=(d[i]<<8)|d[i+1],r=(v>>11)<<3,g=((v>>5)&63)<<2,bl=(v&31)<<3;
cx.fillStyle=(r|g|bl)?`rgb(${r},${g},${bl})`:'#161616';cx.beginPath();cx.arc(x*10+5,y*10+5,4,0,7);cx.fill()}}).catch(()=>{})}
fetch('/api/settings').then(r=>r.json()).then(s=>{S=s;fill();scan();info()});
setInterval(frame,300);setInterval(info,5000);
</script></body></html>)rawliteral";

class WebPortal {
 public:
  WebServer server{80};
  DNSServer dns;
  FrameBuffer& fb;
  StorageManager& storage;
  bool apMode = false;

  WebPortal(FrameBuffer& f, StorageManager& s) : fb(f), storage(s) {}

  void startAp() {
    apMode = true;
    app().apMode = true;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP("Scoreboard-Setup");
    dns.start(53, "*", WiFi.softAPIP());
    logf("AP mode: Scoreboard-Setup at %s", WiFi.softAPIP().toString().c_str());
  }

  void startMdns() {
    if (MDNS.begin("scoreboard")) MDNS.addService("http", "tcp", 80);
  }

  void begin() {
    server.on("/", HTTP_GET, [this]() { server.send_P(200, "text/html", INDEX_HTML); });

    server.on("/api/frame", HTTP_GET, [this]() {
      static uint8_t buf[MATRIX_W * MATRIX_H * 2];
      fb.toRgb565(buf);
      server.sendHeader("Cache-Control", "no-store");
      server.send_P(200, "application/octet-stream", (const char*)buf, sizeof(buf));
    });

    server.on("/api/state", HTTP_GET, [this]() {
      JsonDocument d;
      LockGuard g;
      d["fw"] = FW_VERSION;
      d["ip"] = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
      d["rssi"] = WiFi.RSSI();
      d["mode"] = app().settings.demoMode ? "DEMO" : "LIVE ESPN";
      d["games"] = (int)app().games.size();
      d["fetch"] = app().fetchStatus;
      d["remote"] = app().remoteStatus;
      String out;
      serializeJson(d, out);
      server.send(200, "application/json", out);
    });

    server.on("/api/games", HTTP_GET, [this]() {
      JsonDocument d;
      JsonArray a = d.to<JsonArray>();
      {
        LockGuard g;
        for (auto& gm : app().games) {
          JsonObject o = a.add<JsonObject>();
          o["league"] = leagueInfo(gm.league).tag;
          o["away"] = gm.awayAbbr;
          o["home"] = gm.homeAbbr;
          o["awayScore"] = gm.awayScore;
          o["homeScore"] = gm.homeScore;
          o["awayRank"] = gm.awayRank;
          o["homeRank"] = gm.homeRank;
          char cbuf[8];
          snprintf(cbuf, sizeof(cbuf), "#%06X", (unsigned)gm.awayColor);
          o["awayColor"] = cbuf;
          snprintf(cbuf, sizeof(cbuf), "#%06X", (unsigned)gm.homeColor);
          o["homeColor"] = cbuf;
          o["status"] = gm.statusText;
          o["fav"] = gm.isFavorite;
          o["priority"] = gm.priority;
          o["broadcast"] = gm.broadcast;
        }
      }
      String out;
      serializeJson(d, out);
      server.send(200, "application/json", out);
    });

    server.on("/api/settings", HTTP_GET, [this]() {
      JsonDocument d;
      {
        LockGuard g;
        settingsToJson(app().settings, d);
      }
      String out;
      serializeJson(d, out);
      server.send(200, "application/json", out);
    });

    server.on("/api/settings", HTTP_POST, [this]() {
      JsonDocument d;
      if (deserializeJson(d, server.arg("plain"))) {
        server.send(400, "application/json", "{\"ok\":false}");
        return;
      }
      {
        LockGuard g;
        settingsFromJson(app().settings, d, false);
        storage.save(app().settings);
        app().settingsChanged = true;
      }
      server.send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/wifi/scan", HTTP_GET, [this]() {
      int n = WiFi.scanNetworks();
      JsonDocument d;
      JsonArray a = d.to<JsonArray>();
      for (int i = 0; i < n; i++)
        if (WiFi.SSID(i).length()) a.add(WiFi.SSID(i));
      String out;
      serializeJson(d, out);
      server.send(200, "application/json", out);
    });

    server.on("/api/wifi/save", HTTP_POST, [this]() {
      JsonDocument d;
      if (deserializeJson(d, server.arg("plain")) || !d["ssid"].is<const char*>()) {
        server.send(400, "application/json", "{\"ok\":false}");
        return;
      }
      storage.setWifi(d["ssid"].as<String>(), d["pass"] | "");
      server.send(200, "application/json", "{\"ok\":true}");
      delay(500);
      ESP.restart();
    });

    server.on("/api/remote/sync", HTTP_POST, [this]() {
      app().forceSync = true;
      server.send(200, "application/json", "{\"ok\":true}");
    });
    server.on("/api/ota/check", HTTP_POST, [this]() {
      app().forceOta = true;
      server.send(200, "application/json", "{\"ok\":true}");
    });

    server.onNotFound([this]() {
      if (apMode) {  // captive portal redirect
        server.sendHeader("Location", "http://192.168.4.1/");
        server.send(302, "text/plain", "");
      } else {
        server.send(404, "text/plain", "not found");
      }
    });
    server.begin();
  }

  void loop() {
    if (apMode) dns.processNextRequest();
    server.handleClient();
  }
};
