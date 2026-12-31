const paths=[
  'M3 4h18v12H3zM8 20h8m-4-4v4',                                         // 0 display
  'M12 2.5l3 6 6.6 1-4.8 4.7 1.2 6.6-6-3.1-6 3.1 1.2-6.6-4.8-4.7L9 8.5Z', // 1 star (favorites)
  'M8 3h8v7a4 4 0 0 1-8 0ZM8 5H3q0 7 5 7m8-7h5q0 7-5 7m-4 2v6m-5 1h10',   // 2 trophy (leagues)
  'M20 15A9 9 0 0 1 9 3a9 9 0 1 0 11 12ZM17 3v6m-3-3h6',                  // 3 moon (night schedule)
  'M2 8q10-9 20 0M5 12q7-6 14 0M8 16q4-3 8 0M12 20h.1',                   // 4 wifi
  'M20 10A8 8 0 0 0 6 6L3 9m0-6v6h6m-5 5a8 8 0 0 0 14 4l3-3m0 6v-6h-6',   // 5 updates
  'M3 5h18v14H3zM3 10h18M9 10v9M15 10v9',                                 // 6 games scoreboard
  'M9 5l7 7-7 7',                                                         // 7 chevron right
  'M5 5l10 7-10 7zM19 5v14',                                              // 8 next
  'M5 12h14m-7-7v14',                                                     // 9 plus
  'M4 12h16',                                                             // 10 minus
  'M4 13l5 5L20 6',                                                       // 11 check
  'M12 2v3m0 14v3M2 12h3m14 0h3M5 5l2 2m10 10 2 2M5 19l2-2M17 7l2-2M17 12a5 5 0 1 1-10 0 5 5 0 1 1 10 0', // 12 sun
  'M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M12 6v6l4 2',                      // 13 clock
  'M3 6h5m4 0h9M3 18h9m4 0h5M8 3v6h4V3ZM12 15v6h4v-6Z',                   // 14 sliders (settings)
  'M6 14l6-6 6 6',                                                        // 15 arrow up
  'M6 10l6 6 6-6',                                                        // 16 arrow down
  'M9 4h9l-2 3v5l3 4H5l3-4V7L6 4ZM12 16v6',                               // 17 pin
  'M3 10l9-7 9 7v11h-6v-7H9v7H3Z',                                        // 18 home
  'M15 5l-7 7 7 7',                                                       // 19 back chevron
  'M11 19a8 8 0 1 1 0-16 8 8 0 0 1 0 16Zm10 2-4.3-4.3',                   // 20 search
  'M3 6h18v13H3zM8 2l4 4 4-4M9 10l6 2.5-6 2.5Z',                          // 21 broadcast
  'M4 16 17 3l4 4L8 20l-5 1zM14 6l4 4'                                   // 22 edit
]
function icon(i,w=20){return `<svg aria-hidden="true" width="${w}" height="${w}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"><path d="${paths[i]}"/></svg>`}

const $=id=>document.getElementById(id)
const esc=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;')

const keys=['display','favorites','leagues','schedule','wifi','updates','games','broadcast']
const labels=['Display & timing','Favorite teams','Leagues','Night schedule','WiFi & board name','Board updates','Games','Broadcast sync']
const leagues={
  nfl:'NFL',
  cfb:'CFB',
  cbb:'MBB',
  wcbb:'WBB',
  wnba:'WNBA',
  mlb:'MLB',
  nba:'NBA',
  nhl:'NHL',
  pga:'PGA Tour'
}
const teamLeagues=Object.keys(leagues).filter(k=>k!=='pga')
const featuredGames={
  nfl:'Primetime and playoffs',cfb:'Ranked matchups, bowls and playoffs',
  cbb:'Ranked matchups and tournaments',wcbb:'Ranked matchups and tournaments',
  wnba:'Playoffs',mlb:'Playoffs',nba:'Playoffs',nhl:'Playoffs',pga:'Majors and featured events'
}
const zones=['Eastern','Central','Mountain','Arizona (no daylight saving)','Pacific','Alaska','Hawaii']

let order=Object.keys(leagues)
let enabled=new Set(),favs=[]

function teamText(name,hex){
  const style=/^[a-f0-9]{6}$/i.test(hex)?' style="color:#'+hex+'"':''
  return '<span class="team-name"'+style+'>'+esc(name)+'</span>'
}

let dirty=false,gameFilter='all',backTarget='home'
const storeBack=v=>{try{sessionStorage.setItem('backTarget',v)}catch{}}
const loadBack=()=>{try{const v=sessionStorage.getItem('backTarget');return v==='home'||v==='settings'?v:''}catch{return ''}}
const zonesPOSIX=['EST5EDT,M3.2.0,M11.1.0','CST6CDT,M3.2.0,M11.1.0','MST7MDT,M3.2.0,M11.1.0','MST7','PST8PDT,M3.2.0,M11.1.0','AKST9AKDT,M3.2.0,M11.1.0','HST10']
function button(id,txt,ico='',cls=''){return `<button type="button"${id?` id="${id}"`:''}${cls?` class="${cls}"`:''}>${ico}${txt}</button>`}
function options(arr){return arr.map(t=>`<option>${t}</option>`).join('')}
function range(id,name,min,max,value){
  return `<div class="field"><div class="between"><label for="${id}">${name}</label><output id="${id}Val" for="${id}"></output></div><div class="line">${button(id+'Less',icon(10,18),'','square')}<input id="${id}" type="range" min="${min}" max="${max}" value="${value}">${button(id+'More',icon(9,18),'','square')}</div></div>`
}
function toggle(id,label,on=false){
  return `<label class="toggle"><span>${label}</span><input type="checkbox" id="${id}" ${on?'checked':''}></label>`
}
function timeBlock(id,label,on){
  const start=on?'21:00':'23:00',end='07:00'
  return toggle(id,label,on)+`<fieldset id="${id}Times" aria-label="${label}"><div class="times">${['Start','End'].map((n,i)=>`<label>${n}<input aria-label="${label} ${n}" type="time" id="${id+n}" value="${i?end:start}" required></label>`).join('')}</div>${on?range('dimBrightness','Dim brightness',10,220,33)+'<p class="note-box" id="dimWarn" role="status"></p>':''}</fieldset>`
}

const leagueOpts=teamLeagues.map(k=>`<option value="${k}">${leagues[k]}</option>`).join('')

const contents=[
  // 0 display
  range('brightness','Board brightness',10,220,143)+
  range('rotationSec','Time per game',3,30,10)+
  range('maxGames','Other games limit',10,40,32)+
  '<label>Time zone<select id="tz">'+zones.map((name,i)=>'<option value="'+zonesPOSIX[i]+'">'+name+'</option>').join('')+'</select></label>',

  // 1 favorites
  `<div class="search-bar">
    <div class="search-input-wrap">${icon(20,18)}<input id="fq" type="search" aria-label="Search teams" placeholder="Search teams" autocomplete="off"></div>
    <select id="fl" aria-label="Filter by league"><option value="all">All leagues</option>${leagueOpts}</select>
  </div>
  <div id="hits"></div>
  <div id="favs"></div>
  <details id="manual"><summary>Add by ESPN ID ${icon(7,18)}</summary>
    <label>League<select id="ml">${leagueOpts}</select></label>
    <label>ESPN team ID<input id="fid" inputmode="numeric" maxlength="12"></label>
    <label>Abbreviation (optional)<input id="fab" maxlength="6"></label>
    ${button('add','Add team',icon(9,18),'primary')}
  </details>`,

  // 2 leagues
  `<details id="gamePriority">
    <summary>Game priority ${icon(7,18)}</summary>
    <p>Live favorites come first. You can let NFL primetime games rotate with them.</p>
    ${toggle('shareNfl','Include NFL primetime')}
    <fieldset>
      <legend>After favorites</legend>
      <p>Choose which games get extra time when favorites are off. Unchecked leagues rotate normally.</p>
      ${Object.keys(leagues).map(k=>toggle('boost_'+k,leagues[k]+'<small>'+featuredGames[k]+'</small>',true)).join('')}
    </fieldset>
  </details>
  <div id="order"></div>
  <p id="clock"></p>
  <details class="details-sep"><summary>College coverage & conferences ${icon(7,18)}</summary>
    <label>Game coverage<select id="collegeScope">${options(['Power 4 / Power 5 + Top 25','Top 25 + favorites only'])}</select></label>
    <label>Preferred conferences</label>
    <div class="confs">${['Big 12','Big Ten','SEC','ACC','Big East'].map((t,i)=>`<label><input type="checkbox" id="pc_${2**i}" ${i===0?'checked':''}>${t}</label>`).join('')}</div>
  </details>`,

  // 3 schedule
  timeBlock('dim','Dim mode',true)+
  timeBlock('quiet','Quiet hours',false)+
  '<div class="info-note"><a href="#display">Change time zone</a></div>',

  // 4 wifi
  `<label>Board name<input id="hostname" value="scoreboard" maxlength="24" autocapitalize="off" autocomplete="off"></label>
  <p>Board address<br><b id="address"></b></p>
  ${button('setup','Add WiFi network',icon(4,18))}
  <button id="known">Saved networks</button><div id="profiles"></div><p id="network" role="status"></p>`,

  // 5 updates
  toggle('autoRemoteSync','Automatic updates',true)+
  `<p id="version">Checking status…</p>
   <p id="updateStatus" role="status"></p>
   <div class="update-buttons">
     <button id="install" type="button" class="primary" hidden>Install now</button>
     ${button('check','Check for updates',icon(5,18))}
   </div>`,

  // 6 games
  `<div class="games-grid">
    <div class="board-card games-mini">
      <div class="bezel-stage">
        <div class="bezel-head"><span class="board-state" id="miniState"><span id="miniStateTxt">On board</span></span><span id="miniLeague">NFL</span></div>
        <div class="led-frame"><canvas width="768" height="384" id="screenMini" class="led-canvas" role="img"></canvas></div>
      </div>
      <div class="actions">${button('keepMini','Pin game',icon(17,18))}${button('nextMini','Next game',icon(8,18),'primary')}</div>
    </div>
    <div>
      <div class="segmented" role="radiogroup" aria-label="Filter games">
        <label><input type="radio" name="gfilter" value="all" checked>All (<span id="cntAll">0</span>)</label>
        <label><input type="radio" name="gfilter" value="live">Live (<span id="cntLive">0</span>)</label>
        <label><input type="radio" name="gfilter" value="pre">Soon (<span id="cntPre">0</span>)</label>
        <label><input type="radio" name="gfilter" value="final">Final (<span id="cntFinal">0</span>)</label>
      </div>
      <div class="panel"><div id="queue"></div></div>
    </div>
  </div>`,

  // 7 broadcast
  broadcastSection()
]

const logo=`<svg aria-hidden="true" viewBox="0 0 56 56" width="32" height="32"><path d="M8 51V5" stroke="currentColor" stroke-width="5" stroke-linecap="round"/><path d="M11 5L54 18 11 32Z" fill="#ffb635"/><path fill="#0d1d10" d="M24 10l2 6 7 1-5 4 1 5-5-3-5 3 1-6-5-3 7-1Z"/></svg>`
const tabs=[['home','Home',18],['games','Games',6],['favorites','Teams',1],['settings','Settings',14]]
const topLevel=new Set(tabs.map(t=>t[0]))
const quick=(id,title,i)=>`<div class="quick"><span>${icon(i,20)}${title}<i class="gauge" aria-hidden="true"></i></span>${button(id+'Down',icon(10,18),'','square')}<output aria-label="${title}" id="${id}Now"></output>${button(id+'Up',icon(9,18),'','square')}</div>`
const row=(i,from='')=>`<a class="row" href="#${keys[i]}"${from?` data-from="${from}"`:''}>${icon(i===7?21:i,24)}<span>${labels[i]}</span>${icon(7,18)}</a>`
const list=(arr,from='')=>`<div class="list">${arr.map(i=>row(i,from)).join('')}</div>`

document.body.innerHTML=`
<header>
  <div class="hdr-in">
    <a href="#home" class="brand">${logo}GAME TIME</a>
    <nav class="top-nav" aria-label="Main navigation">${tabs.map(([k,l,i])=>`<a href="#${k}">${icon(i,18)}${l}</a>`).join('')}</nav>
    <span class="demo" id="boardName">Connecting…</span>
  </div>
</header>
<main inert>
  <section id="home" tabindex="-1" aria-label="Home">
    <div class="home-grid">
      <div class="board-card">
        <div class="bezel-stage">
          <div class="bezel-head">
            <span class="board-state" id="heroState"><span id="heroStateTxt">…</span></span>
            <span id="heroLeague"></span>
          </div>
          <div class="led-frame"><canvas width="768" height="384" id="screen" class="led-canvas" role="img"></canvas></div>
        </div>

        <div class="actions">
          ${button('keep','Pin game',icon(17,18))}
          ${button('next','Next game',icon(8,18),'primary')}
        </div>
      </div>
      <div>
        <div class="list">${quick('brightness','Brightness',12)}${quick('rotationSec','Time per game',13)}</div>
        <div class="list shortcuts">${row(0,'home')}${row(3,'home')}${row(2,'home')}</div>
      </div>
    </div>
  </section>

  <section id="settings" tabindex="-1">
    <div class="narrow-wrap">
      <h1>Settings</h1>
      ${list([0,7,3,2,4,5],'settings')}
      <div class="board-options">
        <details id="boardDiag"><summary>Board information ${icon(7,18)}</summary>
          <div id="diagnostics" class="diag-grid"></div><small id="fresh"></small></details>
      </div>
    </div>
  </section>

  ${contents.map((html,i)=>{
    const k=keys[i],isGames=i===6,isTop=isGames||i===1
    const defBack=i===4||i===5||i===7?'settings':'home'
    const body=isGames?html:`<div class="panel">${html}</div>`
    return `<section id="${k}" tabindex="-1"><div class="${isGames?'':'narrow-wrap'}">
      ${isTop?'':`<a class="back" href="#${defBack}">${icon(19,18)}<span>${defBack==='home'?'Home':'Settings'}</span></a>`}
      <h1>${labels[i]}</h1>
      ${body}
    </div></section>`
  }).join('')}
</main>
<footer>
  <div id="pending" hidden>
    <div class="pending-meta" id="pendingMeta" role="status">Unsaved changes</div>
    <div class="pending-btns">
      ${button('undo','Undo all','','ghost')}
      ${button('save','Save all',icon(11,18),'primary')}
    </div>
  </div>
  <nav class="bottom-nav" aria-label="Main">${tabs.map(([k,l,i])=>`<a href="#${k}">${icon(i,22)}${l}</a>`).join('')}</nav>
</footer>
<div id="notice" role="status" hidden></div>
<dialog aria-labelledby="dialogTitle"><div id="modal"></div></dialog>`

const dialog=document.querySelector('dialog')
bindBroadcast()
if('scrollRestoration' in history)history.scrollRestoration='manual'

let toastTimer
function toast(message){
  clearTimeout(toastTimer)
  $('notice').textContent=message
  $('notice').hidden=false
  toastTimer=setTimeout(()=>$('notice').hidden=true,2400)
}

// Keep taps in this document. Native fragment navigation can scroll to a
// section before it is ready and can trigger another load in mobile browsers.
function navigate(hash,from=backTarget){
  if(hash!==location.hash){
    try{history.pushState({back:from},'',hash)}
    catch{location.hash=hash;return}
  }
  route()
}

let routedHash
function route(){
  routedHash=location.hash
  const raw=location.hash.slice(1)
  const page=keys.includes(raw)||raw==='settings'?raw:'home'
  if(page==='home'||page==='settings'){
    backTarget=page
    storeBack(backTarget)
  }else if(!topLevel.has(page)){
    const def=page==='wifi'||page==='updates'||page==='broadcast'?'settings':'home'
    if(history.state&&(history.state.back==='home'||history.state.back==='settings')){
      backTarget=history.state.back
    }else{
      backTarget=loadBack()||def
    }
    storeBack(backTarget)
  }
  const activeTab=topLevel.has(page)?page:backTarget
  document.querySelectorAll('nav a').forEach(a=>{
    a.setAttribute('aria-current',a.hash==='#'+activeTab?'page':'false')
  })
  document.querySelectorAll('section').forEach(s=>s.hidden=s.id!==page)
  const backLink=document.querySelector(`#${page} .back`)
  if(backLink){
    backLink.setAttribute('href','#'+backTarget)
    backLink.querySelector('span').textContent=backTarget==='home'?'Home':'Settings'
  }
  $(page).focus({preventScroll:true})
  scrollTo(0,0)
  if(page==="favorites")loadTeams()
  refresh()
}

function summary(){
  meters()
  for(const id of ['brightness','rotationSec']){
    $(id+'Now').textContent=$(id+'Val').textContent
    $(id+'Down').disabled=$(id+'Less').disabled
    $(id+'Up').disabled=$(id+'More').disabled
  }
  const dimTooHigh=$('dim').checked&&(+$('dimBrightness').value>=+$('brightness').value)
  $('dimWarn').textContent=dimTooHigh?'Dim brightness must be lower.':''
}

function snapshotObj(){
  const values={}
  document.querySelectorAll('main input, main select').forEach(el=>{
    if(!el.id||['fq','fl','ml','fid','fab','syncSeconds'].includes(el.id)||el.id.startsWith('lg_')||el.type==='radio')return
    values[el.id]=el.type==='checkbox'?el.checked:el.value
  })
  return {values,order:[...order],enabled:order.filter(k=>enabled.has(k)),favs:favs.map(f=>[...f]),broadcastSync:broadcastSnapshot()}
}
const snapshot=()=>JSON.stringify(snapshotObj())

function describeChanges(){
  const cur=snapshotObj(),base=JSON.parse(saved),changed=new Set()
  const v=cur.values,bv=base.values
  if(v.brightness!==bv.brightness)changed.add(`Brightness (${$('brightnessVal').textContent})`)
  if(v.rotationSec!==bv.rotationSec)changed.add(`Time per game (${$('rotationSecVal').textContent})`)
  if(v.maxGames!==bv.maxGames)changed.add('Max games')
  if(v.tz!==bv.tz)changed.add('Time zone')
  if(['dim','dimStart','dimEnd','dimBrightness','quiet','quietStart','quietEnd'].some(k=>v[k]!==bv[k]))changed.add('Night schedule')
  if(v.hostname!==bv.hostname)changed.add('Board name')
  if(v.autoRemoteSync!==bv.autoRemoteSync)changed.add('Auto updates')
  if(JSON.stringify(cur.broadcastSync)!==JSON.stringify(base.broadcastSync))changed.add('Broadcast sync')
  if(v.shareNfl!==bv.shareNfl||Object.keys(leagues).some(k=>v['boost_'+k]!==bv['boost_'+k]))changed.add('Game priority')
  if(v.collegeScope!==bv.collegeScope||Object.keys(v).some(k=>k.startsWith('pc_')&&v[k]!==bv[k])||JSON.stringify(cur.order)!==JSON.stringify(base.order)||JSON.stringify(cur.enabled)!==JSON.stringify(base.enabled))changed.add('Leagues')
  if(JSON.stringify(cur.favs)!==JSON.stringify(base.favs))changed.add('Favorite teams')
  const list=[...changed]
  if(!list.length)return ''
  return list.length===1?'Unsaved: '+list.join(', '):`${list.length} unsaved changes`
}

function edit(){
  summary()
  dirty=snapshot()!==saved
  $('pending').hidden=!dirty
  document.body.classList.toggle('dirty',dirty)
  if(dirty)$('pendingMeta').textContent=describeChanges()
}

$('undo').onclick=()=>{
  const data=JSON.parse(saved)
  for(const [k,v] of Object.entries(data.values))if($(k))$(k)[typeof v==='boolean'?'checked':'value']=v
  order=[...data.order];enabled=new Set(data.enabled);favs=data.favs.map(f=>[...f])
  fillBroadcast(data.broadcastSync)
  showOrder();favorites();hits();sync();edit();toast('Changes undone')
}

function showOrder(){
  $('order').innerHTML=order.map((k,i)=>`
    <div class="league${k==='pga'?' league-pga':''}">
      <label for="lg_${k}">${i+1}. ${leagues[k]}</label>
      <div class="move-grp">
        ${[-1,1].map(d=>`<button type="button" class="square" data-move="${i}" data-dir="${d}" aria-label="Move ${leagues[k]} ${d<0?'up':'down'}" ${i+d<0||i+d>=order.length?'disabled':''}>${icon(d<0?15:16,18)}</button>`).join('')}
      </div>
      <input id="lg_${k}" type="checkbox" aria-label="${leagues[k]}" ${enabled.has(k)?'checked':''}>
      ${k==='pga'?'<p id="pgaPriority">Majors get the most time. The Players, Signature Events, FedExCup Playoffs and team cups get extra time. Other tournaments rotate normally.</p>':''}
    </div>`).join('')
  clockHint()
}

function clockHint(){
  $('clock').textContent=enabled.size?'':'Clock only'
  $('pgaPriority').hidden=!enabled.has('pga')||!$('boost_pga').checked
}

function favorites(){
  $('favs').innerHTML=favs.length?favs.map(([k,id,ab],i)=>{
    const found=teams[k]?.find(t=>t[0]===id)
    const name=found?found[2]:(ab||'Team '+id)
    return `<div class="item"><div><b>${teamText(name,teamColors[k]?.[id])}</b>${['cfb','cbb','wcbb'].includes(k)?'<small>'+leagues[k]+'</small>':''}</div><button type="button" class="sm danger" data-remove="${i}" aria-label="Remove ${esc(name)}">Remove</button></div>`
  }).join(''):'<p>No favorites</p>'
}

const proLeagues=new Set(['nfl','mlb','nba','nhl','wnba'])
function hits(){
  const filter=$('fl').value,q=$('fq').value.trim().toLowerCase()
  if(!q){$('hits').innerHTML='';return}
  if(!teams.nfl){$('hits').textContent='Loading teams…'; loadTeams();return}
  const pool=filter==='all'?teamLeagues:[filter]
  const matches=[]
  for(const k of pool){
    const isPro=proLeagues.has(k)?0:1
    for(const [id,a,n] of teams[k]||[]){
      const al=a.toLowerCase(),nl=n.toLowerCase()
      if(String(id)===q||al.includes(q)||nl.includes(q)){
        const words=nl.split(/\s+/)
        const score=(id===q||al===q)?0:words.includes(q)?1:(nl.startsWith(q)||al.startsWith(q))?2:3
        matches.push({score,isPro,k,id,a,n})
      }
    }
  }
  matches.sort((x,y)=>x.score-y.score||x.isPro-y.isPro||x.n.localeCompare(y.n))
  const top=matches.slice(0,12)
  $('hits').innerHTML=top.length?top.map(({k,id,a,n})=>{
    const added=favs.some(t=>t[0]===k&&t[1]===id)
    return `<div class="item"><div><b>${teamText(n,teamColors[k]?.[id])}</b>${['cfb','cbb','wcbb'].includes(k)?'<small>'+leagues[k]+'</small>':''}</div>${added?'<button type="button" class="sm" disabled>Added</button>':`<button type="button" class="sm primary" aria-label="Add ${esc(n)}, ${esc(leagues[k])}" data-add="${k}:${esc(id)}">Add</button>`}</div>`
  }).join(''):'<p>No matches</p>'
}

function add(k,id,abbr){
  if(!leagues[k])return toast('Choose a valid league.')
  if(!/^\d{1,12}$/.test(id))return toast('Enter an ESPN ID with 1 to 12 digits.')
  if(favs.some(t=>t[0]===k&&t[1]===id))return toast('Already in favorites.')
  if(favs.length>=40)return toast('Limit of 40 favorites reached. Remove one first.')
  favs.push([k,id,(abbr||'').toUpperCase().slice(0,6)])
  $('fq').value=$('fid').value=$('fab').value=''
  hits();favorites();edit()
  toast('Team added')
}

const clean=()=>$('hostname').value.toLowerCase().replace(/[^a-z0-9-]/g,'').replace(/^-+|-+$/g,'')||'scoreboard'

function sync(){
  for(const k of ['dim','quiet'])$(k+'Times').disabled=!$(k).checked
  $('address').textContent='http://'+clean()+'.local'
  for(const r of document.querySelectorAll('input[type=range]')){
    const val=(r.id==='rotationSec'||r.id.endsWith('Seconds'))?r.value+' sec':r.id==='maxGames'?r.value:Math.round(r.value/2.2)+'%'
    $(r.id+'Val').textContent=val
    r.setAttribute('aria-valuetext',val)
    $(r.id+'Less').disabled=+r.value<=+r.min
    $(r.id+'More').disabled=+r.value>=+r.max
  }
}

function bindRange(r){
  const stepPct=r.id==='brightness'||r.id==='dimBrightness'
  for(const d of [-1,1]){
    const btn=$(r.id+(d<0?'Less':'More'))
    btn.setAttribute('aria-label',(d<0?'Decrease ':'Increase ')+r.labels[0].textContent)
    btn.onclick=()=>{
      let next=+r.value
      if(stepPct){
        const snapped=Math.round(next/11)*11
        next=snapped+d*11
        if(next===+r.value)next+=d*11
      }else{
        next+=d
      }
      r.value=Math.max(+r.min,Math.min(+r.max,next))
      sync();if(!dialog.contains(r))edit()
    }
  }
}
document.querySelectorAll('main input[type=range]').forEach(bindRange)

document.querySelector('main').oninput=e=>{
  const el=e.target,id=el.id
  if(el.name==='gfilter'){gameFilter=el.value;game();return}
  if(el.name==='syncMode')showSyncMode()
  if(id==='fq'||id==='fl')return hits()
  if(['ml','fid','fab'].includes(id))return
  if(id.startsWith('lg_')){enabled[el.checked?'add':'delete'](id.slice(3));clockHint()}
  if(id==='boost_pga')clockHint()
  sync();edit()
}

function modal(title,content,action,fn){
  $('modal').innerHTML=`<h2 id="dialogTitle">${title}</h2>${content}<p role="alert" id="err"></p><div class="between">${button('cancel','Cancel','','ghost')}${button('ok',action,'','primary')}</div>`
  $('cancel').onclick=()=>dialog.close()
  $('ok').onclick=fn
  if(!dialog.open)dialog.showModal()
}

dialog.onclose=()=>{if(!dialog.open)$('modal').replaceChildren()}
dialog.onkeydown=e=>{if(e.key==='Enter'&&e.target.tagName==='INPUT')$('ok').click()}

document.addEventListener('click',e=>{
  const link=e.target.closest('a')
  if(link){
    if(!link.matches('a[href^="#"]')||e.defaultPrevented||e.button!==0||e.metaKey||e.ctrlKey||e.shiftKey||e.altKey)return
    e.preventDefault()
    navigate(link.hash,link.dataset.from||backTarget)
    return
  }
  const b=e.target.closest('button')
  if(!b)return
  const {move,dir,remove,add:teamKey,pin:p}=b.dataset
  if(p!==undefined)pinGame(p)
  if(move!==undefined){
    const i=+move,d=+dir,j=i+d
    if(j>=0&&j<order.length){
      [order[i],order[j]]=[order[j],order[i]]
      showOrder();edit()
      const sameBtn=document.querySelector(`[data-move="${j}"][data-dir="${d}"]`)
      const altBtn=document.querySelector(`[data-move="${j}"][data-dir="${-d}"]`)
      const target=(sameBtn&&!sameBtn.disabled)?sameBtn:altBtn
      target?.focus({preventScroll:true})
    }
  }
  if(remove!==undefined){
    favs.splice(+remove,1)
    favorites();hits();edit()
    toast('Team removed')
  }
  if(teamKey){
    const [k,id]=teamKey.split(':')
    const found=teams[k]?.find(t=>t[0]===id)
    add(k,id,found?found[1]:'')
  }
  if(b.id==='add')add($('ml').value,$('fid').value.trim(),$('fab').value.trim())
})

for(const id of ['brightness','rotationSec']){
  for(const [a,b] of [['Down','Less'],['Up','More']]){
    const btn=$(id+a),source=$(id+b)
    btn.setAttribute('aria-label',source.getAttribute('aria-label'))
    btn.onclick=()=>source.click()
  }
}
