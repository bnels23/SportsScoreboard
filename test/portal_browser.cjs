const fs=require('node:fs')
const path=require('node:path')
const os=require('node:os')
const {execFileSync}=require('node:child_process')
const assert=require('node:assert/strict')
const {chromium}=require('playwright-core')
const http=require('node:http')
const root=path.resolve(__dirname,'..')
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'scoreboard-portal-'))
const html=path.join(dir,'index.html')
const teams=JSON.parse(fs.readFileSync(path.join(root,'remote/teams.json'),'utf8'))
const state={
 configVersion:1,userCustomized:true,brightness:143,rotationSec:10,maxGames:32,
 collegeScope:1,prefConfMask:0,quietHoursEnabled:false,quietStart:'23:00',quietEnd:'07:00',
 dimModeEnabled:false,dimStart:'21:00',dimEnd:'07:00',dimBrightness:35,hostname:'scoreboard',
 tz:'CST6CDT,M3.2.0,M11.1.0',autoRemoteSync:true,
 leagues:{nfl:true,cfb:true,cbb:true,wcbb:true,wnba:true,mlb:true,nba:false,nhl:false},
 leagueOrder:['nfl','cfb','cbb','wcbb','wnba','mlb','nba','nhl'],
 favorites:[{l:'nfl',id:'12',abbr:'KC'}]
}
// Optionally use the native test's actual RGB565 bytes and /api/games payload.
const golfFrame=process.env.GOLF_FRAME
const mastersGame=golfFrame?JSON.parse(fs.readFileSync(golfFrame+'.json','utf8')):{
 key:'8:100',league:'PGA',state:'live',status:'R4',primetime:true,priority:1675,
 tournament:'Masters Tournament',tier:'major',round:4,leaders:[
  {name:'Scheffler',score:'-14',thru:'15'},{name:'McIlroy',score:'-13',thru:'16'},{name:'Hovland',score:'-12',thru:'F'}
 ]}
const games=[
 {key:'0:12',league:'NFL',away:'BUF',home:'KC',awayScore:17,homeScore:21,awayColor:'#005bbb',homeColor:'#e31837',status:'4Q 02:10',state:'live',fav:true,priority:0},
 {key:'5:16',league:'MLB',away:'STL',home:'CHC',awayScore:2,homeScore:3,awayColor:'#be0a14',homeColor:'#0e3386',status:'TOP 6',state:'live',fav:false,priority:1},
 {key:'1:66',league:'CFB',away:'KU',home:'ISU',awayScore:21,homeScore:28,awayColor:'#0051ba',homeColor:'#ae192d',status:'2H 04:10',state:'live',fav:false,priority:2},
 {key:'3:1',league:'WBB',away:'SIU',home:'UNI',awayScore:0,homeScore:0,status:'SYNCING',broadcast:'ESPN+',syncDelaySec:15,syncing:true,state:'live'},
 mastersGame,
 {key:'8:101',league:'PGA',state:'final',status:'Final',tournament:'John Deere Classic',tier:'regular',round:4,leaders:[{name:'Hoge',score:'+1',thru:'F'},{name:'Spieth',score:'+1',thru:'F'}]},
 {key:'8:102',league:'PGA',state:'live',status:'SYNCING',broadcast:'ESPN+',syncDelaySec:12,syncing:true,tournament:'RBC Heritage',tier:'featured',leaders:[{name:'Schauffele',score:'-8',thru:'12'}]},
 {key:'8:103',league:'PGA',state:'pre',status:'TOMORROW',tournament:'AT&T Pebble Beach Pro-Am',tier:'featured',leaders:[]}
]
const requests=[]
const ota={otaVersion:'',otaBusy:false,remote:'Up to date'}
const json=(value,status=200)=>({status,contentType:'application/json',body:JSON.stringify(value)})
let profiles=['HomeNet','CabinNet'],currentNetwork='HomeNet'
const setupSource=fs.readFileSync(path.join(root,'include/WebPortal.h'),'utf8')
const setupHtml=Array.from(setupSource.matchAll(/R"rawliteral\(([\s\S]*?)\)rawliteral"/g),m=>m[1])[0]
async function fixture(req,res,url){
 const method=req.method||'GET'
 const chunks=[]
 for await(const chunk of req)chunks.push(chunk)
 const raw=Buffer.concat(chunks)
 let body
 try{body=raw.length?JSON.parse(raw.toString()):{}}catch{body={}}
 requests.push({path:url.pathname,method,body,headers:req.headers})
 let result
 if(url.pathname==='/api/settings'&&method==='GET')result=json(state)
 else if(url.pathname==='/api/settings'&&method==='POST'){Object.assign(state,body);result=json({ok:true,favs:state.favorites.length})}
 else if(url.pathname==='/api/state')result=json({fw:'1.6.2',hostname:'scoreboard',ip:'192.168.1.41',rssi:-50,apMode:false,target:'hub75',uptimeSec:120,ready:true,mode:'LIVE ESPN',games:games.length,fetch:'ok',...ota,activeKey:mastersGame.key,pinnedKey:'',fetchAgeSec:3,heap:70000,minHeap:45000,maxAlloc:25000})
 else if(url.pathname==='/api/games')result=json(games)
 else if(url.pathname==='/api/frame')result={status:200,contentType:'application/octet-stream',body:golfFrame?fs.readFileSync(golfFrame):Buffer.alloc(4096)}
 else if(url.pathname==='/api/rotation/next'||url.pathname==='/api/pin')result=json({ok:true})
 else if(url.pathname==='/api/wifi/setup')result=json({ok:true})
 else if(url.pathname==='/api/wifi/profiles'&&method==='POST')result=json({networks:profiles,current:currentNetwork})
 else if(url.pathname==='/api/wifi/scan')result=json({networks:['HomeNet','CabinNet','Guest']})
 else if(url.pathname==='/api/wifi/save'&&method==='POST'){
  const ssid=body.ssid
  if(!ssid)result=json({ok:false,err:'SSID required'},400)
  else {if(!profiles.includes(ssid))profiles.push(ssid);currentNetwork=ssid;result=json({ok:true})}
 }
 else if(url.pathname==='/api/wifi/forget'&&method==='POST'){
  profiles=profiles.filter(x=>x!==body.ssid);result=json({ok:true})
 }
 else if(url.pathname==='/api/ota/check'){
  Object.assign(ota,{otaBusy:true,remote:'Checking for updates…'})
  result=json({ok:true},202)
 }
 else if(url.pathname==='/api/ota/install'){
  Object.assign(ota,{otaBusy:true,remote:'Preparing installation…'})
  result=json({ok:true},202)
 }
 else result=json({err:'fixture route not found'},404)
 res.writeHead(result.status,{'Content-Type':result.contentType||'application/json','Cache-Control':'no-store'})
 res.end(result.body)
}
function assertNoSecrets(body){assert(!JSON.stringify(body).match(/password|ssid|credentials/i),'settings save leaked WiFi credentials')}
async function main(){
 execFileSync('python',['tools/portal_assets.py','--output',html],{cwd:root,stdio:'inherit'})
 assert(fs.existsSync(html),'portal build output missing')
 const dashboard=fs.readFileSync(html)
 const server=http.createServer((req,res)=>{
  const url=new URL(req.url,'http://127.0.0.1')
  if(url.pathname.startsWith('/api/'))return fixture(req,res,url).catch(e=>{res.writeHead(500);res.end(String(e))})
  if(url.pathname==='/setup'){res.writeHead(200,{'Content-Type':'text/html'});return res.end(setupHtml)}
  res.writeHead(200,{'Content-Type':'text/html'});res.end(dashboard)
 })
 await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve))
 const origin='http://127.0.0.1:'+server.address().port
 const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined,headless:true})
 try{
  const p=await browser.newPage({viewport:{width:390,height:844},isMobile:true,hasTouch:true})
  p.setDefaultTimeout(5000)
  const errors=[]
  p.on('pageerror',e=>errors.push(e))
  await p.route('https://raw.githubusercontent.com/**',route=>route.fulfill({status:200,contentType:'application/json',body:JSON.stringify(teams)}))
  await p.goto(origin+'/')
  await p.waitForFunction(()=>!document.querySelector('main')?.inert)
  const click=async selector=>{await p.locator(selector).first().click()}
  async function capture(name,fullPage=true){if(!process.env.SYNC_SCREENSHOTS)return;await p.evaluate(()=>document.fonts.ready.then(()=>new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)))));await p.screenshot({path:path.join(process.env.SYNC_SCREENSHOTS,name+'.png'),fullPage})}
  const settingsCalls=()=>requests.filter(x=>x.path==='/api/settings')
  await p.waitForFunction(()=>gamesAt&&frameAt)
  await capture('portal-home-mobile')
  assert.equal(await p.locator('#artwork,#scoreView,#matrixView,.views').count(),0)
  assert(await p.isVisible('#screen'))
  assert.match(await p.getAttribute('#screen','aria-label'),/Masters Tournament.*Scheffler -14 through 15.*Hovland -12 finished/)
  assert.match(await p.evaluate(()=>boardLabel(games[0])),/BUF 17 KC 21/)
  assert.equal(await p.evaluate(()=>boardLabel(games.find(g=>g.key==='8:102'))),'RBC Heritage, Syncing')
  const pixels=await p.evaluate(()=>{
    const bytes=new ArrayBuffer(4096),v=new DataView(bytes)
    v.setUint16(0,0xf800);v.setUint16(128,0x07e0);v.setUint16(4094,0x001f)
    drawFrame(bytes)
    const c=document.querySelector('#screen').getContext('2d')
    return [[0,0],[0,1],[63,31],[1,0]].map(([x,y])=>[...c.getImageData(12*x+6,12*y+6,1,1).data].slice(0,3))
  })
  pixels.slice(0,3).forEach((rgb,i)=>assert.equal(rgb.indexOf(Math.max(...rgb)),i))
  assert(Math.max(...pixels[3])<70)
  await p.waitForFunction(()=>document.querySelector('#screen').getContext('2d').getImageData(6,6,1,1).data[0]<70)
  const stripe=await p.evaluate(()=>{
    const bytes=new ArrayBuffer(4096),v=new DataView(bytes)
    const set=(x,y,color)=>v.setUint16(2*(64*y+x),color)
    set(2,1,0x2945);set(3,11,0x2945) // #282828 on each team row
    set(2,2,0x2124) // #242424 during the fade, decoded as (32,36,32)
    set(6,1,0x4208) // previous charcoal with the standard lens
    set(3,1,0xffc0);set(7,1,0xffc0) // gold immediately after black and outside the stripe
    drawFrame(bytes)
    const c=document.querySelector('#screen').getContext('2d')
    const light=(x,y)=>c.getImageData(x*12,y*12,12,12).data.reduce((sum,v,i)=>i%4===3?sum:sum+v,0)
    return {away:light(2,1),home:light(3,11),fading:light(2,2),off:light(4,1),
      charcoal:light(6,1),gold:light(3,1),reference:light(7,1)}
  })
  assert.equal(stripe.away,stripe.home)
  assert(stripe.off<stripe.fading&&stripe.fading<stripe.away,'black stripe should brighten smoothly from off')
  assert(stripe.away-stripe.off<(stripe.charcoal-stripe.off)/2,'white highlights wash out team black')
  assert.equal(stripe.gold,stripe.reference,'black stripe dimming must not affect the next LED')
  assert.equal(settingsCalls()[0].method,'GET','load existing board settings')
  assert.equal(requests.some(x=>x.path==='/api/frame'),true,'load LED preview')
  assert.equal(requests.some(x=>x.path==='/api/games'),true,'load live game queue')
  for(const id of ['brightness','rotationSec','maxGames','dim','quiet','tz','collegeScope','hostname','autoRemoteSync'])assert(await p.locator('#'+id).count(),'missing #'+id)
  assert.equal(await p.locator('#pairBtn').count(),0,'pairing button removed')
  await p.locator('#home a[href="#display"]').click()
  await p.waitForSelector('#display:visible')
  assert.equal(await p.locator('#display .back').innerText(),'Home','home shortcut shows Home back arrow')
  assert.equal(await p.locator('#display .back').getAttribute('href'),'#home')
  await p.locator('.bottom-nav a[href="#games"]').click()
  await p.waitForSelector('#games:visible')
  const waiting=p.locator('#queue .item').filter({hasText:'UNI'})
  const masters=p.locator('#queue .item').filter({hasText:'Masters Tournament'})
  assert.deepEqual(await masters.locator('tbody tr').evaluateAll(rows=>rows.map(r=>Array.from(r.cells,c=>c.textContent))),
   [['Scheffler','-14','15'],['McIlroy','-13','16'],['Hovland','-12','F']])
  assert.match(await masters.innerText(),/major/i,'major tier is visible')
  const syncingGolf=p.locator('#queue .item').filter({hasText:'RBC Heritage'})
  assert.match(await syncingGolf.innerText(),/SYNCING/i,'golf syncing state is explicit')
  assert.doesNotMatch(await syncingGolf.innerText(),/Schauffele|-8/,'delayed standings remain private')
  assert.match(await p.locator('#queue').innerText(),/AT&T Pebble Beach Pro-Am/,'pre-tournament event is shown')
  assert.match(await p.evaluate(()=>golfCard({leaders:[{name:'<b>Name</b>',score:'E',thru:'-'}],tournament:'Open',tier:'regular'})),/&lt;b&gt;Name&lt;\/b&gt;/)
  assert.equal(await p.getAttribute('#screenMini','aria-label'),await p.getAttribute('#screen','aria-label'),'active and mini board expose the golf leaderboard')
  await capture('portal-games-mobile')
  await masters.evaluate(el=>el.scrollIntoView({block:'center'}))
  await capture('portal-games-mobile-end',false)
  const golfPin=masters.locator('button[data-pin]')
  assert.equal(await golfPin.getAttribute('aria-label'),'Pin Masters Tournament')
  const golfPinResponse=p.waitForResponse(r=>r.url().endsWith('/api/pin')&&r.request().method()==='POST')
  await golfPin.click();await golfPinResponse
  assert.equal(requests.filter(x=>x.path==='/api/pin').at(-1).body.key,mastersGame.key,'PGA event can be pinned through the existing route')
  await p.locator('input[name=\"gfilter\"][value=\"final\"]').evaluate(el=>{el.checked=true;el.dispatchEvent(new Event('input',{bubbles:true}))})
  assert.match(await p.locator('#queue').innerText(),/John Deere Classic/,'final golf events respect game filters')
  assert.deepEqual(await p.locator('#queue .golf-table .game-score').allTextContents(),['+1','+1'])
  await p.locator('input[name=\"gfilter\"][value=\"all\"]').evaluate(el=>{el.checked=true;el.dispatchEvent(new Event('input',{bubbles:true}))})
  assert.match(await waiting.innerText(),/SYNCING · ESPN\+ · 15s delay/i)
  assert.deepEqual(await waiting.locator('.game-score').allTextContents(),['',''])
  await p.goBack()
  await p.waitForSelector('#display:visible')
  assert.equal(await p.locator('#display .back').innerText(),'Home','back arrow stays Home after browser back from Games')
  await p.reload();await p.waitForFunction(()=>!document.querySelector('main')?.inert)
  await p.waitForSelector('#display:visible')
  assert.equal(await p.locator('#display .back').innerText(),'Home','back arrow stays Home after reload')
  await p.locator('#display .back').click()
  await p.waitForSelector('#home:visible')
  await p.locator('#home a[href="#schedule"]').click()
  await p.waitForSelector('#schedule:visible')
  await p.locator('#schedule a[href="#display"]').click()
  await p.waitForSelector('#display:visible')
  await p.locator('#display .back').click()
  await p.waitForSelector('#home:visible')
  await p.locator('.bottom-nav a[href="#settings"]').click()
  await p.waitForSelector('#settings:visible')
  await p.locator('#settings a[href="#leagues"]').click()
  await p.waitForSelector('#leagues:visible')
  assert.match(await p.locator('#leagues').innerText(),/CFB/,'college football label uses CFB')
  const priority=p.locator('#gamePriority')
  await priority.locator('summary').press('Enter')
  assert.equal(await priority.locator('input:checked').count(),9,'legacy settings retain league highlights')
  assert.equal(await p.isChecked('#shareNfl'),false,'sharing favorite time is opt-in')
  await p.locator('#shareNfl').press('Space')
  await p.locator('#boost_wcbb').uncheck()
  assert.match(await p.innerText('#pendingMeta'),/Game priority/)
  for(const width of [320,375,390,859,860,1040]){
    await p.setViewportSize({width,height:844})
    assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'priority overflow at '+width)
    assert(await priority.locator('label').evaluateAll(rows=>rows.every(r=>r.offsetHeight>=46)))
  }
  await p.setViewportSize({width:390,height:844})
  await click('#undo')
  assert.equal(await p.isChecked('#shareNfl'),false)
  assert.equal(await p.isChecked('#boost_wcbb'),true)
  await p.locator('#shareNfl').check()
  await p.locator('#boost_wcbb').uncheck()
  await p.route('**/api/settings',r=>r.fulfill(json({ok:false,err:'Save failed'},500)),{times:1})
  await click('#save')
  await p.getByText('Save failed',{exact:true}).waitFor()
  assert(await p.isVisible('#pending')&&!(await p.isChecked('#boost_wcbb')),'failed save retains priority edits')
  assert.equal(state.gamePriority,undefined)
  await priority.locator('summary').click()
  assert.equal(await p.locator('#lg_pga').isChecked(),false,'PGA Tour is initially disabled when loading legacy settings')
  assert(!await p.isVisible('#pgaPriority'))
  assert.equal(await p.locator('#fl option[value=pga]').count(),0,'PGA is not offered in team search filters')
  assert.equal(await p.locator('#ml option[value=pga]').count(),0,'PGA is not offered for manual team IDs')
  await p.locator('#lg_pga').check()
  assert.match(await p.locator('#pgaPriority').innerText(),/majors.*The Players.*Signature Events.*FedExCup Playoffs.*normally/i)
  await p.locator('#leagues [data-move="8"][data-dir="-1"]').click()
  const pgaSaved=p.waitForResponse(r=>r.url().endsWith('/api/settings')&&r.request().method()==='POST')
  await click('#save');await pgaSaved
  assert.equal(state.leagues.pga,true,'PGA enabled state is persisted')
  assert.equal(state.leagueOrder[7],'pga','PGA league order is persisted')
  assert.equal(state.gamePriority.shareNfl,true)
  assert.equal(state.gamePriority.boost.wcbb,false)
  assert.equal(state.gamePriority.boost.cbb,true)
  assert.equal(state.leagues.wcbb,true,'coverage is independent of priority')
  assert.equal(Object.keys(state.gamePriority.boost).length,9)
  await p.reload();await p.waitForFunction(()=>!document.querySelector('main')?.inert)
  assert.equal(await p.isChecked('#boost_wcbb'),false)
  assert.equal(await p.isChecked('#shareNfl'),true)
  assert.equal(await p.locator('#lg_pga').isChecked(),true,'PGA toggle reloads from saved settings')
  assert.equal((await p.locator('#leagues .league label').nth(7).innerText()).toLowerCase(),'8. pga tour','PGA order reloads from saved settings')
  await p.locator('#lg_pga').evaluate(el=>el.scrollIntoView({block:'center'}))
  await capture('portal-leagues-mobile',false)
  for(const [key,tag] of [['cbb','MBB'],['wcbb','WBB']]){
    assert.equal(await p.getAttribute('#lg_'+key,'aria-label'),tag)
    for(const picker of ['fl','ml'])assert.equal(await p.textContent('#'+picker+' option[value="'+key+'"]'),tag)
  }
  assert.equal(await p.locator('#leagues .back').innerText(),'Settings','settings subpage shows Settings back arrow')
  await p.locator('#leagues .back').click()
  await p.waitForSelector('#settings:visible')
  // A slow connection must never expose an empty rule list and move the
  // editor's actions down the screen when the settings response arrives.
  const cold=await browser.newPage({viewport:{width:393,height:664},isMobile:true,hasTouch:true})
  let releaseSettings
  const gate=new Promise(resolve=>{releaseSettings=resolve})
  await cold.route('**/api/settings',async route=>{await gate;await route.continue()})
  await cold.goto(origin+'/#broadcast',{waitUntil:'domcontentloaded'})
  const visibleBeforeSettings=await cold.isVisible('#addSyncRule')
  releaseSettings()
  await cold.waitForSelector('#syncSeconds:visible')
  assert.equal(visibleBeforeSettings,false,'Add rule flashed above the missing rules while the board was connecting')
  await cold.close()
  const readsBeforeTaps=settingsCalls().length
  await p.locator('#settings a[href="#broadcast"]').tap()
  await p.waitForSelector('#broadcast:visible')
  await p.locator('#broadcast .back').tap()
  await p.waitForSelector('#settings:visible')
  await p.locator('#settings a[href="#broadcast"]').click()
  await p.waitForSelector('#broadcast:visible')
  assert.equal(settingsCalls().length,readsBeforeTaps,'switching tabs must reuse the loaded settings')
  const factoryRules=[['ESPN+','wcbb',15],['ESPN+','cbb',15],['ESPN+','*',10]]
  const ruleCount=()=>p.locator('#syncRules .sync-rule').count()
  assert.equal(await p.inputValue('input[name=syncMode]:checked'),'custom')
  assert.equal(await p.inputValue('#syncSeconds'),'20')
  assert.match(await p.textContent('#syncSecondsVal'),/20 sec/i)
  await capture('sync-default')
  await p.locator('input[name=syncMode][value=auto]').check()
  assert.equal(await ruleCount(),3,'missing broadcast settings load the three factory rules')
  await p.locator('#addSyncRule').click()
  assert.equal(await p.locator('#sport option[value=pga]').textContent(),'PGA Tour','broadcast rules can target PGA Tour')
  assert.equal(await p.locator('#station option[value=GOLF]').textContent(),'Golf Channel')
  await p.locator('#cancel').click()
  const ruleText=()=>p.locator('#syncRules .sync-rule .sync-name').allTextContents()
  const expectedNames=['Women’s college basketball','Men’s college basketball','All other sports']
  assert.deepEqual((await ruleText()).map(t=>t.replace(/\s+/g,' ').trim()),expectedNames.map(n=>'ESPN+ '+n))
  await capture('sync-mobile')
  assert.equal(await p.locator('#syncRules .sync-rule [data-step="1"]').count(),3)
  assert.equal(await p.locator('#syncRules .sync-rule [data-step="-1"]').count(),3)
  assert.equal(await p.locator('#syncRules .sync-rule [data-edit-rule]').count(),3)
  for(const [i,seconds] of [15,15,10].entries())assert.match(await p.locator('#syncRules .sync-rule').nth(i).innerText(),new RegExp('(?:^|\\D)'+seconds+'(?:\\D|$)'),'factory rule seconds are visible')
  await click('#syncRules [data-step="1"]')
  assert.match(await p.locator('#syncRules .sync-rule').first().innerText(),/16/)
  await click('#undo')
  assert.equal(await p.isVisible('#pending'),false)
  assert.equal(await p.inputValue('input[name=syncMode]:checked'),'custom')
  await p.locator('input[name=syncMode][value=auto]').check()
  await p.locator('#syncRules .sync-rule').first().locator('[data-edit-rule]').click()
  await p.waitForSelector('#ruleSeconds:visible')
  await capture('sync-edit')
  await p.locator('#ruleSeconds').evaluate(el=>{el.value='17';el.dispatchEvent(new Event('input',{bubbles:true}))})
  await p.locator('#ok').click()
  assert.match(await p.locator('#syncRules .sync-rule').first().innerText(),/17/,'edited seconds are shown in the rule row')
  await p.locator('#addSyncRule').click()
  await p.waitForSelector('#station:visible')
  await click('#ok')
  assert.match(await p.innerText('#err'),/Choose a station/)
  await p.selectOption('#station','ESPN+')
  await click('#ok')
  assert.match(await p.innerText('#err'),/already exists/)
  await p.selectOption('#station','FOX')
  await p.selectOption('#sport','cfb')
  await p.locator('#ruleSeconds').evaluate(el=>{el.value='8';el.dispatchEvent(new Event('input',{bubbles:true}))})
  await p.locator('#ok').click()
  assert.equal(await ruleCount(),4,'adding a broadcast rule appends a row')
  assert.match(await p.locator('#syncRules').innerText(),/FOX[\s\S]*College football[\s\S]*8/i)
  await p.locator('#syncRules .sync-rule').filter({hasText:'FOX'}).locator('[data-edit-rule]').click()
  await p.waitForSelector('#deleteSyncRule:visible')
  await p.locator('#cancel').click()
  assert.equal(await ruleCount(),4,'cancel keeps an existing rule')
  await p.locator('#syncRules .sync-rule').filter({hasText:'FOX'}).locator('[data-edit-rule]').click()
  await p.locator('#deleteSyncRule').click()
  assert.equal(await ruleCount(),3,'editing dialog can delete an existing rule')
  await p.locator('#addSyncRule').click()
  await p.selectOption('#station','FOX')
  await p.selectOption('#sport','cfb')
  await p.locator('#ruleSeconds').evaluate(el=>{el.value='8';el.dispatchEvent(new Event('input',{bubbles:true}))})
  await p.locator('#ok').click()
  const syncSaved=p.waitForResponse(r=>r.url().endsWith('/api/settings')&&r.request().method()==='POST')
  await click('#save');await syncSaved
  assert.deepEqual(state.broadcastSync,{mode:'auto',seconds:20,rules:[['ESPN+','wcbb',17],['ESPN+','cbb',15],['ESPN+','*',10],['FOX','cfb',8]]})
  await p.waitForSelector('#pending',{state:'hidden'})
  await p.reload();await p.waitForFunction(()=>!document.querySelector('main')?.inert)
  await p.waitForSelector('#broadcast:visible')
  assert.equal(await ruleCount(),4,'saved broadcast rules load after reload')
  assert.match(await p.locator('#syncRules').innerText(),/FOX/)
  for(const mode of ['custom','off','auto']){
   await p.locator('input[name="syncMode"][value="'+mode+'"]').check()
   assert.equal(await p.locator('#syncRules').isVisible(),mode==='auto','Auto rule editor visibility follows mode')
   assert.equal(await p.locator('#syncSeconds').isVisible(),mode==='custom','custom seconds editor visibility follows mode')
   if(mode==='custom'){
    await click('#syncSecondsMore')
    assert.equal(await p.inputValue('#syncSeconds'),'21')
    assert.match(await p.textContent('#syncSecondsVal'),/21 sec/i)
   }
   const sent=p.waitForResponse(r=>r.url().endsWith('/api/settings')&&r.request().method()==='POST')
   await click('#save');await sent
   await p.waitForSelector('#pending',{state:'hidden'})
   assert.equal(state.broadcastSync.mode,mode)
   assert.equal(state.broadcastSync.seconds,21)
   await p.reload()
   await p.waitForFunction(()=>!document.querySelector('main')?.inert)
   assert.equal(await p.inputValue('input[name=syncMode]:checked'),mode)
   assert.equal(await p.inputValue('#syncSeconds'),'21')
  }
  assert.equal(await ruleCount(),4,'mode switches preserve configured rules')
  await p.locator('#resetSync').click()
  assert.equal(await ruleCount(),3,'reset restores factory rules without a dialog')
  assert.deepEqual((await ruleText()).map(t=>t.replace(/\s+/g,' ').trim()),expectedNames.map(n=>'ESPN+ '+n))
  assert.equal(await p.inputValue('input[name=syncMode]:checked'),'custom')
  assert.equal(await p.inputValue('#syncSeconds'),'20')
  for(const width of [320,360,390,430,768,859,860,1280]){
   await p.setViewportSize({width,height:844})
   if([320,390,859,860,1280].includes(width))await capture('sync-'+width)
   assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'broadcast overflow at '+width+'px')
  }
  await p.setViewportSize({width:390,height:844})
  const syncResetSaved=p.waitForResponse(r=>r.url().endsWith('/api/settings')&&r.request().method()==='POST')
  await click('#save');await syncResetSaved
  assert.deepEqual(state.broadcastSync,{mode:'custom',seconds:20,rules:factoryRules})
  await p.locator('.bottom-nav a[href="#home"]').click()
  const brightness=p.locator('#brightness')
  const before=Number(await brightness.inputValue())
  await brightness.evaluate(el=>{el.value=String(+el.value+11);el.dispatchEvent(new Event('input',{bubbles:true}))})
  assert(await p.locator('#save').isEnabled(),'dirty settings should enable Save')
  const settingsSaved=p.waitForResponse(r=>r.url().endsWith('/api/settings')&&r.request().method()==='POST')
  await click('#save')
  await settingsSaved
  assert.equal(await p.locator('#code').count(),0,'saving settings does not ask for a pairing code')
  assert.equal(state.brightness,before+11)
  assertNoSecrets(settingsCalls().at(-1).body)
  await p.waitForSelector('#pending',{state:'hidden'})
  assert.equal(await p.innerText('#notice'),'Saved')
  await p.reload();await p.waitForFunction(()=>!document.querySelector('main')?.inert)
  await p.waitForFunction(()=>gamesAt&&frameAt)
  assert.equal(await p.locator('#brightness').inputValue(),String(before+11),'saved settings load back')
  await p.locator('.bottom-nav a[href="#favorites"]').click()
  await p.locator('#fq').fill('Bears')
  await p.waitForSelector('[data-add="nfl:3"]')
  const add=p.locator('[data-add="nfl:3"],button[aria-label*="Chicago Bears"]')
  await add.first().click()
  const favSaved=p.waitForResponse(r=>r.url().endsWith('/api/settings')&&r.request().method()==='POST')
  await click('#save')
  await favSaved
  await p.waitForSelector('#pending',{state:'hidden'})
  assert.equal(state.favorites.length,2)
  await p.locator('.bottom-nav a[href="#home"]').click()
  async function action(selector,path) {
    const response=p.waitForResponse(r=>r.url().endsWith('/api/'+path)&&r.request().method()==='POST')
    await click(selector)
    await response
    await p.waitForFunction(()=>!writing)
  }
  await action('#next','rotation/next')
  await action('#keep','pin')

  await p.locator('.bottom-nav a[href="#settings"]').click()
  await p.locator('#settings a[href="#wifi"]').click()
  await click('#setup')
  await action('#ok','wifi/setup')
  if(await p.locator('#known').count()){
   await click('#known')
   await p.waitForFunction(()=>document.querySelector('#profiles')?.innerText.includes('HomeNet'))
   assert.match(await p.locator('#profiles').innerText(),/CabinNet/,'all remembered networks are listed')
   assert(requests.filter(x=>x.path==='/api/wifi/profiles').every(x=>x.method==='POST'))
   await p.locator('#profiles button[data-forget="1"]').click()
   await click('#ok')
   await p.waitForFunction(()=>!document.querySelector('#profiles')?.innerText.includes('CabinNet'))
   assert(profiles.includes('HomeNet')&&!profiles.includes('CabinNet'))
  }
  await p.locator('.bottom-nav a[href="#settings"]').click()
  await p.locator('#settings a[href="#updates"]').click()
  assert(await p.locator('#install').isHidden())
  await p.waitForFunction(()=>!writing)
  await p.evaluate(()=>{write(()=>new Promise(resolve=>{window.finishSave=resolve}))})
  assert(await p.locator('#check').isDisabled())
  await p.evaluate(()=>window.finishSave())
  await p.waitForFunction(()=>!writing)
  await action('#check','ota/check')
  await p.waitForFunction(()=>$('check').disabled)
  assert.match(await p.locator('#updateStatus').innerText(),/Checking/)
  Object.assign(ota,{otaBusy:false,otaVersion:'1.6.11',remote:'Automatic installation will wait until live play ends.'})
  await p.waitForSelector('#install:visible')
  assert.match(await p.locator('#updateStatus').innerText(),/1\.6\.11.*live play/)
  await click('#install')
  assert.match(await p.locator('#modal').innerText(),/restart.*live game/)
  await click('#cancel')
  assert(!requests.some(r=>r.path==='/api/ota/install'))
  await click('#install')
  await action('#ok','ota/install')
  assert.deepEqual(requests.filter(r=>r.path==='/api/ota/install').map(r=>r.body),[{version:'1.6.11'}])
  assert(await p.locator('#install').isDisabled())
  Object.assign(ota,{otaBusy:false,remote:'Update failed. Try again.'})
  await p.waitForFunction(()=>!$('install').disabled && $('updateStatus').innerText.includes('failed'))
  await capture('updates-retry')
  for(const width of [320,360,375,390,430,768,859,860,1040,1280]){
   await p.setViewportSize({width,height:844})
   for(const key of ['home','games','favorites','settings','leagues','broadcast','display','wifi','updates','schedule']){
    await p.evaluate(k=>location.hash=k,key)
    await p.waitForSelector('#'+key+':visible')
    assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),key+' overflow at '+width+'px')
    if(key==='games'){
     assert(await masters.locator('td').evaluateAll(cells=>cells.every(c=>c.scrollWidth<=c.clientWidth)),'golf column overflow at '+width)
     if(process.env.SYNC_SCREENSHOTS&&[320,375,859,860,1040,1280].includes(width)){
      await masters.evaluate(el=>el.scrollIntoView({block:'center'}))
      await capture('portal-games-'+width,false)
     }
    }
   }
  }
  assert.equal(errors.length,0,errors.map(e=>e.message).join('\n'))

  const setup=await browser.newPage({viewport:{width:390,height:844}})
  await setup.goto(origin+'/setup')
  await setup.waitForFunction(()=>document.querySelector('#ssid option')?.textContent==='HomeNet')
  await setup.selectOption('#ssid','Guest')
  await setup.fill('#pass','correct horse battery staple')
  await setup.click('#go')
  await setup.waitForFunction(()=>document.querySelector('#wf')?.textContent.includes('Saved!'))
  const wifiSave=requests.filter(x=>x.path==='/api/wifi/save').at(-1)
  assert.equal(wifiSave.body.ssid,'Guest')
  assert.equal(wifiSave.body.pass,'correct horse battery staple')
  assert(profiles.includes('HomeNet')&&!profiles.includes('CabinNet')&&profiles.includes('Guest'),'joining a new network preserves remembered networks')
  assert(!JSON.stringify(settingsCalls().map(x=>x.body)).match(/correct horse battery staple|HomeNet|CabinNet/),'dashboard settings must not expose WiFi credentials or profiles')
  const demoPath=path.join(dir,'broadcast-demo.html')
  execFileSync('python',['tools/portal_assets.py','--broadcast-demo','--output',demoPath],{cwd:root})
  const demo=await browser.newPage({viewport:{width:390,height:844}})
  demo.on('pageerror',e=>errors.push(e))
  const network=[]
  demo.on('request',req=>{if(/^https?:/.test(req.url()))network.push(req.url())})
  await demo.goto(require('node:url').pathToFileURL(demoPath).href)
  if(process.env.SYNC_SCREENSHOTS)await demo.screenshot({path:path.join(process.env.SYNC_SCREENSHOTS,'sync-demo.png')})
  assert.equal(await demo.inputValue('#syncSeconds'),'20')
  await demo.locator('input[name=syncMode][value=auto]').check()
  await demo.locator('#syncRules [data-step="1"]').first().click()
  await demo.click('#save')
  await demo.reload()
  assert.equal(await demo.locator('#syncRules output').first().textContent(),'16s')
  await demo.click('#resetSync')
  await demo.click('#undo')
  assert.equal(await demo.locator('#syncRules output').first().textContent(),'16s')
  assert.deepEqual(network,[],'standalone demo stays offline')
  await demo.close()
  const privileged=requests.filter(x=>['/api/settings','/api/pin','/api/rotation/next','/api/wifi/setup','/api/wifi/profiles','/api/wifi/forget','/api/ota/check','/api/ota/install'].includes(x.path)&&x.method==='POST')
  assert(privileged.length>=7,'fixture exercises all write routes')
  assert.equal(requests.some(x=>x.path==='/api/pair'),false,'no pairing requests are made')
  assert.equal(errors.length,0,errors.map(e=>e.message).join('\n'))
  await setup.close()
  console.log('Portal browser checks passed')
 }finally{await browser.close();await new Promise(resolve=>server.close(resolve))}
}
main().catch(err=>{console.error(err);process.exitCode=1}).finally(()=>{try{fs.rmSync(dir,{recursive:true,force:true})}catch{}})
