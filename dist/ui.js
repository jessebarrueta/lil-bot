const tabs=[...document.querySelectorAll('[data-tab]')];
for(const tab of tabs)tab.addEventListener('click',()=>{
 for(const item of tabs){const selected=item===tab;item.classList.toggle('active',selected);item.setAttribute('aria-pressed',String(selected));document.getElementById('panel-'+item.dataset.tab).hidden=!selected;}
});
const dialog=document.getElementById('model-dialog');
document.getElementById('about-model').addEventListener('click',()=>dialog.showModal());
dialog.addEventListener('click',event=>{if(event.target===dialog){const r=dialog.getBoundingClientRect();if(event.clientX<r.left||event.clientX>r.right||event.clientY<r.top||event.clientY>r.bottom)dialog.close();}});

const requestedPanel = new URLSearchParams(location.search).get("panel");
if (["drive","design","build"].includes(requestedPanel)) document.querySelector(`[data-tab="${requestedPanel}"]`)?.click();
