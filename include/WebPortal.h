#pragma once
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <algorithm>
#include <esp_task_wdt.h>
#include "CaptiveDns.h"
#include "FrameBuffer.h"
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
body{margin:0;background:#f2f3f0;color:#111418;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",system-ui,sans-serif;font-size:15px;line-height:1.45}
.wrap{max-width:460px;margin:0 auto;padding:20px 16px 40px}
.hdr{margin:0 0 14px}
.hdr h1{margin:0;font-size:1.3rem;letter-spacing:-0.02em}
.hdr p{margin:4px 0 0;font-size:0.875rem;color:#4f5864}
.card{background:#fff;border:1px solid #dcdde1;border-radius:12px;padding:18px;display:flex;flex-direction:column;gap:14px}
.field{display:flex;flex-direction:column;gap:6px}
label{font-weight:600;font-size:0.9rem}
.row{display:flex;gap:8px;align-items:center}
.row .grow{flex:1 1 0;min-width:0}
input,select{font-family:inherit;font-size:16px;color:#111418;background:#fff;border:1px solid #c2c6ce;border-radius:8px;padding:10px 12px;min-height:44px;width:100%}
input:focus,select:focus{outline:none;border-color:#c41e3a;box-shadow:0 0 0 3px rgba(196,30,58,0.14)}
.pw{position:relative;display:flex;align-items:center}
.pw input{padding-right:64px}
.pw button{position:absolute;right:6px;background:transparent;border:0;padding:8px;font-size:0.85rem;font-weight:600;color:#4f5864;cursor:pointer}
.btn{font-family:inherit;font-size:15px;font-weight:600;padding:10px 16px;min-height:44px;border-radius:8px;border:1px solid #c2c6ce;background:#fff;color:#111418;cursor:pointer;white-space:nowrap}
.btn-primary{background:#c41e3a;border-color:#c41e3a;color:#fff;width:100%}
.btn-primary:active{background:#a3162e}
.st{margin:0;font-size:0.875rem;color:#4f5864;min-height:1.25em}
.st.ok{color:#157347;font-weight:600}
.st.err{color:#b45309;font-weight:600}
.foot{margin-top:16px;text-align:center;font-size:0.85rem}
.foot a{color:#4f5864}
</style>
</head>
<body>
<main class="wrap">
  <div class="hdr">
    <h1>Sports Scoreboard WiFi</h1>
    <p>Choose your 2.4 GHz home WiFi network to connect the scoreboard.</p>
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
    <button id="go" type="button" class="btn btn-primary" onclick="saveWifi()">Connect &amp; Reboot</button>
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
        $('wf').textContent='Saved! Scoreboard is rebooting onto '+net+'. Reconnect your phone to '+net+', then open http://scoreboard.local';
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

static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Sports Scoreboard</title>
<style>
:root{
  --bg:#f2f3f0;
  --surface:#ffffff;
  --surface-alt:#f7f8f6;
  --border:#dcdde1;
  --border-strong:#c2c6ce;
  --ink:#111418;
  --muted:#4f5864;
  --accent:#c41e3a;
  --accent-hover:#a3162e;
  --accent-soft:#fdf1f3;
  --ok:#157347;
  --warn:#b45309;
  --bezel:#0c0e12;
  --bezel-edge:#232832;
  --bezel-ink:#e8ecf2;
  --bezel-muted:#94a0b2;
  --text-heading:1.125rem;
  --text-body:0.9375rem;
  --text-sm:0.8125rem;
  --radius:10px;
  --ease:cubic-bezier(0.22,1,0.36,1);
}
*{box-sizing:border-box}
html{scroll-behavior:smooth}
body{
  margin:0;
  background:var(--bg);
  color:var(--ink);
  font-family:"Segoe UI Variable","SF Pro Display",-apple-system,BlinkMacSystemFont,"Segoe UI",system-ui,sans-serif;
  font-size:var(--text-body);
  line-height:1.45;
  -webkit-font-smoothing:antialiased;
}
.num{font-variant-numeric:tabular-nums}
.topbar{
  position:sticky;
  top:0;
  z-index:30;
  background:rgba(242,243,240,0.92);
  backdrop-filter:blur(10px);
  -webkit-backdrop-filter:blur(10px);
  border-bottom:1px solid var(--border);
}
.topbar-inner{
  max-width:1080px;
  margin:0 auto;
  padding:12px 20px;
  display:flex;
  align-items:center;
  justify-content:space-between;
  gap:16px;
}
.brand{
  font-size:1.25rem;
  font-weight:700;
  letter-spacing:-0.03em;
  color:var(--ink);
  text-decoration:none;
  white-space:nowrap;
}
.nav{
  display:flex;
  align-items:center;
  gap:20px;
}
.nav a{
  color:var(--muted);
  text-decoration:none;
  font-size:var(--text-body);
  font-weight:500;
  white-space:nowrap;
  transition:color 160ms var(--ease);
}
.nav a:hover{color:var(--ink)}
.top-actions{
  display:flex;
  align-items:center;
  gap:12px;
}
.save-note{
  font-size:var(--text-sm);
  color:var(--muted);
  white-space:nowrap;
}
.save-note.ok{color:var(--ok);font-weight:500}
.save-note.dirty{color:var(--warn);font-weight:500}

.wrap{
  max-width:1080px;
  margin:0 auto;
  padding:20px 20px 56px;
  display:grid;
  gap:20px;
}

/* Top hardware workbench: live 64x32 bezel + active games queue */
.stage{
  display:grid;
  grid-template-columns:minmax(0,1.62fr) minmax(0,1fr);
  gap:20px;
  align-items:stretch;
}
.bezel{
  background:var(--bezel);
  border:1px solid var(--bezel-edge);
  border-radius:14px;
  padding:18px 18px 14px;
  display:flex;
  flex-direction:column;
  justify-content:space-between;
  gap:14px;
  box-shadow:0 14px 36px -18px rgba(10,14,22,0.45);
}
.bezel-top{
  display:flex;
  align-items:center;
  justify-content:space-between;
  gap:12px;
}
.bezel-title{
  margin:0;
  font-size:var(--text-heading);
  font-weight:600;
  letter-spacing:-0.02em;
  color:var(--bezel-ink);
}
.bezel-step{
  background:#191e27;
  color:var(--bezel-ink);
  border:1px solid #2e3645;
  border-radius:7px;
  padding:6px 12px;
  font-family:inherit;
  font-size:var(--text-sm);
  font-weight:500;
  cursor:pointer;
  transition:background-color 160ms var(--ease),border-color 160ms var(--ease);
}
.bezel-step:hover{background:#232a36;border-color:#444f63}
.bezel-step:active{transform:translateY(1px)}
.matrix-well{
  background:#040507;
  border:1px solid #1d222c;
  border-radius:8px;
  padding:10px;
  box-shadow:inset 0 2px 10px rgba(0,0,0,0.85);
}
canvas#cv{
  display:block;
  width:100%;
  height:auto;
  aspect-ratio:2 / 1;
  background:#040507;
  border-radius:4px;
}
.telemetry{
  display:flex;
  flex-wrap:wrap;
  align-items:center;
  justify-content:space-between;
  gap:6px 16px;
  padding-top:10px;
  border-top:1px solid #1d222c;
  font-size:var(--text-sm);
  color:var(--bezel-muted);
}
.telemetry strong{color:var(--bezel-ink);font-weight:600}

.panel{
  background:var(--surface);
  border:1px solid var(--border);
  border-radius:var(--radius);
  padding:20px;
  display:flex;
  flex-direction:column;
  gap:16px;
  min-width:0;
  scroll-margin-top:80px;
}
.bezel{min-width:0}
.col{display:flex;flex-direction:column;gap:20px;min-width:0}
.panel h2{
  margin:0;
  font-size:var(--text-heading);
  font-weight:650;
  letter-spacing:-0.02em;
  color:var(--ink);
}
.panel-head{
  display:flex;
  align-items:baseline;
  justify-content:space-between;
  gap:12px;
}
.panel-meta{
  font-size:var(--text-sm);
  color:var(--muted);
}

/* Active games queue */
.queue-panel{
  max-height:430px;
  min-height:0;
}
.games-list{
  overflow-y:auto;
  margin:0 -20px -20px;
  padding:0 20px 12px;
  border-top:1px solid var(--border);
}
.game-row{
  display:grid;
  grid-template-columns:1fr auto;
  gap:10px;
  align-items:center;
  padding:11px 0;
  border-bottom:1px solid var(--border);
  transition:background-color 160ms var(--ease);
}
.game-row:last-child{border-bottom:0}
.game-row.active{
  margin:0 -20px;
  padding:11px 20px;
  background:var(--accent-soft);
}
.matchup{display:flex;flex-direction:column;gap:4px;min-width:0}
.team-line{
  display:flex;
  align-items:center;
  justify-content:space-between;
  gap:8px;
  font-size:var(--text-body);
}
.team-id{
  display:flex;
  align-items:center;
  gap:8px;
  min-width:0;
}
.swatch{
  width:4px;
  height:14px;
  border-radius:2px;
  flex:none;
}
.rank{
  font-size:var(--text-sm);
  color:var(--muted);
  min-width:16px;
}
.abbr{font-weight:600;color:var(--ink)}
.score{font-weight:650;color:var(--ink)}
.game-meta{
  text-align:right;
  display:flex;
  flex-direction:column;
  align-items:flex-end;
  gap:2px;
  white-space:nowrap;
}
.game-status{font-size:var(--text-sm);font-weight:600;color:var(--ink)}
.game-sub{font-size:var(--text-sm);color:var(--muted)}
.empty-msg{
  padding:20px 0 8px;
  margin:0;
  font-size:var(--text-body);
  color:var(--muted);
}

/* Main two-column settings grid */
.grid{
  display:grid;
  grid-template-columns:repeat(2,minmax(0,1fr));
  gap:20px;
  align-items:start;
}
.field{
  display:flex;
  flex-direction:column;
  gap:6px;
}
.field-head{
  display:flex;
  align-items:baseline;
  justify-content:space-between;
  gap:10px;
}
.field label,.field-label{
  font-size:var(--text-body);
  font-weight:500;
  color:var(--ink);
}
.field-val{
  font-size:var(--text-body);
  font-weight:600;
  color:var(--ink);
}
.hint{
  margin:0;
  font-size:var(--text-sm);
  color:var(--muted);
  max-width:60ch;
}
.divider{
  height:1px;
  background:var(--border);
  margin:2px 0;
}

/* Precision range sliders */
input[type=range]{
  -webkit-appearance:none;
  appearance:none;
  width:100%;
  height:6px;
  border-radius:99px;
  background:var(--border);
  outline:none;
  margin:6px 0 2px;
}
input[type=range]::-webkit-slider-thumb{
  -webkit-appearance:none;
  appearance:none;
  width:20px;
  height:20px;
  border-radius:50%;
  background:var(--surface);
  border:2px solid var(--accent);
  cursor:pointer;
  box-shadow:0 1px 4px rgba(0,0,0,0.18);
  transition:transform 140ms var(--ease),background-color 140ms var(--ease);
}
input[type=range]::-webkit-slider-thumb:hover{transform:scale(1.08)}
input[type=range]::-moz-range-thumb{
  width:20px;
  height:20px;
  border-radius:50%;
  background:var(--surface);
  border:2px solid var(--accent);
  cursor:pointer;
  box-shadow:0 1px 4px rgba(0,0,0,0.18);
}

/* Segmented timezone selector (non-button radio control) */
.seg{
  display:grid;
  grid-template-columns:repeat(4,1fr);
  background:var(--surface-alt);
  border:1px solid var(--border);
  border-radius:8px;
  padding:3px;
  gap:3px;
}
.seg input{position:absolute;opacity:0;pointer-events:none}
.seg label{
  text-align:center;
  padding:8px 6px;
  border-radius:6px;
  font-size:var(--text-sm);
  font-weight:500;
  color:var(--muted);
  cursor:pointer;
  user-select:none;
  transition:background-color 160ms var(--ease),color 160ms var(--ease),box-shadow 160ms var(--ease);
}
.seg input:checked + label{
  background:var(--surface);
  color:var(--ink);
  font-weight:600;
  box-shadow:0 1px 2px rgba(17,20,24,0.10);
}
.seg input:focus-visible + label{
  outline:2px solid var(--accent);
  outline-offset:1px;
}

/* Tactile toggle switches */
.toggle-row{
  display:flex;
  align-items:center;
  justify-content:space-between;
  gap:14px;
  padding:6px 0;
  cursor:pointer;
}
.toggle-copy{display:flex;flex-direction:column;gap:2px}
.toggle-title{font-size:var(--text-body);font-weight:500;color:var(--ink)}
.toggle-desc{font-size:var(--text-sm);color:var(--muted)}
.switch{
  position:relative;
  width:44px;
  height:26px;
  flex:none;
}
.switch input{
  opacity:0;
  width:44px;
  height:26px;
  margin:0;
  position:absolute;
  inset:0;
  cursor:pointer;
  z-index:2;
}
.switch-track{
  position:absolute;
  inset:0;
  border-radius:99px;
  background:var(--border-strong);
  transition:background-color 180ms var(--ease);
}
.switch-track::after{
  content:"";
  position:absolute;
  top:3px;
  left:3px;
  width:20px;
  height:20px;
  border-radius:50%;
  background:#fff;
  box-shadow:0 1px 3px rgba(0,0,0,0.22);
  transition:transform 180ms var(--ease);
}
.switch input:checked + .switch-track{background:var(--accent)}
.switch input:checked + .switch-track::after{transform:translateX(18px)}
.switch input:focus-visible + .switch-track{outline:2px solid var(--accent);outline-offset:2px}

/* Time inputs for quiet hours */
.time-row{
  display:flex;
  align-items:center;
  gap:10px;
  padding-top:2px;
}
.time-row.disabled{opacity:0.48;pointer-events:none}
.time-row span{font-size:var(--text-sm);color:var(--muted);flex:none}
.time-row input[type=time]{flex:1 1 0;min-width:0}

/* Inputs & selects */
input[type=text],input[type=password],input[type=time],select{
  font-family:inherit;
  font-size:var(--text-body);
  color:var(--ink);
  background:var(--surface);
  border:1px solid var(--border-strong);
  border-radius:7px;
  padding:9px 11px;
  min-height:42px;
  min-width:0;
  width:100%;
  transition:border-color 160ms var(--ease),box-shadow 160ms var(--ease);
}
input[type=text]:focus,input[type=password]:focus,input[type=time]:focus,select:focus{
  outline:none;
  border-color:var(--accent);
  box-shadow:0 0 0 3px rgba(196,30,58,0.14);
}
.inline-row{
  display:flex;
  gap:8px;
  align-items:center;
  flex-wrap:nowrap;
}
.inline-row .grow{flex:1 1 0;min-width:0;width:auto}

/* Leagues 2-col switch grid */
.league-grid{
  display:grid;
  grid-template-columns:repeat(2,minmax(0,1fr));
  gap:2px 20px;
}
.league-grid .toggle-row{
  padding:9px 0;
  border-bottom:1px solid var(--border);
}
.league-list{display:flex;flex-direction:column;border-top:1px solid var(--border)}
.league-row{display:flex;align-items:center;gap:10px;padding:8px 0;border-bottom:1px solid var(--border)}
.league-rank{width:18px;font-size:var(--text-sm);color:var(--muted);text-align:right}
.league-row .toggle-title{flex:1 1 auto;min-width:0}
.league-ord{display:flex;gap:4px}
.ord-btn{width:32px;height:32px;border:1px solid var(--border-strong);background:var(--surface);color:var(--ink);border-radius:7px;font-size:1rem;line-height:1;cursor:pointer}
.ord-btn:hover:not(:disabled){border-color:var(--ink);background:var(--surface-alt)}
.ord-btn:disabled{opacity:0.35;cursor:default}

/* Favorite teams clean table rows */
.fav-list{
  border-top:1px solid var(--border);
}
.fav-row{
  display:flex;
  align-items:center;
  justify-content:space-between;
  gap:12px;
  padding:9px 0;
  border-bottom:1px solid var(--border);
}
.fav-info{
  display:flex;
  align-items:baseline;
  gap:10px;
  min-width:0;
  flex-wrap:wrap;
}
.fav-abbr{font-weight:650;color:var(--ink)}
.fav-meta{font-size:var(--text-sm);color:var(--muted)}
.fav-add{
  display:grid;
  grid-template-columns:minmax(0,1.35fr) minmax(0,0.95fr) minmax(0,0.7fr) auto;
  gap:8px;
  align-items:center;
}
.fav-search{
  display:grid;
  grid-template-columns:minmax(0,0.95fr) minmax(0,1.45fr);
  gap:8px;
  align-items:center;
}
.team-results{
  max-height:210px;
  overflow-y:auto;
  border:1px solid var(--border);
  border-radius:8px;
  background:var(--surface-alt);
}
.team-results:empty{display:none}
.team-hit{
  display:flex;
  align-items:center;
  justify-content:space-between;
  gap:10px;
  padding:8px 11px;
  border-bottom:1px solid var(--border);
  font-size:var(--text-sm);
}
.team-hit:last-child{border-bottom:0}
.team-hit strong{font-size:var(--text-body);color:var(--ink)}
.team-hit .hit-sub{color:var(--muted)}
.manual-fav summary{
  font-size:var(--text-sm);
  color:var(--muted);
  cursor:pointer;
  user-select:none;
}
.manual-fav[open] summary{margin-bottom:10px}
.dim-block.disabled{opacity:0.48;pointer-events:none}
.conf-pills{display:flex;flex-wrap:wrap;gap:6px}
.conf-pill{display:inline-flex;align-items:center;gap:5px;padding:6px 10px;border:1px solid var(--border-strong);border-radius:99px;font-size:var(--text-sm);cursor:pointer;user-select:none;background:var(--surface-alt)}
.conf-pill input{margin:0;accent-color:var(--accent)}
.pin-btn{border:1px solid var(--border-strong);background:var(--surface);color:var(--muted);border-radius:6px;padding:2px 7px;font-size:0.75rem;font-weight:600;cursor:pointer;margin-top:3px}
.pin-btn:hover{border-color:var(--ink);color:var(--ink)}
.pin-btn.pinned{background:var(--accent);border-color:var(--accent);color:#fff}
.badge{display:inline-block;padding:1px 5px;border-radius:4px;font-size:0.7rem;font-weight:700;margin-left:4px;background:#fef3c7;color:#92400e}

/* Buttons: 1 primary crimson CTA per section, restrained neutral outline for secondary tools */
.btn{
  font-family:inherit;
  font-size:var(--text-body);
  font-weight:600;
  padding:9px 16px;
  min-height:42px;
  border-radius:8px;
  border:1px solid var(--border-strong);
  background:var(--surface);
  color:var(--ink);
  cursor:pointer;
  white-space:nowrap;
  transition:background-color 160ms var(--ease),border-color 160ms var(--ease),color 160ms var(--ease),transform 120ms var(--ease);
}
.btn:hover{background:var(--surface-alt);border-color:var(--ink)}
.btn:active{transform:translateY(1px)}
.btn:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
.btn-primary{
  background:var(--accent);
  border-color:var(--accent);
  color:#ffffff;
}
.btn-primary:hover{background:var(--accent-hover);border-color:var(--accent-hover);color:#ffffff}
.btn-link{
  background:transparent;
  border:0;
  padding:6px 8px;
  min-height:34px;
  font-size:var(--text-sm);
  font-weight:500;
  color:var(--muted);
}
.btn-link:hover{background:var(--surface-alt);color:var(--accent);border:0}
.action-row{
  display:flex;
  align-items:center;
  gap:12px;
  flex-wrap:wrap;
}
.status-line{
  font-size:var(--text-sm);
  color:var(--muted);
  margin:0;
}

/* Password reveal wrapper */
.pass-wrap{
  position:relative;
  display:flex;
  align-items:center;
}
.pass-wrap input{width:100%;padding-right:64px}
.pass-toggle{
  position:absolute;
  right:6px;
  background:transparent;
  border:0;
  padding:6px 8px;
  font-family:inherit;
  font-size:var(--text-sm);
  font-weight:500;
  color:var(--muted);
  cursor:pointer;
}
.pass-toggle:hover{color:var(--ink)}

@media(max-width:860px){
  .stage{grid-template-columns:1fr}
  .queue-panel{max-height:320px}
  .grid{grid-template-columns:1fr}
  .nav{display:none}
}
@media(max-width:520px){
  .topbar-inner{padding:10px 14px}
  .brand{font-size:1.125rem}
  .wrap{padding:14px 14px 44px;gap:14px}
  .col{gap:14px}
  .panel{padding:16px}
  .bezel{padding:14px 14px 12px}
  .league-grid{grid-template-columns:1fr}
  .fav-add{grid-template-columns:repeat(2,minmax(0,1fr))}
  .fav-add select{grid-column:1 / -1}
  .fav-add button{grid-column:1 / -1}
  .fav-search{grid-template-columns:1fr}
  .save-note{display:none}
  .seg label{padding:8px 2px}
}
@media(prefers-reduced-motion:reduce){
  *{transition:none!important;scroll-behavior:auto!important}
}
</style>
</head>
<body>
<header class="topbar">
  <div class="topbar-inner">
    <a class="brand" href="#top">Sports Scoreboard</a>
    <nav class="nav" aria-label="Settings sections">
      <a href="#display">Display</a>
      <a href="#leagues-sec">Leagues</a>
      <a href="#favorites">Favorites</a>
      <a href="#wifi">WiFi</a>
      <a href="#updates">Updates</a>
    </nav>
    <div class="top-actions">
      <span id="sv" class="save-note" aria-live="polite"></span>
      <button id="saveBtn" type="button" class="btn btn-primary" onclick="save()" disabled>Save settings</button>
    </div>
  </div>
</header>

<main id="top" class="wrap">
  <section class="stage" aria-label="Live scoreboard monitor">
    <div class="bezel">
      <div class="bezel-top">
        <h1 class="bezel-title">Live matrix preview</h1>
        <button type="button" class="bezel-step" onclick="nextGame()">Next game</button>
      </div>
      <div class="matrix-well">
        <canvas id="cv" width="768" height="384" aria-label="Live 64 by 32 LED scoreboard mirror"></canvas>
      </div>
      <div id="st" class="telemetry num">Connecting to scoreboard...</div>
      <div id="age" class="telemetry num">Waiting for preview and queue</div>
      <p id="auth" class="status-line" aria-live="polite">Changes require a code from the display.</p>
    </div>

    <div class="panel queue-panel">
      <div class="panel-head">
        <h2>On the board</h2>
        <span id="gc" class="panel-meta num"></span>
      </div>
      <div id="games" class="games-list">
        <p class="empty-msg">Loading games...</p>
      </div>
    </div>
  </section>

  <section class="grid">
    <div class="col">
      <div id="display" class="panel">
        <h2>Display and schedule</h2>

        <div class="field">
          <div class="field-head">
            <label for="brightness">LED brightness</label>
            <span id="bv" class="field-val num">63%</span>
          </div>
          <input type="range" id="brightness" min="10" max="220">
        </div>

        <div class="field">
          <div class="field-head">
            <label for="rotationSec">Time per game</label>
            <span id="rv" class="field-val num">7 sec</span>
          </div>
          <input type="range" id="rotationSec" min="3" max="30">
        </div>

        <div class="field">
          <div class="field-head">
            <label for="maxGames">Other games in rotation</label>
            <span id="mv" class="field-val num">32 max</span>
          </div>
          <input type="range" id="maxGames" min="10" max="40">
          <p class="hint">Capped at 40 other games (+ up to 12 favorites) so ESP32 memory stays rock-solid 24/7.</p>
        </div>

        <div class="divider"></div>

        <div class="field">
          <label for="tz">Time zone</label>
          <select id="tz" aria-label="Time zone">
            <option value="EST5EDT,M3.2.0,M11.1.0">Eastern (ET)</option>
            <option value="CST6CDT,M3.2.0,M11.1.0">Central (CT)</option>
            <option value="MST7MDT,M3.2.0,M11.1.0">Mountain (MT)</option>
            <option value="MST7">Arizona (MST, no DST)</option>
            <option value="PST8PDT,M3.2.0,M11.1.0">Pacific (PT)</option>
            <option value="AKST9AKDT,M3.2.0,M11.1.0">Alaska (AKT)</option>
            <option value="HST10">Hawaii (HST, no DST)</option>
          </select>
        </div>

        <div class="divider"></div>

        <label class="toggle-row" for="dimModeEnabled">
          <span class="toggle-copy">
            <span class="toggle-title">Dim mode</span>
            <span class="toggle-desc">Lower LED brightness during scheduled hours</span>
          </span>
          <span class="switch"><input type="checkbox" id="dimModeEnabled"><span class="switch-track"></span></span>
        </label>

        <div id="dimBlock" class="dim-block">
          <div class="time-row">
            <input type="time" id="dimStart" aria-label="Dim mode start">
            <span>to</span>
            <input type="time" id="dimEnd" aria-label="Dim mode end">
          </div>
          <div class="field" style="margin-top:8px">
            <div class="field-head">
              <label for="dimBrightness">Dim brightness</label>
              <span id="dbv" class="field-val num">16%</span>
            </div>
            <input type="range" id="dimBrightness" min="10" max="150">
          </div>
        </div>

        <div class="divider"></div>

        <label class="toggle-row" for="quietHoursEnabled">
          <span class="toggle-copy">
            <span class="toggle-title">Quiet hours</span>
            <span class="toggle-desc">Blank display overnight unless a favorite team is live</span>
          </span>
          <span class="switch"><input type="checkbox" id="quietHoursEnabled"><span class="switch-track"></span></span>
        </label>

        <div id="quietRow" class="time-row">
          <input type="time" id="quietStart" aria-label="Quiet hours start">
          <span>to</span>
          <input type="time" id="quietEnd" aria-label="Quiet hours end">
        </div>

        <div class="divider"></div>

        <div class="field">
          <label for="hostname">Board hostname</label>
          <input type="text" id="hostname" maxlength="24" placeholder="scoreboard" aria-label="Board hostname">
          <p class="hint">Web address on your WiFi: <strong id="hostPreview">http://scoreboard.local</strong></p>
        </div>
      </div>

      <div id="wifi" class="panel">
        <h2>WiFi network</h2>
        <p class="hint">To change WiFi, restart in setup mode. Join Scoreboard-Setup with the password on the display, then open 192.168.4.1. Your current network stays saved until you save a replacement.</p>
        <button type="button" class="btn" onclick="wifi()">Restart in setup mode</button>
        <p id="wf" class="status-line" aria-live="polite"></p>
      </div>
    </div>

    <div class="col">
      <div id="leagues-sec" class="panel">
        <h2>Leagues</h2>
        <p class="hint">Toggle leagues on or off, and use the arrows to set the order for final and upcoming games (after favorite teams). Live games always use live priority.</p>
        <div id="leagues" class="league-list"></div>
        <div class="divider"></div>
        <div class="field">
          <label for="collegeScope">College game coverage (CFB, MBB, WBB)</label>
          <select id="collegeScope" aria-label="College game coverage">
            <option value="1">Power 4 / Power 5 + Top 25 (Recommended)</option>
            <option value="0">Top 25 + Favorites only</option>
          </select>
        </div>
        <div class="field">
          <span class="field-label">Preferred conference boost (optional)</span>
          <div class="conf-pills">
            <label class="conf-pill"><input type="checkbox" id="pc_1" value="1">Big 12</label>
            <label class="conf-pill"><input type="checkbox" id="pc_2" value="2">Big Ten</label>
            <label class="conf-pill"><input type="checkbox" id="pc_4" value="4">SEC</label>
            <label class="conf-pill"><input type="checkbox" id="pc_8" value="8">ACC</label>
            <label class="conf-pill"><input type="checkbox" id="pc_16" value="16">Big East</label>
          </div>
          <p class="hint">Selected conferences sort to the front of college slates without hiding other Power 4/5 games.</p>
        </div>
      </div>

      <div id="favorites" class="panel">
        <div class="panel-head">
          <h2>Favorite teams</h2>
          <span id="fc" class="panel-meta num"></span>
        </div>
        <p class="hint">Live favorite and marquee games take priority automatically. Pick a league and search by team name or abbreviation.</p>
        <div id="favs" class="fav-list"></div>
        <div class="fav-search">
          <select id="fl" aria-label="Favorite team league"></select>
          <input type="text" id="fq" placeholder="Search teams (e.g. Iowa State, Chiefs, Fever)..." autocomplete="off" aria-label="Search teams">
        </div>
        <div id="teamResults" class="team-results"></div>
        <details class="manual-fav">
          <summary>Or add by ESPN ID manually</summary>
          <div class="fav-add" style="grid-template-columns:minmax(0,1fr) minmax(0,0.8fr) auto">
            <input type="text" id="fid" placeholder="ESPN ID" inputmode="numeric" aria-label="ESPN team ID">
            <input type="text" id="fab" placeholder="Abbr" maxlength="6" aria-label="Team abbreviation">
            <button type="button" class="btn" onclick="addFav()">Add</button>
          </div>
        </details>
      </div>

      <div id="updates" class="panel">
        <h2>Firmware updates</h2>
        <label class="toggle-row" for="autoRemoteSync">
          <span class="toggle-copy">
            <span class="toggle-title">Automatic firmware updates</span>
            <span class="toggle-desc">Check GitHub for firmware updates on boot and every 6 hours</span>
          </span>
          <span class="switch"><input type="checkbox" id="autoRemoteSync"><span class="switch-track"></span></span>
        </label>
        <div class="action-row">
          <button type="button" class="btn" onclick="otaNow()">Check firmware</button>
        </div>
        <p id="rs" class="status-line">Checking status...</p>
      </div>
    </div>
  </section>
</main>

<script>
const LG=['nfl','cfb','cbb','wcbb','wnba','mlb','nba','nhl'];
const LN={nfl:'NFL',cfb:'College Football',cbb:"Men's College BB",wcbb:"Women's College BB",wnba:'WNBA',mlb:'MLB',nba:'NBA',nhl:'NHL'};
const PC_BITS=[1,2,4,8,16];
let S={leagues:{},favorites:[]},activeKey='',pinnedKey='',httpBusy=false,saving=false,quietUntil=0;
const $=id=>document.getElementById(id);
function esc(t){return String(t||'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}
let session='', sessionEnd=0, pendingPair=null;
async function pair(){
  const start=await send('/api/pair',{});
  if(!start.ok){$('auth').textContent=start.err||'Cannot request a code.';return false}
  const code=prompt('Enter the six-digit code on the physical scoreboard or USB simulator. It expires in 60 seconds.');
  if(!code)return false;
  const r=await send('/api/pair',{code:code.trim()});
  if(!r.token){$('auth').textContent=r.err||'Pairing failed. Try again.';return false}
  session=r.token;sessionEnd=Date.now()+895000;
  $('auth').textContent='Paired for 15 minutes. Close this page to discard access.';
  return true;
}
async function post(u,b,timeoutMs=8000){
  if(!session||Date.now()>=sessionEnd){
    if(!pendingPair)pendingPair=pair().finally(()=>{pendingPair=null});
    if(!await pendingPair)return {ok:false,err:'Pairing required'};
  }
  const r=await send(u,b,timeoutMs);
  if(r.unauthorized){session='';$('auth').textContent='Session ended. Try again to pair.'}
  return r;
}
function send(u,b,timeoutMs=8000){
  const ctrl=typeof AbortController!=='undefined'?new AbortController():null;
  const tid=ctrl?setTimeout(()=>ctrl.abort(),timeoutMs):null;
  return fetch(u,{method:'POST',headers:{'Content-Type':'application/json','X-Board-Session':session},body:b?JSON.stringify(b):'',signal:ctrl?ctrl.signal:undefined})
    .then(r=>r.status===401?{ok:false,err:'Pair again',unauthorized:true}:r.json().catch(()=>({ok:false,err:'Invalid response'})))
    .catch(()=>({ok:false,err:'timeout'}))
    .finally(()=>{if(tid)clearTimeout(tid)});
}
function markDirty(){const n=$('sv');n.textContent='Unsaved changes';n.className='save-note dirty'}

LG.forEach(k=>{
  $('fl').insertAdjacentHTML('beforeend',`<option value="${k}">${LN[k]}</option>`);
});
function normOrder(o){const seen={},r=[];(o||[]).forEach(k=>{if(LG.includes(k)&&!seen[k]){seen[k]=1;r.push(k)}});LG.forEach(k=>{if(!seen[k])r.push(k)});return r}
function renderLeagues(){
  S.leagueOrder=normOrder(S.leagueOrder);S.leagues=S.leagues||{};
  $('leagues').innerHTML=S.leagueOrder.map((k,i)=>`<div class="league-row"><span class="league-rank num">${i+1}</span><span class="toggle-title">${LN[k]}</span><span class="league-ord"><button type="button" class="ord-btn" aria-label="Move ${LN[k]} up" ${i===0?'disabled':''} onclick="moveLeague(${i},-1)">&uarr;</button><button type="button" class="ord-btn" aria-label="Move ${LN[k]} down" ${i===LG.length-1?'disabled':''} onclick="moveLeague(${i},1)">&darr;</button></span><label class="switch"><input type="checkbox" id="lg_${k}" ${S.leagues[k]?'checked':''} onchange="S.leagues['${k}']=this.checked;markDirty()"><span class="switch-track"></span></label></div>`).join('');
}
function moveLeague(i,d){const o=S.leagueOrder,j=i+d;if(j<0||j>=o.length)return;const t=o[i];o[i]=o[j];o[j]=t;renderLeagues();markDirty()}

function renderFavs(){
  const list=S.favorites||[];
  $('fc').textContent=list.length+(list.length===1?' team':' teams');
  if(!list.length){$('favs').innerHTML='<p class="empty-msg">No favorite teams added yet.</p>';return}
  $('favs').innerHTML=list.map((f,i)=>
    `<div class="fav-row"><div class="fav-info"><span class="fav-abbr">${esc(f.abbr||f.id)}</span><span class="fav-meta">${esc(LN[f.l]||f.l)} &middot; ID <span class="num">${esc(f.id)}</span></span></div><button type="button" class="btn btn-link" onclick="rmFav(${i})">Remove</button></div>`).join('');
}
const TEAMS_URL='https://raw.githubusercontent.com/bnels23/SportsScoreboard/main/remote/teams.json';
let TEAM_DB=null,teamDbLoading=false;
function loadTeamDb(){
  if(TEAM_DB||teamDbLoading)return;
  teamDbLoading=true;
  fetch(TEAMS_URL).then(r=>r.ok?r.json():null).then(d=>{if(d){TEAM_DB=d;renderTeamHits()}}).catch(()=>{}).finally(()=>{teamDbLoading=false});
}
function addFavEntry(l,id,abbr){
  S.favorites=S.favorites||[];
  if(S.favorites.some(f=>f.l===l&&String(f.id)===String(id))){
    const n=$('sv');n.textContent='Already in favorites';n.className='save-note';
    return;
  }
  if(S.favorites.length>=40){$('sv').textContent='Remove a favorite before adding another. Limit 40.';return}
  S.favorites.push({l,id:String(id),abbr:String(abbr||'').toUpperCase().slice(0,6)});
  renderFavs();markDirty();
}
function renderTeamHits(){
  const box=$('teamResults');
  const q=$('fq').value.trim().toLowerCase();
  if(!q){box.innerHTML='';return}
  if(!TEAM_DB){
    loadTeamDb();
    box.innerHTML='<div class="team-hit"><span class="hit-sub">Loading team list...</span></div>';
    return;
  }
  const lg=$('fl').value;
  const list=TEAM_DB[lg]||[];
  const hits=list.filter(t=>t[2].toLowerCase().includes(q)||t[1].toLowerCase().includes(q)||t[0]===q).slice(0,8);
  if(!hits.length){box.innerHTML='<div class="team-hit"><span class="hit-sub">No matching teams in '+esc(LN[lg]||lg)+'</span></div>';return}
  box.innerHTML=hits.map(t=>
    `<div class="team-hit"><div><strong>${esc(t[2])}</strong> <span class="hit-sub">${esc(t[1])}</span></div><button type="button" class="btn btn-link" onclick="pickTeam('${esc(lg)}','${esc(t[0])}','${esc(t[1])}')">Add</button></div>`).join('');
}
function pickTeam(l,id,abbr){addFavEntry(l,id,abbr);$('fq').value='';$('teamResults').innerHTML=''}
function rmFav(i){S.favorites.splice(i,1);renderFavs();markDirty()}
function addFav(){
  const id=$('fid').value.trim();
  if(!/^\d{1,12}$/.test(id)){
    const n=$('sv');n.textContent='ESPN ID must be digits only';n.className='save-note dirty';
    return;
  }
  addFavEntry($('fl').value,id,$('fab').value.trim());
  $('fid').value='';$('fab').value='';
}

function paintRange(el){
  const pct=((+el.value-+el.min)/(+el.max-+el.min))*100;
  el.style.background=`linear-gradient(to right,var(--accent) ${pct}%,var(--border) ${pct}%)`;
}
function cleanHost(v){return String(v||'').toLowerCase().replace(/[^a-z0-9-]/g,'').replace(/^-+|-+$/g,'').slice(0,24)||'scoreboard'}
function syncHostPreview(){$('hostPreview').textContent='http://'+cleanHost($('hostname').value)+'.local'}
function syncQuietUi(){$('quietRow').classList.toggle('disabled',!$('quietHoursEnabled').checked)}
function syncDimUi(){$('dimBlock').classList.toggle('disabled',!$('dimModeEnabled').checked)}
function updateSliderLabels(){
  $('bv').textContent=Math.round((+$('brightness').value/220)*100)+'%';
  $('dbv').textContent=Math.round((+$('dimBrightness').value/220)*100)+'%';
  $('rv').textContent=$('rotationSec').value+' sec';
  $('mv').textContent=$('maxGames').value+' max';
  ['brightness','dimBrightness','rotationSec','maxGames'].forEach(k=>paintRange($(k)));
}

function fill(){
  $('brightness').value=S.brightness;
  $('dimBrightness').value=S.dimBrightness||35;
  $('rotationSec').value=S.rotationSec;
  $('maxGames').value=S.maxGames;
  $('dimStart').value=S.dimStart||'21:00';
  $('dimEnd').value=S.dimEnd||'07:00';
  $('quietStart').value=S.quietStart;
  $('quietEnd').value=S.quietEnd;
  $('hostname').value=S.hostname||'scoreboard';
  ['quietHoursEnabled','dimModeEnabled','autoRemoteSync'].forEach(k=>$(k).checked=!!S[k]);
  if(S.tz)$('tz').value=S.tz;
  $('collegeScope').value=String(S.collegeScope===0?0:1);
  const pm=S.prefConfMask||0;
  PC_BITS.forEach(b=>$('pc_'+b).checked=!!(pm&b));
  renderLeagues();
  updateSliderLabels();
  syncDimUi();
  syncQuietUi();
  syncHostPreview();
  renderFavs();
}

async function save(){
  if(saving)return;
  saving=true;
  const prevHost=S.hostname||'scoreboard';
  S.brightness=+$('brightness').value;
  S.dimBrightness=+$('dimBrightness').value;
  S.rotationSec=+$('rotationSec').value;
  S.maxGames=+$('maxGames').value;
  S.dimStart=$('dimStart').value;
  S.dimEnd=$('dimEnd').value;
  S.quietStart=$('quietStart').value;
  S.quietEnd=$('quietEnd').value;
  S.hostname=cleanHost($('hostname').value);
  $('hostname').value=S.hostname;
  syncHostPreview();
  S.tz=$('tz').value;
  S.collegeScope=+$('collegeScope').value;
  S.prefConfMask=PC_BITS.reduce((acc,b)=>acc+($('pc_'+b).checked?b:0),0);
  ['quietHoursEnabled','dimModeEnabled','autoRemoteSync'].forEach(k=>S[k]=$(k).checked);
  S.leagues=S.leagues||{};
  S.leagueOrder=normOrder(S.leagueOrder);
  const n=$('sv'),btn=$('saveBtn');
  btn.disabled=true;
  n.textContent='Saving...';n.className='save-note';
  btn.textContent='Saving...';
  let r=await post('/api/settings',S,8000);
  if(r&&r.err==='timeout'){
    // Retry once in case a background poll or WiFi hiccup dropped the first socket.
    await new Promise(res=>setTimeout(res,350));
    r=await post('/api/settings',S,8000);
  }
  saving=false;
  btn.disabled=false;
  if(r&&r.ok&&(r.favs===undefined||r.favs===(S.favorites||[]).length)){
    quietUntil=Date.now()+1500;
    const hostMsg=(S.hostname!==prevHost)?(' · http://'+S.hostname+'.local'):'';
    const favMsg=(r.favs!==undefined)?(' ('+r.favs+(r.favs===1?' team':' teams')+')'):'';
    n.textContent='Saved'+favMsg+' '+new Date().toLocaleTimeString([],{hour:'numeric',minute:'2-digit'})+hostMsg;
    n.className='save-note ok';
    btn.textContent='Saved';
    setTimeout(()=>{btn.textContent='Save settings'},2200);
    setTimeout(loadGames,10000);
  }else{
    n.textContent=(r&&r.err)?('Save failed ('+r.err+')'):'Save failed — try again';
    n.className='save-note dirty';
    btn.textContent='Save settings';
  }
}

$('brightness').oninput=()=>{updateSliderLabels();markDirty()};
$('dimBrightness').oninput=()=>{updateSliderLabels();markDirty()};
$('rotationSec').oninput=()=>{updateSliderLabels();markDirty()};
$('maxGames').oninput=()=>{updateSliderLabels();markDirty()};
$('dimModeEnabled').onchange=()=>{syncDimUi();markDirty()};
$('quietHoursEnabled').onchange=()=>{syncQuietUi();markDirty()};
$('hostname').oninput=()=>{syncHostPreview();markDirty()};
$('fq').onfocus=loadTeamDb;
$('fq').oninput=renderTeamHits;
$('fl').onchange=renderTeamHits;
['tz','collegeScope','dimStart','dimEnd','quietStart','quietEnd','autoRemoteSync'].forEach(k=>$(k).onchange=markDirty);
PC_BITS.forEach(b=>$('pc_'+b).onchange=markDirty);

async function nextGame(){
  const r=await post('/api/rotation/next');
  if(r.ok){setTimeout(frame,80);setTimeout(info,150)}else $('auth').textContent=r.err||'Could not advance.';
}
async function togglePin(k){
  const next=pinnedKey===k?'':k,r=await post('/api/pin',{key:next});
  if(!r.ok){$('auth').textContent=r.err||'Could not pin.';return}
  pinnedKey=next;renderGames(lastGames);setTimeout(frame,80);setTimeout(info,150);
}
async function otaNow(){
  const r=await post('/api/ota/check');
  $('rs').textContent=r.ok?'Firmware check queued':r.err||'Check failed.';
  setTimeout(info,1500);
}
async function wifi(){
  if(!confirm('Restart the board and open its password-protected setup network?'))return;
  const r=await post('/api/wifi/setup');
  $('wf').textContent=r.ok?'Join Scoreboard-Setup with the password on the display.':r.err||'Restart failed.';
}

function renderGames(list){
  $('gc').textContent=list.length+(list.length===1?' game':' games');
  if(!list.length){
    $('games').innerHTML='<p class="empty-msg">No active games loaded yet. Enable leagues below or wait for the next ESPN refresh.</p>';
    return;
  }
  $('games').innerHTML=list.map(g=>{
    const isAct=activeKey&&g.key===activeKey;
    const isPin=pinnedKey&&g.key===pinnedKey;
    const pre=g.state==='pre';
    const sub=[g.league,g.broadcast].filter(Boolean).join(' · ');
    const tag=(g.upset?'<span class="badge">UPSET</span>':'')+(g.crunch?'<span class="badge">CRUNCH</span>':'');
    return `<div class="game-row${isAct?' active':''}">
      <div class="matchup">
        <div class="team-line"><span class="team-id"><span class="swatch" style="background:${esc(g.awayColor)}"></span>${g.awayRank?`<span class="rank num">${g.awayRank}</span>`:''}<span class="abbr">${esc(g.away)}</span></span><span class="score num">${pre?'':g.awayScore}</span></div>
        <div class="team-line"><span class="team-id"><span class="swatch" style="background:${esc(g.homeColor)}"></span>${g.homeRank?`<span class="rank num">${g.homeRank}</span>`:''}<span class="abbr">${esc(g.home)}</span></span><span class="score num">${pre?'':g.homeScore}</span></div>
      </div>
      <div class="game-meta"><span class="game-status num">${esc(g.status)}${tag}</span><span class="game-sub">${esc(sub)}</span><button type="button" class="pin-btn${isPin?' pinned':''}" onclick="togglePin('${esc(g.key)}')">${isPin?'Pinned':'Pin'}</button></div>
    </div>`;
  }).join('');
}

let lastGames=[],frameAt=0,gamesAt=0,infoAt=0;
function readBoard(path){
  const c=new AbortController(), timer=setTimeout(()=>c.abort(),4500);
  return fetch(path,{signal:c.signal,cache:'no-store'}).then(r=>{
    if(r.status!==200)return null;
    return path==='/api/frame'?r.arrayBuffer():r.json();
  }).finally(()=>clearTimeout(timer));
}
function age(t){return t?Math.floor((Date.now()-t)/1000)+'s ago':'waiting'}
setInterval(()=>{
  $('age').textContent='Preview '+age(frameAt)+' · Queue '+age(gamesAt)+' · Status '+age(infoAt);
  if(session&&Date.now()>=sessionEnd){session='';$('auth').textContent='Session expired. Pair again to make changes.'}
},1000);
function loadGames(retry=0){
  if(saving||httpBusy||document.hidden)return;
  httpBusy=true;
  readBoard('/api/games').then(l=>{if(!l){if(retry<3)setTimeout(()=>loadGames(retry+1),300);return}gamesAt=Date.now();lastGames=l;renderGames(lastGames)}).catch(()=>{}).finally(()=>{httpBusy=false});
}
function info(){
  if(saving||httpBusy||document.hidden)return;
  httpBusy=true;
  readBoard('/api/state').then(s=>{
    if(!s)return;infoAt=Date.now();
    const prevKey=activeKey,prevPin=pinnedKey;
    activeKey=s.activeKey||'';
    pinnedKey=s.pinnedKey||'';
    $('st').innerHTML=`<span><strong>${esc((s.hostname||'scoreboard')+'.local')}</strong> &middot; ${esc(s.ip)} &middot; ${s.rssi} dBm</span><span>v${esc(s.fw)} &middot; ${s.games} games &middot; ${esc(s.fetch)}</span>`;
    $('rs').textContent=s.remote||'Ready';
    const freshness=s.fetchAgeSec>=0?' · Data '+s.fetchAgeSec+'s ago':'';
    $('st').append(document.createTextNode(' · '+s.mode+freshness));
    if((prevKey!==activeKey||prevPin!==pinnedKey)&&lastGames.length)renderGames(lastGames);
  }).catch(()=>{}).finally(()=>{httpBusy=false});
}

const cv=$('cv'),cx=cv.getContext('2d');
function frame(){
  if(saving||httpBusy||document.hidden||Date.now()<quietUntil)return;
  httpBusy=true;
  readBoard('/api/frame').then(b=>{
    if(!b)return;
    const d=new Uint8Array(b);
    if(d.length!==4096)return;
    frameAt=Date.now();
    cx.fillStyle='#040507';
    cx.fillRect(0,0,768,384);
    for(let y=0;y<32;y++){
      for(let x=0;x<64;x++){
        const i=(y*64+x)*2,v=(d[i]<<8)|d[i+1];
        const r=(v>>11)<<3,g=((v>>5)&63)<<2,bl=(v&31)<<3;
        const px=x*12+6,py=y*12+6;
        if(r|g|bl){
          cx.fillStyle=`rgba(${r},${g},${bl},0.22)`;
          cx.beginPath();cx.arc(px,py,5.6,0,6.283);cx.fill();
          cx.fillStyle=`rgb(${r},${g},${bl})`;
          cx.beginPath();cx.arc(px,py,4.2,0,6.283);cx.fill();
        }else{
          cx.fillStyle='#14171d';
          cx.beginPath();cx.arc(px,py,3.8,0,6.283);cx.fill();
        }
      }
    }
  }).catch(()=>{}).finally(()=>{httpBusy=false});
}

readBoard('/api/settings').then(s=>{
  if(!s)throw new Error('Missing settings');
  S=s;fill();$('saveBtn').disabled=false;
  setTimeout(info,300);
  setTimeout(loadGames,1200);
  setTimeout(frame,2000);
}).catch(()=>{
  const n=$('sv');n.textContent='Failed to load settings — reload page';n.className='save-note dirty';
  setTimeout(info,300);
});
setInterval(frame,1500);
setInterval(info,4000);
setInterval(()=>{if(Date.now()-gamesAt>=10000)loadGames()},2300);
</script>
</body>
</html>)rawliteral";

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
  bool apMode = false, apReady = false;
  String pairCode, session;
  uint32_t pairStarted = 0, sessionStarted = 0;
  unsigned attempts = 0;

  bool pairingActive() {
    if (pairCode.length() && millis() - pairStarted >= 60000UL) endPairing();
    return pairCode.length() > 0;
  }

  void endPairing() {
    pairCode = "";
    fb.clear();  // Never serve the last frame of a code through the WiFi mirror.
  }

  bool authorized() {
    if (millis() - sessionStarted >= 15UL * 60000) session = "";
    return session.length() == 32 && session == server.header("X-Board-Session");
  }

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
  bool requireValidPost(size_t maxBody = 4096, bool requireSession = true) {
    if (requireSession && (apMode || !authorized())) {
      server.send(401, "application/json", R"({"ok":false,"err":"Pair with the board first"})");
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
      server.send_P(200, "text/html", INDEX_HTML);
    }
  }

  void begin() {
    const char* hdrKeys[] = {"Origin", "Host", "X-Board-Session", "Accept-Encoding"};
    server.collectHeaders(hdrKeys, 4);
    server.on("/api/pair", HTTP_POST, [this]() {
      if (!requireValidPost(128, false)) return;
      if (apMode) { server.send(403); return; }
      JsonDocument d;
      if (deserializeJson(d, server.arg("plain"))) { server.send(400); return; }
      const char* value = d["code"] | "";
      server.sendHeader("Cache-Control", "no-store");
      if (!*value) {
        if (!pairingActive()) {
          if (pairStarted && millis() - pairStarted < 90000UL) {
            server.send(429, "application/json", R"({"err":"Wait 90 seconds between code requests"})");
            return;
          }
          char code[7];
          snprintf(code, sizeof(code), "%06u", (unsigned)(esp_random() % 1000000));
          pairCode = code;
          pairStarted = millis();
          attempts = 0;
        }
        server.send(200, "application/json", R"({"ok":true})");
        return;
      }
      if (!pairingActive() || pairCode != value) {
        if (pairCode.length() && ++attempts >= 5) endPairing();
        server.send(403, "application/json", R"({"err":"Code invalid or expired"})");
        return;
      }
      endPairing();
      char token[33];
      for (int i = 0; i < 4; ++i) snprintf(token + i * 8, 9, "%08x", (unsigned)esp_random());
      session = token;
      sessionStarted = millis();
      server.send(200, "application/json", String("{\"token\":\"") + session + "\"}");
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
      if (apMode || pairingActive() || (app().netTlsBusy && ESP.getFreeHeap() < 65000) || ESP.getFreeHeap() < 46000) {
        server.send(204, "text/plain", "");
        return;
      }
      static uint8_t buf[MATRIX_W * MATRIX_H * 2];
      fb.toRgb565(buf);
      server.send_P(200, "application/octet-stream", (const char*)buf, sizeof(buf));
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
                    !hasEnabledLeague(app().settings) ? "IDLE" : app().partial ? "PARTIAL" :
                    !app().lastFetchMs ? "LOADING" : now - app().lastFetchMs > 240000UL ? "STALE" : "LIVE ESPN";
        d["target"] = USE_HUB75 ? "hub75" : "sim";
        d["uptimeSec"] = (uint64_t)esp_timer_get_time() / 1000000ULL;
        d["ready"] = app().hardwareReady;
        d["linkRecoveries"] = app().linkRecoveries;
        d["fetchAgeSec"] = app().lastFetchMs ? (int)((now - app().lastFetchMs) / 1000) : -1;
        d["sweepAgeSec"] = app().lastSweepMs ? (int)((now - app().lastSweepMs) / 1000) : -1;
        d["games"] = (int)app().games.size();
        d["fetch"] = app().fetchStatus;
        d["remote"] = app().remoteStatus;
        d["activeKey"] = app().activeGameKey;
        d["pinnedKey"] = app().pinnedGameKey;
        d["heap"] = (uint32_t)ESP.getFreeHeap();
        d["maxAlloc"] = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        d["minHeap"] = (uint32_t)ESP.getMinFreeHeap();
        d["reset"] = app().resetReason;
      }
      String out;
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
      char batch[1600];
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
        char key[40], away[20], home[20], status[40], bc[20];
        jsonEscapeCopy(key, sizeof(key), gm.key);
        jsonEscapeCopy(away, sizeof(away), gm.awayAbbr);
        jsonEscapeCopy(home, sizeof(home), gm.homeAbbr);
        jsonEscapeCopy(status, sizeof(status), gm.statusText);
        jsonEscapeCopy(bc, sizeof(bc), gm.broadcast);
        const char* st = gm.state == GS_PRE ? "pre" : (gm.state == GS_FINAL ? "final" : (gm.state == GS_BREAK ? "break" : "live"));
        char chunk[420];
        int clen = snprintf(chunk, sizeof(chunk),
                 "%s{\"key\":\"%s\",\"league\":\"%s\",\"away\":\"%s\",\"home\":\"%s\",\"awayScore\":%d,\"homeScore\":%d,"
                 "\"awayRank\":%d,\"homeRank\":%d,\"awayColor\":\"#%06X\",\"homeColor\":\"#%06X\",\"status\":\"%s\","
                 "\"state\":\"%s\",\"fav\":%s,\"primetime\":%s,\"crunch\":%s,\"upset\":%s,\"priority\":%d,\"broadcast\":\"%s\"}",
                 i ? "," : "", key, leagueInfo(gm.league).tag, away, home, gm.awayScore, gm.homeScore, gm.awayRank,
                 gm.homeRank, (unsigned)(gm.awayColor & 0xFFFFFF), (unsigned)(gm.homeColor & 0xFFFFFF), status, st,
                 gm.isFavorite ? "true" : "false", gm.isPrimetime ? "true" : "false", gm.isCrunchTime ? "true" : "false",
                 gm.isUpsetAlert ? "true" : "false", gm.priority, bc);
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
        copyStr(app().pinnedGameKey, sizeof(app().pinnedGameKey), key);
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
        if (leagueFromKey(fav["l"] | "") < 0 || !isValidTeamId(fav["id"] | "")) {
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
        settingsFromJson(cur, d, false);
        d.clear();  // free the incoming document BEFORE storage.save() builds its own
        bool orderChanged = false;
        for (int i = 0; i < L_COUNT; i++) {
          if (prevOrder[i] != cur.leagueOrder[i]) { orderChanged = true; break; }
        }
        bool favsChanged = (prevFavHash != hashFavs(cur.favorites));
        bool needRefetch = prevTz != cur.tzPosix || prevMax != cur.maxGames || prevScope != cur.collegeScope ||
                           prevConf != cur.prefConfMask || favsChanged || orderChanged;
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
          if (orderChanged || favsChanged) app().resetRotation = true;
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
      if (ssid.length() < 1 || ssid.length() > 32) {
        server.send(400, "application/json", "{\"ok\":false,\"err\":\"SSID must be 1-32 chars\"}");
        return;
      }
      if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63)) {
        server.send(400, "application/json", "{\"ok\":false,\"err\":\"password must be 8-63 chars\"}");
        return;
      }
      if (!storage.setWifi(ssid, pass)) {
        server.send(500, "application/json", R"({"ok":false,"err":"WiFi save failed. Try again."})");
        return;
      }
      server.send(200, "application/json", "{\"ok\":true}");
      pendingReboot = true;
      rebootAtMs = millis() + 600;
    });

    server.on("/api/ota/check", HTTP_POST, [this]() {
      if (!requireValidPost(256)) return;
      app().forceOta = true;
      server.sendHeader("Connection", "close");
      server.send(200, "application/json", "{\"ok\":true}");
    });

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
    if (session.length() && millis() - sessionStarted >= 900000UL) session = "";
    server.handleClient();
    if (pendingReboot && (int32_t)(millis() - rebootAtMs) >= 0) {
      pendingReboot = false;
      ESP.restart();
    }
  }
};
