// Local settings sandbox. The production portal uses board.js instead.
const games=[]
const demoKey='sports-scoreboard.broadcast-demo.v1'
let saved='',initial=defaultBroadcast()
try{initial=JSON.parse(localStorage.getItem(demoKey))||initial}catch{}
document.title='Broadcast sync · Game Time demo'
document.querySelectorAll('nav,section:not(#broadcast),.back').forEach(el=>el.hidden=true)
document.querySelector('.brand').removeAttribute('href')
$('boardName').textContent='Local demo'
document.body.style.setProperty('--foot','108px')
$('broadcast').insertAdjacentHTML('beforeend','<p>Demo changes stay in this browser. Your board is unchanged.</p>')
fillBroadcast(initial)
sync()
saved=snapshot()
edit()
document.querySelector('main').inert=false
$('save').onclick=()=>{
  let message='Saved in this browser'
  try{localStorage.setItem(demoKey,JSON.stringify(broadcastSnapshot()))}
  catch{message='Saved for this session'}
  saved=snapshot()
  edit()
  toast(message)
}
