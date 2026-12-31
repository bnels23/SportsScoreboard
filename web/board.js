const teams={},teamColors=TEAM_PALETTE
let activeKey='',pinnedKey='',games=[],saved=''
let quietFrame=false,state={},frameAt=0,gamesAt=0,stateAt=0,loadingTeams=false,writing=false,polling=false
const main=document.querySelector('main')
const byTag={NFL:'nfl',CFB:'cfb',MBB:'cbb',WBB:'wcbb',WNBA:'wnba',MLB:'mlb',NBA:'nba',NHL:'nhl'}

async function loadTeams(){
  if(teams.nfl||loadingTeams)return
  loadingTeams=true
  try{
    const list=await request('https://raw.githubusercontent.com/bnels23/SportsScoreboard/main/remote/teams.json',{cache:'default',credentials:'omit'})
    for(const k of teamLeagues){
      teams[k]=(list[k]||[]).filter(t=>Array.isArray(t)&&/^\d{1,12}$/.test(t[0])&&typeof t[1]==='string'&&typeof t[2]==='string')
    }
    favorites();hits()
  }catch{
    $('hits').textContent='Team search offline. Add by ESPN ID.'
  }finally{loadingTeams=false}
}

function teamTint(g,side){
  const color=g[side+'Color']||''
  const hex=teamColors[byTag[g.league]]?.[g[side+'Id']]
  let tint
  if(/^#[0-9a-f]{6}$/i.test(color)){
    let rgb=color.slice(1).match(/../g).map(c=>parseInt(c,16))
    while(rgb.reduce((n,v,i)=>n+[.2126,.7152,.0722][i]*((v/255+.055)/1.055)**2.4,0)<.34)
      rgb=rgb.map(v=>Math.ceil(v+(255-v)*.08))
    tint=rgb.map(v=>v.toString(16).padStart(2,'0')).join('')
  }
  return hex||tint
}
function team(g,side){
  const rank=g[side+'Rank']
  return teamText((rank?'#'+rank+' ':'')+g[side],teamTint(g,side))
}
function golfLeaders(g){
  return g.syncing||g.state==='pre'?[]:g.leaders.slice(0,3)
}
function golfCard(g){
  const head=`<div class="golf-head"><b>${esc(g.tournament)}</b><span>${esc(g.tier)}</span></div>`
  const rows=golfLeaders(g)
  if(!rows.length)return head
  return head+`<table class="golf-table" aria-label="${esc(g.tournament)} leaderboard">
    <thead><tr><th>Player</th><th>Total</th><th>Thru</th></tr></thead>
    <tbody>${rows.map(row=>`<tr><th scope="row">${esc(row.name)}</th><td class="game-score">${esc(row.score)}</td><td>${esc(row.thru)}</td></tr>`).join('')}</tbody>
  </table>`
}
function boardLabel(g){
  if(!g)return state.mode||'LED display'
  if(g.league==='PGA'){
    const rows=golfLeaders(g).map(x=>{
      const thru=x.thru==='F'?'finished':x.thru==='-'?'':`through ${x.thru}`
      return [x.name,x.score==='E'?'even':x.score,thru].filter(Boolean).join(' ')
    })
    return [g.tournament,g.syncing?'Syncing':g.status,...rows].join(', ')
  }
  return (g.syncing?[g.away,g.home,'Syncing']:[g.away,g.awayScore,g.home,g.homeScore,g.status]).join(' ')
}
function game(){
  const live=games.find(g=>g.key===activeKey)
  const pinned=!!pinnedKey
  for(const id of ['screen','screenMini'])$(id).setAttribute('aria-label',quietFrame?'Quiet hours':boardLabel(live))
  const status=live?({live:'Live',break:'Break',pre:'Upcoming',final:'Final'}[live.state]||''):''
  for(const prefix of ['hero','mini']){
    $(prefix+'StateTxt').textContent=quietFrame?'Quiet hours':pinned?'Pinned':status
    $(prefix+'State').dataset.state=quietFrame?'':pinned?'pinned':live?.state||''
    $(prefix+'League').textContent=live?.league||''
  }
  for(const id of ['keep','keepMini']){
    $(id).innerHTML=icon(17,18)+(pinned?'Unpin game':'Pin game')
    $(id).setAttribute('aria-pressed',String(pinned))
    $(id).disabled=!activeKey&&!pinned
  }
  const group=g=>g.state==='break'?'live':g.state
  for(const k of ['All','Live','Final','Pre'])$('cnt'+k).textContent=games.filter(g=>k==='All'||group(g)===k.toLowerCase()).length
  const line=(g,k)=>`<div class="game-line">${team(g,k)}<span class="game-score">${g.state==='pre'||g.syncing?'':esc(g[k+'Score'])}</span></div>`
  const html=games.filter(g=>gameFilter==='all'||group(g)===gameFilter).map(g=>{
    const on=g.key===activeKey,held=g.key===pinnedKey
    const delay=g.syncDelaySec&&group(g)==='live'?g.syncDelaySec+'s delay':''
    const isGolf=g.league==='PGA'
    const meta=[g.league,g.syncing?'Syncing':g.status,stations[g.broadcast]||g.broadcast,delay,g.upset&&'Upset',g.crunch&&'Crunch',held?'Pinned':on?'On board':''].filter(Boolean)
    const body=isGolf?golfCard(g):line(g,'away')+line(g,'home')
    const pinName=isGolf?g.tournament:`${g.away} vs ${g.home}`
    return `<div class="item ${on?'playing':''}"><div>${body}<small>${esc(meta.join(' · '))}</small></div>
      <button class="sm ${held?'primary':''}" data-pin="${esc(g.key)}" aria-label="${held?'Unpin':'Pin'} ${esc(pinName)}">${icon(17,16)}${held?'Unpin':'Pin'}</button></div>`
  }).join('')
  const focused=$('queue').contains(document.activeElement)?document.activeElement.dataset.pin:null
  $('queue').innerHTML=html||`<p>${gamesAt?'No games':'Loading games…'}</p>`
  if(focused)Array.from($('queue').querySelectorAll('button')).find(b=>b.dataset.pin===focused)?.focus({preventScroll:true})
}

async function request(path,params={}){
  const ctrl=new AbortController(),timer=setTimeout(()=>ctrl.abort(),params.method?9000:5500)
  try{
    const r=await fetch(path,{cache:'no-store',...params,signal:ctrl.signal})
    if(r.status===204)return null
    if(path==='/api/frame'&&r.ok){
      const bytes=await r.arrayBuffer()
      if(bytes.byteLength!==4096)return null
      const key=r.headers.get('X-Game'),quiet=r.headers.has('X-Quiet')
      if(quiet!==quietFrame||key!==null&&key!==activeKey){
        quietFrame=quiet
        if(key!==null)activeKey=key
        game()
      }
      return bytes
    }
    const data=await r.json()
    if(!r.ok||data.ok===false)throw Error(data.err||'Board unavailable')
    return data
  }finally{clearTimeout(timer)}
}
function send(path,data={}){
  return request('/api/'+path,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)})
}
let writeGeneration=0
function updateButtons(){
  $('check').disabled=$('install').disabled=!!state.otaBusy||writing
}
async function write(fn){
  if(writing||!saved)return
  writeGeneration++
  writing=true
  updateButtons()
  try{
    await fn()
  }catch(e){toast(e.name==='AbortError'?'Board timed out':e.message)}
  finally{writing=false;updateButtons();refresh()}
}
function pinGame(key){
  const next=pinnedKey===key?'':key
  return write(async()=>{await send('pin',{key:next});pinnedKey=next;game();toast(next?'Pinned':'Unpinned')})
}
$('keep').onclick=$('keepMini').onclick=()=>pinGame(pinnedKey||activeKey)
$('next').onclick=$('nextMini').onclick=()=>write(async()=>{await send('rotation/next');pinnedKey='';game()})
function updateFirmware(version){
  return write(async()=>{
    const message=version?'Preparing installation…':'Checking for updates…'
    $('updateStatus').textContent=message
    try{
      await send(version?'ota/install':'ota/check',version?{version}:{})
      state.otaBusy=true
      state.remote=message
      diagnostics()
    }catch(e){
      $('updateStatus').textContent='Could not contact the board. Try again.'
      throw e
    }
  })
}
$('check').onclick=()=>updateFirmware()
$('install').onclick=()=>{
  if(dirty)return toast('Save or undo changes first')
  const version=state.otaVersion
  if(!version||state.otaBusy)return
  modal('Install '+esc(version)+' now?','<p>The board will restart and interrupt any live game. Keep it plugged in until scores return.</p>','Install',()=>{
    dialog.close()
    updateFirmware(version)
  })
}
$('setup').onclick=()=>{
  if(dirty)return toast('Save or undo changes first')
  modal('Restart for WiFi setup?','<p>Join Scoreboard-Setup with the password on the display. Open 192.168.4.1.</p>','Restart',()=>{
    dialog.close()
    setTimeout(()=>write(async()=>{await send('wifi/setup');$('network').textContent='Join Scoreboard-Setup · 192.168.4.1'}),30)
  })
}
function listNetworks(){
  write(async()=>{
    const data=await send('wifi/profiles')
    $('profiles').innerHTML=data.networks.map((ssid,i)=>`<div class="item"><b>${esc(ssid)}</b>${ssid===data.current?'Connected':`<button class="sm" data-forget="${i}">Forget</button>`}</div>`).join('')
    $('profiles').onclick=e=>{
      const ssid=data.networks[e.target.closest('button')?.dataset.forget]
      if(!ssid)return
      modal('Forget '+esc(ssid)+'?','','Forget',()=>{
        dialog.close()
        write(async()=>{await send('wifi/forget',{ssid});$('profiles').replaceChildren();toast('Network forgotten');setTimeout(listNetworks,100)})
      })
    }
  })
}
$('known').onclick=listNetworks

const mapping={quiet:'quietHoursEnabled',dim:'dimModeEnabled'}
function fill(s){
  if(!s?.leagues||!Array.isArray(s.favorites))throw Error('Settings unavailable')
  const all=Object.keys(leagues)
  order=[...new Set([...(s.leagueOrder||[]).filter(k=>all.includes(k)),...all])]
  enabled=new Set(all.filter(k=>s.leagues[k]))
  favs=s.favorites.map(t=>[t.l,String(t.id),t.abbr||''])
  fillBroadcast(s.broadcastSync)
  if(s.tz&&!zonesPOSIX.includes(s.tz))$('tz').add(new Option(s.tz,s.tz))
  for(const id of Object.keys(snapshotObj().values)){
    const val=s[mapping[id]||id]
    if(id.startsWith('pc_'))$(id).checked=!!(s.prefConfMask&Number(id.slice(3)))
    else if(id.startsWith('boost_'))$(id).checked=s.gamePriority?.boost?.[id.slice(6)]??true
    else if(id==='shareNfl')$(id).checked=s.gamePriority?.shareNfl??false
    else if(id==='collegeScope')$(id).selectedIndex=val===0?1:0
    else if(val!=null)$(id)[$(id).type==='checkbox'?'checked':'value']=val
  }
  showOrder();favorites();sync()
  saved=snapshot();edit()
  main.inert=false
  $('boardName').textContent=s.hostname||'scoreboard'
}
function payload(){
  const {values,order,enabled,favs,broadcastSync}=snapshotObj()
  const data={broadcastSync,gamePriority:{boost:{}},leagueOrder:order,leagues:Object.fromEntries(order.map(k=>[k,enabled.includes(k)])),
    favorites:favs.map(([l,id,abbr])=>({l,id,abbr})),prefConfMask:0}
  for(const [id,v] of Object.entries(values)){
    if(id.startsWith('pc_')){if(v)data.prefConfMask|=Number(id.slice(3))}
    else if(id.startsWith('boost_'))data.gamePriority.boost[id.slice(6)]=v
    else if(id==='shareNfl')data.gamePriority.shareNfl=v
    else if(id==='collegeScope')data.collegeScope=1-$('collegeScope').selectedIndex
    else data[mapping[id]||id]=$(id).type==='range'?Number(v):v
  }
  return data
}
$('save').onclick=()=>{
  const bad=document.querySelector('input[type=time]:invalid')
  if(bad){navigate('#schedule');setTimeout(()=>bad.reportValidity(),80);return}
  write(async()=>{
    $('hostname').value=clean();sync()
    const body=payload(),sent=snapshot()
    $('pendingMeta').textContent='Saving…'
    $('undo').disabled=$('save').disabled=true
    try{
      const r=await send('settings',body)
      if(r.favs!==undefined&&r.favs!==body.favorites.length)throw Error('Check favorite teams')
      const renamed=JSON.parse(saved).values.hostname!==body.hostname
      saved=sent;gamesAt=0
      toast(renamed?'Saved · '+body.hostname+'.local':'Saved')
    }finally{$('undo').disabled=$('save').disabled=false;edit()}
  })
}

function diagnostics(){
  const s=state
  $('boardName').textContent=s.hostname||'scoreboard'
  $('version').textContent='Installed firmware '+s.fw
  const offered=s.otaVersion&&!s.otaBusy
  const status=offered&&s.remote==='Update available'?'':s.remote
  $('updateStatus').textContent=[offered?'Version '+s.otaVersion+' is available.':'',status].filter(Boolean).join(' ')
  $('install').hidden=!s.otaVersion
  updateButtons()
  const rows={Address:s.hostname+'.local','IP address':s.ip,WiFi:s.rssi+' dBm',Firmware:s.fw,Games:s.games,Status:s.mode,Scores:s.fetch,'Free heap':s.heap,'Min heap':s.minHeap}
  $('diagnostics').innerHTML=Object.entries(rows).map(([k,v])=>`<div class="diag-item"><small>${k}</small><b>${esc(v??'—')}</b></div>`).join('')
  const age=t=>t?Math.round((Date.now()-t)/1000)+'s':'—'
  $('fresh').textContent=`Preview ${age(frameAt)} · Games ${age(gamesAt)} · Board ${age(stateAt)} · ESPN ${s.fetchAgeSec>=0?s.fetchAgeSec+'s':'—'}`
}

// Serialize reads and pause the matrix feed off screen.
let due=0,retryGames=0
function refresh(){due=0;stateAt=0;setTimeout(poll,100)}
async function poll(){
  if(polling||writing||document.hidden)return
  polling=true
  try{
    if(!saved){fill(await request('/api/settings'));route()}
    const home=!$('home').hidden,queue=!$('games').hidden
    const mirror=home||queue&&matchMedia('(min-width:860px)').matches
    const now=Date.now()
    if(now-stateAt>(!$('updates').hidden&&state.otaBusy?1500:home||queue?3500:15000)){
      const generation=writeGeneration
      const s=await request('/api/state')
      if(!s||writing||generation!==writeGeneration)return
      state=s;stateAt=Date.now();diagnostics()
      const key=mirror&&frameAt&&now-frameAt<4000?activeKey:s.activeKey
      if(activeKey!==key||pinnedKey!==s.pinnedKey){
        activeKey=key||'';pinnedKey=s.pinnedKey||'';game()
      }
    }
    if(writing||document.hidden)return
    if((home||queue)&&now-gamesAt>=10000&&now>=retryGames){
      retryGames=now+1500
      const data=await request('/api/games')
      if(data){games=data;gamesAt=Date.now();game()}
    }
    if(mirror&&!writing&&!document.hidden&&(!$('home').hidden||!$('games').hidden)&&Date.now()>=due){
      due=Date.now()+1500
      const buf=await request('/api/frame')
      if(buf)drawFrame(buf)
    }
  }catch(e){
    if(state.otaBusy&&!$('updates').hidden)$('updateStatus').textContent='Waiting for the board to reconnect…'
    if(!saved||Date.now()-stateAt>10000)$('boardName').textContent='Reconnecting…'
  }finally{polling=false}
}
// Back/Forward can fire both events for the same history entry.
onpopstate=onhashchange=()=>{if(routedHash!==location.hash)route()}
document.addEventListener('visibilitychange',refresh)
route();poll();setInterval(poll,750)
