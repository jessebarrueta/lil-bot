import { LOW, HIGH, validateScore, melody } from './score.js';
import { noteName } from './settings.js';

const $ = id => document.getElementById(id);
const clamp = (x,a,b) => Math.max(a, Math.min(b,x));
const row = 24, gutter = 48, header = 46;
const round = n => Number(n.toFixed(6));

export function pianoRoll(change, seek) {
  const scroll = $('roll-scroll'), world = $('roll-world'), blocks = $('blocks');
  let duration=0, notes=[], selected=-1, undo=[], guide=[], wave=[], at=0, drag, revision=0;
  let speed=100, step=.25, center=true;
  const message = s => { $('roll-message').textContent=s; };
  const snap = t => clamp(step ? Math.round(t/step)*step : t,0,duration);
  const rowTop = pitch => (HIGH-pitch)*row;
  const option = (name,value) => new Option(name,String(value));
  for (let pitch=HIGH; pitch>=LOW; pitch--) {
    const lane=document.createElement('div'), label=document.createElement('span');
    label.textContent=noteName(pitch);
    if (label.textContent.includes('#')) lane.className='accidental';
    lane.append(label); $('lanes').append(lane);
    $('roll-pitch').add(option(label.textContent,pitch));
  }

  function playhead(time,playing) {
    at=time;
    if ($('roll').hidden) return;
    const x=at*speed;
    $('cursor').style.left=(gutter+x)+'px';
    if (playing && !drag && (x<scroll.scrollLeft || x>scroll.scrollLeft+scroll.clientWidth-gutter-4))
      scroll.scrollLeft=Math.max(0,x-20);
  }

  function ruler() {
    if (!duration || $('roll').hidden) return;
    const canvas=$('ruler').querySelector('canvas'), ctx=canvas.getContext('2d');
    const offset=scroll.scrollLeft, w=Math.ceil(Math.min(scroll.clientWidth-gutter,duration*speed));
    if (w<=0) return;
    canvas.style.left=(offset+gutter)+'px';
    canvas.width=w*2; canvas.height=header*2;
    ctx.scale(2,2); ctx.font='11px monospace';
    ctx.fillStyle='#95ada4';
    for(let x=0;x<w;x+=2) {
      const amplitude=wave[Math.floor((offset+x)*wave.length/(duration*speed))] || 0;
      ctx.fillRect(x,32-12*amplitude,1.6,Math.max(1,24*amplitude));
    }
    const tick=speed>120?.5:1;
    ctx.fillStyle='#fbf5e8';
    for(let t=Math.ceil(offset/speed/tick)*tick;t*speed<offset+w;t+=tick)
      ctx.fillText(String(t),t*speed-offset+3,14);
  }

  function place(el,n) {
    el.style.left=(n.start*speed)+'px'; el.style.top=rowTop(n.pitch)+'px';
    el.style.width=((n.end-n.start)*speed)+'px'; el.textContent=noteName(n.pitch);
  }
  function select(index,reveal=false) {
    selected=index; $('selected').value=index;
    const n=notes[index];
    $('apply-note').textContent=n?'Update note':'Add note';
    $('delete-note').disabled=!n;
    $('roll-pitch').value=n?.pitch ?? 60;
    $('roll-start').value=round(n?.start ?? snap(at));
    $('roll-length').value=round(n ? n.end-n.start : Math.min(.5,duration));
    blocks.querySelector('.chosen')?.classList.remove('chosen');
    blocks.children[index]?.classList.add('chosen');
    if (n && reveal) {
      scroll.scrollLeft=n.start*speed-32;
      const chord = notes.filter(other => other.start === n.start && Math.abs(other.pitch-n.pitch)<=9);
      const pitches = chord.map(other=>other.pitch);
      scroll.scrollTop=rowTop((Math.min(...pitches)+Math.max(...pitches))/2)-140;
    }
  }
  function layout() {
    const old=speed;
    speed=Number($('zoom').value);
    const beat=60/Number($('bpm').value);
    step=Number($('snap').value) ? beat/Number($('snap').value) : 0;
    const x=scroll.scrollLeft/old;
    world.style.width=(gutter+duration*speed)+'px';
    world.style.setProperty('--beat',beat*speed+'px');
    world.style.setProperty('--division',(step || beat)*speed+'px');
    blocks.replaceChildren();
    notes.forEach((n,i)=>{
      const el=document.createElement('div');
      el.dataset.index=i; place(el,n); blocks.append(el);
    });
    scroll.scrollLeft=x*speed;
    if (center && !$('roll').hidden && duration) {
      scroll.scrollTop=rowTop(notes[0]?.pitch ?? 60)-120; center=false;
    }
    select(selected); ruler(); playhead(at,false);
  }
  function refresh(index=-1) {
    selected=index;
    $('selected').replaceChildren(option('+ New',-1));
    notes.forEach((n,i)=>$('selected').add(option(noteName(n.pitch)+' · '+n.start.toFixed(2)+'s',i)));
    $('undo').disabled=!undo.length;
    $('clear-roll').disabled=$('save-roll').disabled=!notes.length;
    layout();
  }
  function commit(next,index=-1,remember=true) {
    try { validateScore(next,duration); }
    catch(e) { message(e.message); layout(); return false; }
    if (remember) { undo.push(notes); if (undo.length>30) undo.shift(); }
    revision++; notes=next; refresh(index);
    message(notes.length ? notes.length+' notes' : 'The roll is empty. Draw a note, trace the melody or try a chord.');
    change(); return true;
  }
  function edit(n,index) {
    const next=notes.slice();
    if (index<0) index=next.length;
    next[index]=n;
    return commit(next,index);
  }
  function replace(next) {
    if (commit(next) && notes.length) select(0,true);
  }
  $('selected').onchange=()=>select(Number($('selected').value),true);
  $('apply-note').onclick=()=>{
    let start=$('roll-start').valueAsNumber, len=$('roll-length').valueAsNumber;
    const original=notes[selected];
    if (original && start===round(original.start)) start=original.start;
    const end=original && start===original.start && len===round(original.end-original.start)
      ? original.end : start+len;
    if(edit({start,end,pitch:Number($('roll-pitch').value)},selected)) select(selected,true);
  };
  $('delete-note').onclick=()=>commit(notes.filter((_,i)=>i!==selected));
  $('clear-roll').onclick=()=>commit([]);
  $('undo').onclick=()=>{if(undo.length) commit(undo.pop(),-1,false);};
  $('trace').onclick=()=>replace(guide.map(n=>({...n})));
  $('chord').onclick=()=>replace([48,52,55].map(pitch=>({pitch,start:0,end:duration})));
  $('save-roll').onclick=()=>{
    const link=document.createElement('a');
    link.href=URL.createObjectURL(new Blob([JSON.stringify({version:1,notes})],{type:'application/json'}));
    link.download='vocal-playground-notes.json'; link.click();
    setTimeout(()=>URL.revokeObjectURL(link.href),60000);
  };
  $('open-roll').onclick=()=>$('score-file').click();
  $('score-file').onchange=async e=>{
    const file=e.target.files[0], when=revision;
    e.target.value='';
    if(!file) return;
    try {
      if(file.size>512000) throw new Error();
      const data=JSON.parse(await file.text());
      if(when!==revision) return;
      if(data.version!==1 || !Array.isArray(data.notes)) throw new Error();
      replace(data.notes.map(({pitch,start,end})=>({pitch,start,end})));
    } catch { message('Choose a notes file saved by Vocal Playground.'); }
  };
  for (const id of ['zoom','snap','bpm']) $(id).onchange=()=>{
    $('bpm').value=clamp(Number($('bpm').value)||120,30,300);
    layout();
  };
  $('pan').onchange=()=>blocks.classList.toggle('pan',$('pan').checked);
  scroll.onscroll=ruler;
  new ResizeObserver(ruler).observe(scroll);
  $('ruler').onclick=e=>seek(clamp((e.clientX-world.getBoundingClientRect().left-gutter)/speed,0,duration));
  $('roll-play').onclick=()=>$('play').click();

  function point(e) {
    const rect=blocks.getBoundingClientRect();
    return {time:clamp((e.clientX-rect.left)/speed,0,duration),
      pitch:clamp(HIGH-Math.floor((e.clientY-rect.top)/row),LOW,HIGH)};
  }
  blocks.onpointerdown=e=>{
    if(e.button!==0 || drag || duration<.02 || (e.pointerType==='touch' && $('pan').checked)) return;
    scroll.focus({preventScroll:true});
    const p=point(e), index=e.target===blocks?-1:Number(e.target.dataset.index);
    select(index);
    const original=notes[index];
    const el=original?e.target:document.createElement('div');
    const resize=original && (original.end-p.time)*speed < Math.min(12,(original.end-original.start)*speed*.4);
    if(!original){ el.className='chosen'; blocks.append(el); }
    drag={id:e.pointerId,index,original,el,resize,p,revision};
    blocks.setPointerCapture(e.pointerId);
    updateDrag(e);
  };
  function updateDrag(e) {
    if(drag?.id!==e.pointerId) return;
    const p=point(e), {original:n,p:origin}=drag;
    const delta=p.time-origin.time, moved=Math.abs(delta)*speed>=3;
    if(!n){
      const a=snap(origin.time), b=snap(p.time);
      const start=Math.min(a,b,duration-.02);
      drag.note={pitch:origin.pitch,start,end:Math.min(duration,Math.max(start+.02,moved?Math.max(a,b):start+(step||.25)))};
    } else if(drag.resize){
      drag.note=moved?{...n,end:clamp(snap(n.end+delta),n.start+.02,duration)}:n;
    } else {
      const length=n.end-n.start;
      const start=moved?clamp(snap(n.start+delta),0,duration-length):n.start;
      drag.note={start,end:moved?start+length:n.end,pitch:p.pitch};
    }
    place(drag.el,drag.note);
  }
  blocks.onpointermove=updateDrag;
  blocks.onpointerup=e=>{
    if(drag?.id!==e.pointerId) return;
    updateDrag(e);
    const {note,index,original,revision:before}=drag;
    drag=null;
    if (before!==revision) return layout();
    if (!original || ['start','end','pitch'].some(k=>note[k]!==original[k])) edit(note,index);
  };
  blocks.onlostpointercapture=e=>{ if(drag?.id===e.pointerId){drag=null;layout();} };
  scroll.onkeydown=e=>{
    if(selected>=0 && ['Delete','Backspace'].includes(e.key)){e.preventDefault();$('delete-note').click();}
  };
  return {
    notes:()=>notes, playhead,
    load(seconds,peaks=[]) {
      revision++; drag=null; duration=seconds; notes=[]; undo=[]; guide=[]; center=true; at=0;
      const max=Math.max(.001,...peaks);
      wave=peaks.map(x=>x/max);
      scroll.scrollLeft=0; $('score-editor').hidden=!seconds;
      refresh(); message('Draw a note, trace the melody or try a C major chord.');
    },
    sync(show,ready,playing,blend,original) {
      const wasHidden=$('roll').hidden;
      $('roll').hidden=!show;
      if(show && wasHidden) layout();
      $('trace').disabled=!ready || !guide.length;
      $('roll-play').disabled=$('play').disabled;
      $('roll-play').textContent=playing?'Pause':'Play take';
      $('roll-intro').textContent=!duration?'Load a vocal to start writing notes.'
        :original?'Hearing original. Switch off Hear original to hear your notes.'
        :!blend?'Raise Vocoder blend to hear your notes.'
        :!ready?'Rendering changes. Playback uses the previous sound until ready.'
        :!notes.length?'Empty roll. The vocoder is silent until you add notes.'
        :'Only the vocoder plays these pitches, even outside the scale. It rests between notes and needs a vocal to sound.';
    },
    analyze(readings){guide=melody(readings,duration);}
  };
}
