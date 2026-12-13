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
const games=[
 {key:'0:12',league:'NFL',away:'BUF',home:'KC',awayScore:17,homeScore:21,awayColor:'#005bbb',homeColor:'#e31837',status:'4Q 02:10',state:'live',fav:true,priority:0},
 {key:'5:16',league:'MLB',away:'STL',home:'CHC',awayScore:2,homeScore:3,awayColor:'#be0a14',homeColor:'#0e3386',status:'TOP 6',state:'live',fav:false,priority:1},
 {key:'1:66',league:'CFB',away:'KU',home:'ISU',awayScore:21,homeScore:28,awayColor:'#0051ba',homeColor:'#ae192d',status:'2H 04:10',state:'live',fav:false,priority:2}
]
const requests=[]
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
 else if(url.pathname==='/api/state')result=json({fw:'1.6.2',hostname:'scoreboard',ip:'192.168.1.41',rssi:-50,apMode:false,target:'hub75',uptimeSec:120,ready:true,mode:'LIVE ESPN',games:3,fetch:'ok',remote:'up to date',activeKey:'0:12',pinnedKey:'',fetchAgeSec:3,heap:70000,minHeap:45000,maxAlloc:25000})
 else if(url.pathname==='/api/games')result=json(games)
 else if(url.pathname==='/api/frame')result={status:200,contentType:'application/octet-stream',body:Buffer.alloc(4096)}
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
 else if(url.pathname==='/api/ota/check')result=json({ok:true})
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
  const settingsCalls=()=>requests.filter(x=>x.path==='/api/settings')
  await p.waitForFunction(()=>gamesAt&&frameAt)
  assert.equal(await p.locator('#artwork,#scoreView,#matrixView,.views').count(),0)
  assert(await p.isVisible('#screen'))
  assert.match(await p.getAttribute('#screen','aria-label'),/BUF 17 KC 21/)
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
  for(const [key,tag] of [['cbb','MBB'],['wcbb','WBB']]){
    assert.equal(await p.getAttribute('#lg_'+key,'aria-label'),tag)
    for(const picker of ['fl','ml'])assert.equal(await p.textContent('#'+picker+' option[value="'+key+'"]'),tag)
  }
  assert.equal(await p.locator('#leagues .back').innerText(),'Settings','settings subpage shows Settings back arrow')
  await p.locator('#leagues .back').click()
  await p.waitForSelector('#settings:visible')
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
  await action('#check','ota/check')
  for(const width of [320,360,390,430,768,1280]){
   await p.setViewportSize({width,height:844})
   for(const key of ['home','games','favorites','settings','leagues','display','wifi','updates','schedule']){
    await p.evaluate(k=>location.hash=k,key)
    await p.waitForSelector('#'+key+':visible')
    assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),key+' overflow at '+width+'px')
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
  const privileged=requests.filter(x=>['/api/settings','/api/pin','/api/rotation/next','/api/wifi/setup','/api/wifi/profiles','/api/wifi/forget','/api/ota/check'].includes(x.path)&&x.method==='POST')
  assert(privileged.length>=7,'fixture exercises all write routes')
  assert.equal(requests.some(x=>x.path==='/api/pair'),false,'no pairing requests are made')
  assert.equal(errors.length,0,errors.map(e=>e.message).join('\n'))
  await setup.close()
  console.log('Portal browser checks passed')
 }finally{await browser.close();await new Promise(resolve=>server.close(resolve))}
}
main().catch(err=>{console.error(err);process.exitCode=1}).finally(()=>{try{fs.rmSync(dir,{recursive:true,force:true})}catch{}})
