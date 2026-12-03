export function personality(value=0){
 const number=Number(value),amount=Number.isFinite(number)?Math.max(0,Math.min(100,number)):0;
 const stages=[
  ['Sweetheart','I made you a tiny imaginary sandwich.'],
  ['Mildly suspicious','I know where you keep the biscuits.'],
  ['Tiny menace','I have reorganized your paperclips. By evil.'],
  ['Pocket overlord','Your desk is now my desk.'],
 ];
 const [name,line]=stages[amount<25?0:amount<55?1:amount<85?2:3];
 return {amount,name,line,angle:-135+amount*2.7,evil:amount/100};
}

export function paintFace(ctx,{time=0,mood='curious',mischief=0,reducedMotion=false}={}){
 const {evil}=personality(mischief),phase=time%4.8;
 const blink=reducedMotion?1:(phase<.13?Math.max(.12,Math.abs(phase-.065)/.065):1);
 const look=reducedMotion?0:Math.sin(time*.7)*(8-evil*5);
 const color=`rgb(255,${Math.round(245-evil*170)},${Math.round(223-evil*158)})`;
 ctx.fillStyle='#121a16';ctx.fillRect(0,0,270,140);
 ctx.fillStyle=color;ctx.strokeStyle=color;ctx.lineCap='round';
 for(const [index,cx] of [83,187].entries()){
  if(mood==='happy'&&evil<.25){
   ctx.lineWidth=10;ctx.beginPath();ctx.arc(cx,82,25,Math.PI,2*Math.PI);ctx.stroke();continue;
  }
  const h=((mood==='sleepy'?12:48)*(1-evil*.42))*blink,yy=mood==='sleepy'?77:76;
  ctx.beginPath();ctx.roundRect(cx-18+look,yy-h/2,36,h,Math.min(7,h/2));ctx.fill();
  if(evil>.12){
   // Inward-sloping brows remain readable on the physical monochrome OLED too.
   const tilt=(evil-.12)/.88*19,sign=index===0?1:-1;
   ctx.lineWidth=6+evil*4;ctx.beginPath();
   ctx.moveTo(cx-25,40-sign*tilt/2);ctx.lineTo(cx+25,40+sign*tilt/2);ctx.stroke();
  }
 }
}
