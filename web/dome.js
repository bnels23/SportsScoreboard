const matrixGlyphs={
  A:'0e11111f111111',B:'1e11111e11111e',C:'0f10101010100f',D:'1e11111111111e',E:'1f10101e10101f',
  F:'1f10101e101010',G:'0f10101711110f',H:'1111111f111111',I:'1f04040404041f',J:'0702020212120c',
  K:'11121418141211',L:'1010101010101f',M:'111b1515111111',N:'11191915131311',O:'0e11111111110e',
  P:'1e11111e101010',Q:'0e11111115120d',R:'1e11111e141211',S:'0f10100e01011e',T:'1f040404040404',
  U:'1111111111110e',V:'111111110a0a04',W:'11111115151b11',X:'11110a040a1111',Y:'11110a04040404',
  Z:'1f01020408101f',
  0:'0e11131519110e',1:'040c040404040e',2:'0e11010204081f',3:'1e01010601011e',4:'02060a121f0202',
  5:'1f10101e01011e',6:'0e10101e11110e',7:'1f010204080808',8:'0e11110e11110e',9:'0e11110f01010e',
  ':':'00040400040400','-':'0000001f000000','.':'00000000000606','/':'01010204081010',' ':'00000000000000'
}


// A single high-resolution lens tile is reused for every diode of a given colour.
const lenses=new Map()
function surface(w,h){
  const c=document.createElement('canvas')
  c.width=w;c.height=h
  return c.getContext('2d')
}
function lens(color){
  if(lenses.has(color))return lenses.get(color)
  const ctx=surface(40,40),lit=!!color
  function circle(x,y,r,style){
    ctx.fillStyle=style;ctx.beginPath();ctx.arc(x,y,r,0,Math.PI*2);ctx.fill()
  }
  function shade(x,y,r,stops){
    const s=ctx.createRadialGradient(x,y,0,x,y,r)
    stops.forEach(([pos,col])=>s.addColorStop(pos,col))
    return s
  }
  circle(20,21,19,'#020305')
  circle(20,21,18,shade(20,32,30,[[0,'#526075'],[.48,'#242b34'],[1,'#010205']]))
  circle(20,19,16.6,lit?color:'#11161d')
  circle(20,19,16.6,shade(17,15,22,lit?[[0,'#ffffff52'],[.5,'#ffffff08'],[.68,'#16070820'],[.86,'#09010b8c'],[1,'#fff9']]:[[0,'#33415177'],[.47,'#20263166'],[.85,'#020308aa'],[1,'#000']]))
  if(lit){
    circle(20,20,16,shade(20,21,16,[[0,'#fff9dd99'],[.42,'#ffffff38'],[.87,'#fff0'],[1,'#ffffff4a']]))
  }
  ctx.save();ctx.translate(14.5,9.5);ctx.rotate(-.47);ctx.scale(1,.43)
  circle(0,0,7,lit?'#fffffff0':'#afc5df38')
  ctx.restore()
  circle(24,8.5,1.7,lit?'white':'#9dacbc44')
  if(lenses.size>256)lenses.clear()
  lenses.set(color,ctx.canvas)
  return ctx.canvas
}
function tile(color){
  const c=surface(40,40)
  c.fillStyle='#07090c';c.fillRect(0,0,40,40)
  c.globalAlpha=color?1:.54;c.drawImage(lens(color),0,0)
  return 'url('+c.canvas.toDataURL()+')'
}
const root=document.documentElement.style
root.setProperty('--off',tile(null))
root.setProperty('--amber',tile('#ffac19'))
root.setProperty('--ice',tile('#4ddaff'))
Object.assign(matrixGlyphs,{'%':'19190204081313','&':'0c12140815120d','+':'0004041f040400','!':'04040404040004','?':'0e110102040004',"'":'04040800000000'})
function word(ctx,str,x,y,color,pitch){
  for(const ch of str){
    const w=': .'.includes(ch)?3:5
    const code=matrixGlyphs[ch]||matrixGlyphs[' ']
    for(let j=0;j<7;j++)for(let i=0;i<w;i++){
      if(parseInt(code.slice(j*2,j*2+2),16)&16>>(i+(w===3)))ctx.drawImage(lens(color),(x+i)*pitch,(y+j)*pitch,pitch,pitch)
    }
    x+=w+1
  }
}
const fronts=new Map()
function face(text,color){
  const id=color+text
  if(fronts.has(id))return fronts.get(id)
  const width=[...text].reduce((a,c)=>a+(': .'.includes(c)?4:6),0)
  const c=surface(width*12,120)
  word(c,text,0,1.5,color,12)
  const out='url('+c.canvas.toDataURL()+')'
  if(fronts.size>80)fronts.clear()
  fronts.set(id,out)
  return out
}
// Keep native selectable HTML labels, including their accessible names.
function lightLabels(){
  for(const svg of document.querySelectorAll('svg[stroke="currentColor"]:not([data-optic])')){
    if(svg.closest('[hidden]')||!svg.getClientRects().length)continue
    const d=svg.querySelector('path')?.getAttribute('d')
    if(!d)continue
    const src=surface(96,96)
    src.scale(4,4);src.strokeStyle='white';src.lineCap='round';src.lineJoin='round';src.lineWidth=2.9
    src.stroke(new Path2D(d))
    const pix=src.getImageData(0,0,96,96).data
    let path=''
    for(let j=3;j<96;j+=6)for(let i=3;i<96;i+=6){
      if(pix[4*(j*96+i)+3]>80)path+='M'+(i/4-.68)+' '+j/4+'a.68 .68 0 1 0 1.36 0a.68 .68 0 1 0 -1.36 0'
    }
    svg.dataset.optic='1'
    svg.innerHTML='<path d="'+path+'" fill="currentColor" stroke="none"/>'
  }
  const nodes=document.querySelectorAll('.brand,h1,.actions button,.row>span,.quick>span,nav a,output,.team-name,.game-score,#heroStateTxt,#heroLeague,#miniLeague,#miniStateTxt,.league label,.toggle>span,.field label,button.sm,details summary')
  for(const node of nodes){
    if(node.closest("[hidden]")||!node.getClientRects().length)continue
    for(const child of [...node.childNodes]){
      if(child.nodeType!==3||!child.textContent.trim())continue
      const el=document.createElement('span')
      el.className='bulbs'
      child.replaceWith(el);el.append(child)
    }
    for(const el of node.querySelectorAll(':scope > .bulbs')){
      const text=el.textContent.trim().toUpperCase().replaceAll('’',"'")
      if([...text].some(c=>!matrixGlyphs[c]))continue
      if(el.getClientRects().length>1||el.offsetHeight>parseFloat(getComputedStyle(el).fontSize)*1.7){el.style.backgroundImage='none';delete el.dataset.lit;continue}
      const color=getComputedStyle(el).color
      const key=text+color
      if(el.dataset.lit===key)continue
      el.dataset.lit=key
      el.style.backgroundImage=face(text,color)
    }
  }
}
function meters(){
  document.querySelectorAll('.gauge').forEach((el,i)=>{
    const input=$(i?'rotationSec':'brightness')
    el.style.setProperty('--amount',Math.round(input.value/input.max*20)*5+'%')
  })
}
let scheduled=false
function updateLighting(){
  scheduled=false
  lightLabels()
}
const redraw=()=>{if(!scheduled){scheduled=true;requestAnimationFrame(updateLighting)}}
new MutationObserver(redraw).observe(document.body,{subtree:true,childList:true,attributes:true,attributeFilter:['hidden','aria-current','aria-pressed','open']})
window.addEventListener('resize',redraw)
document.fonts?.ready.then(redraw)
redraw()


// Decode the board's exact big-endian RGB565 image on the phone.
function drawFrame(buf){
  const d=new DataView(buf)
  if(d.byteLength!==4096)return
  frameAt=Date.now()
  const cv=$('screen'),ctx=cv.getContext('2d')
  ctx.fillStyle='#05070a'
  ctx.fillRect(0,0,cv.width,cv.height)
  for(let i=0;i<2048;i++){
    const v=d.getUint16(i*2),x=i%64,y=i>>6
    const r=(v>>11)*8,g=((v>>5)&63)*4,b=(v&31)*8
    const color=v?'rgb('+[r,g,b]+')':null
    // Full white reflections wash out the black stripe. Fade its lens toward
    // an unlit diode, leaving colored stripes and scoring pulses untouched.
    const secondary=(x===2||x===3)&&((y>=1&&y<=7)||(y>=11&&y<=17))
    // Green has one extra bit in RGB565. Compare at five bits during fades.
    const dim=secondary&&g>0&&g<96&&r===b&&r===(g&0xf8)
    if(dim){
      ctx.drawImage(lens(null),x*12,y*12,12,12)
      ctx.globalAlpha=g/96
    }
    ctx.drawImage(lens(color),x*12,y*12,12,12)
    if(dim)ctx.globalAlpha=1
  }
  if(!$('games').hidden)$('screenMini').getContext('2d').drawImage(cv,0,0)
}
