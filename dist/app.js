import loadMujoco from './vendor/mujoco/mujoco.js';
import {Simulation} from './simulation.js';
import {createScene} from './scene.js';
import {palettes} from './colours.js';
import {personality} from './personality.js';
const $=id=>document.getElementById(id);
let sim,view,running=false,last=0,accumulator=0,lastMetric=0,speed=1;
async function get(path,type='json'){const r=await fetch(new URL(path,import.meta.url));if(!r.ok)throw Error(`Loading failed (${r.status}): ${path}`);return r[type]();}
function updateMetrics(){const m=sim.metrics;
 $('time').innerHTML=`${m.time.toFixed(1)} <small>s</small>`;$('distance').innerHTML=`${(100*m.distance).toFixed(1)} <small>cm</small>`;$('velocity').innerHTML=`${(100*m.speed).toFixed(1)} <small>cm/s</small>`;
 $('contact').textContent=m.contacts.every(Boolean)?'Both':m.contacts[0]?'Left':m.contacts[1]?'Right':'Airborne';
 $('foot-left').classList.toggle('contact',m.contacts[0]);$('foot-right').classList.toggle('contact',m.contacts[1]);
 $('roll').textContent=(m.roll*180/Math.PI).toFixed(1)+'°';$('pitch').textContent=(m.pitch*180/Math.PI).toFixed(1)+'°';
 $('roll-meter').style.left=(50+Math.max(-45,Math.min(45,m.roll*180/Math.PI*2)))+'%';$('pitch-meter').style.left=(50+Math.max(-45,Math.min(45,m.pitch*180/Math.PI*2)))+'%';
}
function playback(value){running=value;accumulator=0;last=0;
 $('state').textContent=sim.fallen?'Took a tumble · reset':value?(sim.settling?'Settling':sim.turn<0?'Turning left':sim.turn>0?'Turning right':sim.drive<0?'Walking backward':'Walking forward'):'Paused & ready';
 $('state').dataset.running=String(value);$('state').dataset.fallen=String(sim.fallen);
 for(const b of document.querySelectorAll('[data-drive]')){b.disabled=sim.fallen;const active=value&&Number(b.dataset.drive)===sim.drive&&Number(b.dataset.turn)===sim.turn;b.classList.toggle('active',active);b.setAttribute('aria-pressed',String(active));}
}
function frame(now){if(running){if(last)accumulator+=Math.min((now-last)/1000,.08)*speed;let steps=0;while(accumulator>=sim.dt&&steps<60&&!sim.fallen){sim.step();accumulator-=sim.dt;steps++;}if(sim.fallen)playback(false);}last=now;view.draw($('follow').checked);if(now-lastMetric>120){updateMetrics();lastMetric=now;}requestAnimationFrame(frame);}
function selectGroup(selector,button){for(const b of document.querySelectorAll(selector)){b.classList.toggle('selected',b===button);b.setAttribute('aria-pressed',String(b===button));}}
export async function boot(){
 const [mj,files,gaits,xml]=await Promise.all([loadMujoco(),get('./assets/files.json'),get('./assets/gaits.json'),get('./assets/robot.xml','text')]);
 mj.FS.mkdir('/robot');mj.FS.mkdir('/robot/meshes');$('load-detail').textContent='Assembling the little machine…';
 await Promise.all(files.map(async f=>mj.FS.writeFile('/robot/'+f,new Uint8Array(await get('./assets/'+f,'arrayBuffer')))));mj.FS.writeFile('/robot/robot.xml',xml);
 const model=mj.MjModel.from_xml_path('/robot/robot.xml');sim=new Simulation(mj,model,gaits);view=await createScene($('viewport'),model,sim.data);
 $('controls').disabled=false;$('playback-controls').disabled=false;$('loading').hidden=true;
 for(const b of document.querySelectorAll('[data-palette]'))b.addEventListener('click',()=>{view.setPalette(b.dataset.palette);$('palette-label').textContent=palettes[b.dataset.palette].name;selectGroup('[data-palette]',b);saveDesign();});
 for(const b of document.querySelectorAll('[data-edition]'))b.addEventListener('click',()=>{view.setEdition(b.dataset.edition);$('model-name').textContent=b.dataset.edition==='radio'?'Radio / 02':'Radio / 02 · Minimal';selectGroup('[data-edition]',b);saveDesign();});
 for(const b of document.querySelectorAll('[data-mood]'))b.addEventListener('click',()=>{view.setMood(b.dataset.mood);selectGroup('[data-mood]',b);saveDesign();});
 function setMischief(value,persist=true){
  const p=personality(value);view.setMischief(p.amount);$('mischief').value=p.amount;
  $('mischief').setAttribute('aria-valuetext',`${p.name}, ${p.amount}% evil`);
  $('personality-name').textContent=p.name;$('personality-line').textContent=p.line;
  $('personality-dial').style.setProperty('--dial-angle',p.angle+'deg');
  $('personality-dial').style.setProperty('--evil',p.evil);if(persist)saveDesign();
 }
 $('mischief').addEventListener('input',event=>setMischief(event.target.value));
 for(const b of document.querySelectorAll('[data-mischief]'))b.addEventListener('click',()=>setMischief(b.dataset.mischief));
 for(const b of document.querySelectorAll('[data-camera]'))b.addEventListener('click',()=>{view.setCamera(b.dataset.camera);selectGroup('[data-camera]',b);});
 for(const b of document.querySelectorAll('[data-speed]'))b.addEventListener('click',()=>{speed=Number(b.dataset.speed);selectGroup('[data-speed]',b);});
 for(const [id,fn] of [['mechanism',v=>view.setMechanism(v)],['grid',v=>view.setGrid(v)]])$(id).addEventListener('click',()=>{const value=$(id).getAttribute('aria-pressed')!=='true';$(id).setAttribute('aria-pressed',String(value));fn(value);});
 function saveDesign(){try{localStorage.setItem('lil-bot-design',JSON.stringify({...Object.fromEntries(['palette','edition','mood'].map(k=>[k,document.querySelector(`[data-${k}].selected`).dataset[k]])),mischief:personality($('mischief').value).amount}));}catch{}}
 setMischief(0,false);
 try{const saved=JSON.parse(localStorage.getItem('lil-bot-design')||'null');if(saved&&typeof saved==='object'){const buttons=['palette','edition','mood'].map(k=>[...document.querySelectorAll(`[data-${k}]`)].find(b=>b.dataset[k]===saved[k]));for(const b of buttons)b?.click();setMischief(saved.mischief??0);}}catch{}
 const keys=new Set();const steer=(drive,turn)=>{if(sim.fallen)return;sim.settling=false;sim.drive=drive;sim.turn=turn;playback(true);};
 for(const b of document.querySelectorAll('[data-drive]'))b.addEventListener('click',()=>steer(Number(b.dataset.drive),Number(b.dataset.turn)));
 $('pause').addEventListener('click',()=>{keys.clear();playback(false);});
 $('reset').addEventListener('click',()=>{keys.clear();sim.drive=1;sim.turn=0;sim.reset();playback(false);updateMetrics();view.setCamera('three');selectGroup('[data-camera]',document.querySelector('[data-camera="three"]'));});
 const bindings={KeyW:'up',ArrowUp:'up',KeyS:'down',ArrowDown:'down',KeyA:'left',ArrowLeft:'left',KeyD:'right',ArrowRight:'right'};
 const keyboard=()=>{if(!keys.size){if(!sim.fallen){sim.settling=true;sim.settleBlend=0;sim.drive=1;sim.turn=0;playback(true);}return;}const pressed=new Set([...keys].map(k=>bindings[k]));const turn=(pressed.has('right')?1:0)-(pressed.has('left')?1:0);const drive=pressed.has('down')?-1:pressed.has('up')?1:turn?0:1;steer(drive,turn);};
 document.addEventListener('keydown',event=>{if($('model-dialog').open||event.target.tagName==='VIDEO')return;if(event.code==='Space'&&!['BUTTON','INPUT','A'].includes(event.target.tagName)){event.preventDefault();keys.clear();playback(false);return;}if(!bindings[event.code]||['INPUT','SELECT','TEXTAREA','BUTTON','A'].includes(event.target.tagName)||event.metaKey||event.ctrlKey||event.altKey)return;event.preventDefault();if(keys.has(event.code))return;keys.add(event.code);keyboard();});
 document.addEventListener('keyup',event=>{if(keys.delete(event.code)){event.preventDefault();keyboard();}});
 const pauseHidden=()=>{keys.clear();playback(false);};window.addEventListener('blur',pauseHidden);document.addEventListener('visibilitychange',()=>{if(document.hidden)pauseHidden();});$('about-model').addEventListener('click',pauseHidden);
 playback(false);updateMetrics();requestAnimationFrame(frame);
}
