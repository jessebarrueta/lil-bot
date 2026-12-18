const tabs=[...document.querySelectorAll('[data-tab]')];
const sidebarScroll=document.querySelector('.sidebar-scroll');
const dialVideo=document.getElementById('dial-video');
const dialPlay=document.getElementById('dial-play');

// The whole frame remains a keyboard-accessible pause target during playback.
function syncDialPlay(){
 const playing=!dialVideo.paused&&!dialVideo.ended&&!dialVideo.error;
 dialPlay.classList.toggle('is-playing',playing);
 dialPlay.setAttribute('aria-label',(playing?'Pause':'Play')+' Lil Bot’s disposition dial video');
}
for(const event of ['play','pause','ended','error'])dialVideo.addEventListener(event,syncDialPlay);
dialPlay.addEventListener('click',()=>{
 if(!dialVideo.paused){
  dialVideo.pause();
  return;
 }
 dialVideo.scrollIntoView({block:'center'});
 dialVideo.play().catch(syncDialPlay);
});

for(const tab of tabs)tab.addEventListener('click',()=>{
 if(tab.dataset.tab!=='design')dialVideo.pause();
 for(const item of tabs){const selected=item===tab;item.classList.toggle('active',selected);item.setAttribute('aria-pressed',String(selected));document.getElementById('panel-'+item.dataset.tab).hidden=!selected;}
 sidebarScroll.scrollTop=0;
});

// Move the existing controls, rather than duplicating their state or listeners.
// Comment markers preserve their desktop positions, including hidden tab panels.
const compactLayout=window.matchMedia('(max-width: 760px), (max-width: 1000px) and (max-height: 540px)');
const mobileLocations=[
 ['.intro','mobile-intro-slot'],
 ['.tabs','mobile-tabs-slot'],
 ['#controls','mobile-drive-slot'],
 ['.view-caption','mobile-options-slot'],
 ['.model-note','mobile-options-slot'],
 ['.telemetry','mobile-metrics-slot'],
 ['.attitude','mobile-metrics-slot'],
].map(([selector,destination])=>{
 const node=document.querySelector(selector);
 const home=document.createComment('Desktop position: '+selector);
 node.before(home);
 return {node,home,destination:document.getElementById(destination)};
});
function updateLayout(){
 for(const {node,home,destination} of mobileLocations){
  if(compactLayout.matches)destination.append(node);
  else home.after(node);
 }
}
compactLayout.addEventListener('change',updateLayout);
updateLayout();

const dialog=document.getElementById('model-dialog');
document.getElementById('about-model').addEventListener('click',()=>dialog.showModal());
dialog.addEventListener('click',event=>{if(event.target===dialog){const r=dialog.getBoundingClientRect();if(event.clientX<r.left||event.clientX>r.right||event.clientY<r.top||event.clientY>r.bottom)dialog.close();}});

const requestedPanel = new URLSearchParams(location.search).get("panel");
if (["drive","design","build"].includes(requestedPanel)) document.querySelector(`[data-tab="${requestedPanel}"]`)?.click();
