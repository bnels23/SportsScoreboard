// Execute the actual embedded scripts with a local DOM and HTTP fixture. No board required.
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync('include/WebPortal.h', 'utf8');
const pages = Array.from(source.matchAll(/R"rawliteral\(([\s\S]*?)\)rawliteral"/g), m => m[1]);
assert.equal(pages.length, 2);
function run(page) {
  const elements = new Map();
  for (const [,id] of page.matchAll(/\bid="([^"]+)"/g)) {
    elements.set(id, {value:'', style:{}, classList:{toggle(){}}, insertAdjacentHTML(){},
      append(){}, getContext(){return {fillRect(){},beginPath(){},arc(){},fill(){}}}});
  }
  const calls = [];
  const context = vm.createContext({
    document:{getElementById:id=>elements.get(id), createTextNode:t=>t,hidden:false},
    setTimeout(){}, clearTimeout(){}, setInterval(){}, AbortController, console,
    prompt:()=> '012345',confirm:()=>true,
    fetch:async (url,options={})=>{
      calls.push([url,options]);
      let data={ok:true};
      if(url==='/api/pair' && JSON.parse(options.body).code) data={token:'test-session'};
      if(url==='/api/settings'&&!options.method) data={leagues:{},favorites:[],hostname:'scoreboard',brightness:100,rotationSec:7,maxGames:30};
      if(url==='/api/games') data=[];
      return {status:200,ok:true,json:async()=>data,arrayBuffer:async()=>new ArrayBuffer(4096)};
    }
  });
  vm.runInContext(page.match(/<script>([\s\S]*?)<\/script>/)[1],context);
  return {context,elements,calls};
}
async function main(){
  const setup=run(pages[0]), dash=run(pages[1]);
  await new Promise(setImmediate);
  assert.equal(setup.calls[0][0],'/api/wifi/scan');
  assert.equal(dash.elements.get('saveBtn').disabled,false);
  assert(!dash.elements.has('pass'));
  await dash.context.nextGame();
  assert.deepEqual(dash.calls.slice(-3).map(c=>c[0]),['/api/pair','/api/pair','/api/rotation/next']);
  assert.equal(dash.calls.at(-1)[1].headers['X-Board-Session'],'test-session');
  await dash.context.togglePin('2:123');
  assert.equal(dash.calls.at(-1)[0],'/api/pin');
  assert.equal(dash.calls.filter(c=>c[0]==='/api/pair').length,2);
  for(let i=0;i<41;i++)dash.context.addFavEntry('nfl',String(i),'ABC');
  assert.equal(vm.runInContext('S.favorites.length',dash.context),40);
  await dash.context.save();
  assert.equal(dash.calls.at(-1)[0],'/api/settings');
  await dash.context.wifi();
  assert.equal(dash.calls.at(-1)[0],'/api/wifi/setup');
  assert(!dash.calls.some(c=>c[0]==='/api/wifi/save'));
  console.log('Portal setup, pairing, controls, settings and WiFi handoff passed');
}
main().catch(e=>{console.error(e);process.exitCode=1});
