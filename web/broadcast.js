const stationGroups={
  Streaming:{'ESPN+':'ESPN+',PRIME:'Prime Video',PEACK:'Peacock',NFLX:'Netflix',APPLE:'Apple TV','PARA+':'Paramount+',ESPN3:'ESPN3'},
  Television:{ABC:'ABC',CBS:'CBS',FOX:'FOX',NBC:'NBC',ESPN:'ESPN',ESPN2:'ESPN2',ESPNU:'ESPNU',ESPNEW:'ESPNEWS',FS1:'FS1',FS2:'FS2',CBSSN:'CBS Sports Network',GOLF:'Golf Channel',TNT:'TNT',TBS:'TBS',TRUTV:'truTV',USA:'USA Network'},
  'League & conference':{BTN:'Big Ten Network',ACCN:'ACC Network',SECN:'SEC Network',NFLN:'NFL Network',NBATV:'NBA TV',MLBN:'MLB Network',NHLN:'NHL Network'}
}
const stations=Object.assign({'*':'Any station'},...Object.values(stationGroups))
const sports={'*':'All sports',wcbb:'Women’s college basketball',cbb:'Men’s college basketball',cfb:'College football',nfl:'NFL',wnba:'WNBA',nba:'NBA',mlb:'MLB',nhl:'NHL',pga:'PGA Tour'}
const defaultBroadcast=()=>({mode:'custom',seconds:20,rules:[['ESPN+','wcbb',15],['ESPN+','cbb',15],['ESPN+','*',10]]})
let syncRules=[]
function broadcastSection(){
  return `<div class="segmented" role="radiogroup" aria-label="Broadcast sync mode">
    <label><input type="radio" name="syncMode" value="auto">Automatic</label>
    <label><input type="radio" name="syncMode" value="custom" checked>Custom</label>
    <label><input type="radio" name="syncMode" value="off">Off</label>
  </div>
  <div id="autoSync" hidden>
    <p>Delay updates by station and sport. Games without a rule stay live.</p>
    <div class="sync-head"><span>Station &amp; sport</span><span>Delay</span></div>
    <div id="syncRules"></div>
    <div class="sync-actions">${button('addSyncRule','Add rule',icon(9,18),'primary')}${button('resetSync','Restore defaults','','ghost')}</div>
    <small id="syncLimit" hidden>20 rules selected. Remove one to add another.</small>
    <details class="details-sep"><summary>How delays work ${icon(7,18)}</summary>
    <p>The board uses the first station listed by ESPN. A rule for both station and sport wins, followed by station, sport, then any game. Delays never add up.</p>
    <p>If the board scores first, increase the delay. If it falls behind, decrease it. The score, clock and final move together.</p></details>
  </div>
  <div id="customSync"><p>Use one delay for every live game. If the board scores before your TV, increase the delay.</p>
    ${range('syncSeconds','All games',0,60,defaultBroadcast().seconds)}</div>
  <p id="offSync" hidden>Show updates as soon as ESPN sends them. Your delay settings are kept.</p>`
}
function broadcastSnapshot(){
  return {mode:document.querySelector('input[name=syncMode]:checked').value,seconds:+$('syncSeconds').value,rules:syncRules.map(r=>[...r])}
}
function showSyncMode(){
  const mode=document.querySelector('input[name=syncMode]:checked').value
  for(const k of ['auto','custom','off'])$(k+'Sync').hidden=k!==mode
}
function fillBroadcast(settings=defaultBroadcast()){
  const {mode,seconds,rules}=settings
  for(const r of document.querySelectorAll('input[name=syncMode]'))r.checked=r.value===mode
  $('syncSeconds').value=seconds
  syncRules=rules.map(r=>[...r])
  showRules()
  showSyncMode()
}
function showRules(){
  $('syncRules').innerHTML=syncRules.map(([code,key,seconds],i)=>{
    const station=esc(stations[code]||code)
    const sport=key==='*'&&syncRules.some(([c,k])=>c===code&&k!=='*')?'All other sports':sports[key]
    const label=station+' · '+sport
    return `<div class="sync-rule" data-index="${i}">
      <button class="sync-name" type="button" data-edit-rule aria-label="Edit ${label}">
        <b>${station} ${icon(22,15)}</b><span>${sport}</span>
      </button>
      <button type="button" class="square" data-step="-1" aria-label="Decrease ${label}" ${seconds===0?'disabled':''}>${icon(10,18)}</button>
      <output aria-label="${label} delay">${seconds}<span>s</span></output>
      <button type="button" class="square" data-step="1" aria-label="Increase ${label}" ${seconds===60?'disabled':''}>${icon(9,18)}</button>
    </div>`
  }).join('')||'<p>No rules yet. All games are live.</p>'
  $('addSyncRule').disabled=syncRules.length>=20
  $('syncLimit').hidden=syncRules.length<20
}
function syncRuleDialog(i){
  const adding=i===syncRules.length
  const [code,key,seconds]=syncRules[i]||['','*',10]
  const opts=items=>Object.entries(items).map(([k,v])=>`<option value="${esc(k)}">${esc(v)}</option>`).join('')
  const extra={}
  for(const tag of [...games.map(g=>g.broadcast),...syncRules.map(r=>r[0])])
    if(tag&&!stations[tag]&&/^[A-Z0-9+ .-]{1,6}$/.test(tag))extra[tag]=tag
  const groups={...stationGroups}
  if(Object.keys(extra).length)groups['Other stations']=extra
  const choices=Object.entries(groups).map(([group,items])=>`<optgroup label="${esc(group)}">${opts(items)}</optgroup>`).join('')
  modal(adding?'Add broadcast rule':'Edit broadcast rule',`
    <label>Station<select id="station"><option value="" disabled>Choose a station</option><option value="*">Any station</option>${choices}</select></label>
    <label>Sport<select id="sport">${opts(sports)}</select></label>
    ${range('ruleSeconds','Delay',0,60,seconds)}
    ${adding?'':button('deleteSyncRule','Remove rule','','danger')}`,
    adding?'Add rule':'Apply',()=>{
      const station=$('station').value,sport=$('sport').value
      if(!station){$('err').textContent='Choose a station or select Any station.';return}
      if(syncRules.some(([c,k],j)=>j!==i&&c===station&&k===sport)){
        $('err').textContent='This rule already exists. Edit its delay in the list.'
        return
      }
      syncRules[i]=[station,sport,+$('ruleSeconds').value]
      dialog.close();showRules();edit()
      $('syncRules').children[i].querySelector('[data-edit-rule]').focus()
    })
  $('station').value=code
  $('sport').value=key
  bindRange($('ruleSeconds'))
  $('ruleSeconds').oninput=sync
  sync()
  if(!adding)$('deleteSyncRule').onclick=()=>{
    syncRules.splice(i,1)
    dialog.close();showRules();edit()
    $('addSyncRule').focus({preventScroll:true})
  }
}
function bindBroadcast(){
  $('syncRules').onclick=e=>{
    const btn=e.target.closest('button')
    if(!btn)return
    const row=btn.closest('.sync-rule'),i=+row.dataset.index
    if(btn.hasAttribute('data-edit-rule'))return syncRuleDialog(i)
    const n=syncRules[i][2]=Math.max(0,Math.min(60,syncRules[i][2]+Number(btn.dataset.step)))
    row.querySelector('output').innerHTML=n+'<span>s</span>'
    row.querySelector('[data-step="-1"]').disabled=n===0
    row.querySelector('[data-step="1"]').disabled=n===60
    edit()
  }
  $('addSyncRule').onclick=()=>syncRuleDialog(syncRules.length)
  $('resetSync').onclick=()=>{fillBroadcast();sync();edit()}
}
