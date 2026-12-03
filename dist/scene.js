import * as THREE from 'three';
import {robotColour,palettes} from './colours.js';
import {SoftwareRenderer} from './software-renderer.js';
import {OrbitControls} from './vendor/three/OrbitControls.js';

async function loadSTL(path){
 const res=await fetch(new URL(path,import.meta.url));if(!res.ok)throw Error('Could not load design part: '+path);
 const buf=await res.arrayBuffer(),dv=new DataView(buf),count=dv.getUint32(80,true);
 if(buf.byteLength!==84+count*50)throw Error('Invalid binary STL: '+path);
 const pos=new Float32Array(count*9),norm=new Float32Array(count*9);
 for(let i=0;i<count;i++){const o=84+i*50;for(let j=0;j<3;j++)for(let k=0;k<3;k++){pos[i*9+j*3+k]=dv.getFloat32(o+12+j*12+k*4,true)*.001;norm[i*9+j*3+k]=dv.getFloat32(o+k*4,true);}}
 const g=new THREE.BufferGeometry();g.setAttribute('position',new THREE.BufferAttribute(pos,3));g.setAttribute('normal',new THREE.BufferAttribute(norm,3));g.translate(0,0,-.117);return g;
}
function bodyMatrix(matrix,data,id){const r=data.xmat,p=data.xpos,ri=id*9,pi=id*3;matrix.set(r[ri],r[ri+1],r[ri+2],p[pi],r[ri+3],r[ri+4],r[ri+5],p[pi+1],r[ri+6],r[ri+7],r[ri+8],p[pi+2],0,0,0,1);}
export async function createScene(container,model,data){
 let renderer;
 const probe=document.createElement('canvas');
 const context=probe.getContext('webgl2',{alpha:true,antialias:true});
 if(context)renderer=new THREE.WebGLRenderer({canvas:probe,context,alpha:true,antialias:true});
 else{renderer=new SoftwareRenderer();document.getElementById('renderer-note').textContent='Compatibility rendering · MuJoCo physics';}
 renderer.setPixelRatio(Math.min(window.devicePixelRatio,2));renderer.outputColorSpace=THREE.SRGBColorSpace;
 renderer.toneMapping=THREE.ACESFilmicToneMapping;renderer.toneMappingExposure=1.15;
 renderer.shadowMap.enabled=true;renderer.shadowMap.type=THREE.PCFSoftShadowMap;container.appendChild(renderer.domElement);
 const scene=new THREE.Scene();scene.background=new THREE.Color('#eceee6');scene.fog=new THREE.Fog('#eceee6',1.2,3.2);
 const camera=new THREE.PerspectiveCamera(34,1,.005,15);camera.up.set(0,0,1);
 const controls=new OrbitControls(camera,renderer.domElement);controls.target.set(0,0,.095);controls.enableDamping=true;controls.dampingFactor=.075;controls.minDistance=.21;controls.maxDistance=1.2;controls.maxPolarAngle=Math.PI*.49;controls.enablePan=true;
 scene.add(new THREE.HemisphereLight('#fffff0','#969e8d',2.0));
 const light=new THREE.DirectionalLight('#fff9ea',3.5);light.position.set(.3,-.4,.8);light.castShadow=true;light.shadow.mapSize.set(2048,2048);Object.assign(light.shadow.camera,{left:-.35,right:.35,top:.35,bottom:-.35,near:.01,far:3});light.shadow.bias=-.00012;light.shadow.normalBias=.0003;light.shadow.radius=4;scene.add(light,light.target);
 const fill=new THREE.DirectionalLight('#eaf1fa',1.8);fill.position.set(-.3,.4,.6);scene.add(fill);
 const floor=new THREE.Mesh(new THREE.PlaneGeometry(20,20),new THREE.MeshStandardMaterial({color:'#e0e5d8',roughness:.95}));floor.position.z=-.0003;floor.receiveShadow=true;scene.add(floor);
 const grid=new THREE.GridHelper(10,100,'#a9b49b','#b7c2a9');grid.rotation.x=Math.PI/2;grid.position.z=.0002;grid.material.transparent=true;grid.material.opacity=.28;grid.visible=false;scene.add(grid);
 // Large faint circle establishes scale without pretending to constrain the robot.
 const ring=new THREE.Mesh(new THREE.RingGeometry(.18,.18035,100),new THREE.MeshBasicMaterial({color:'#bac4ae',transparent:true,opacity:.45,side:THREE.DoubleSide}));ring.position.z=.0003;scene.add(ring);
 const geometries=new Map(),meshes=[];
 for(let i=0;i<model.ngeom;i++){
  if(model.geom_group[i]===3||model.geom_rgba[4*i+3]<.01||model.geom_type[i]===0)continue;
  let geometry,name='';
  if(model.geom_type[i]===7){const id=model.geom_dataid[i];const accessor=model.mesh(id);name=accessor.name;accessor.delete();
   if(!geometries.has(id)){geometry=new THREE.BufferGeometry();const va=model.mesh_vertadr[id],vn=model.mesh_vertnum[id],fa=model.mesh_faceadr[id],fn=model.mesh_facenum[id];geometry.setAttribute('position',new THREE.BufferAttribute(Float32Array.from(model.mesh_vert.slice(3*va,3*(va+vn))),3));geometry.setIndex(new THREE.BufferAttribute(Uint32Array.from(model.mesh_face.slice(3*fa,3*(fa+fn))),1));geometry.computeVertexNormals();geometries.set(id,geometry);}geometry=geometries.get(id);
  }else if(model.geom_type[i]===6)geometry=new THREE.BoxGeometry(...Array.from(model.geom_size.slice(i*3,i*3+3),v=>2*v));else continue;
  const material=new THREE.MeshStandardMaterial({color:robotColour(name),roughness:/OLED/.test(name)?.24:.72,metalness:.04});
  const mesh=new THREE.Mesh(geometry,material);mesh.castShadow=true;mesh.receiveShadow=true;mesh.matrixAutoUpdate=false;scene.add(mesh);meshes.push({mesh,id:i,name});
 }
 const accessor=model.body('torso'),torsoId=Number(accessor.id);accessor.delete();
 const trim=new THREE.Group();trim.matrixAutoUpdate=false;scene.add(trim);
 const names=['01_radio_lid','02_visor_bezel','03_side_grille','04_dial_cap'];
 const gs=await Promise.all(names.map(n=>loadSTL('./assets/studio/'+n+'.stl')));
 const additions=[];
 for(let i=0;i<gs.length;i++){
  const role=['body','visor','grille','accent'][i];const mesh=new THREE.Mesh(gs[i],new THREE.MeshStandardMaterial({color:role==='visor'?'#222a25':palettes.signal[role],roughness:role==='visor'?.38:.7,metalness:.03}));mesh.castShadow=true;mesh.receiveShadow=true;trim.add(mesh);additions.push({mesh,role});
  if(i===2){const second=mesh.clone();second.scale.y=-1;trim.add(second);additions.push({mesh:second,role});}
 }
 // The emissive canvas stays inside the original active OLED area (27 × 14 mm).
 const faceCanvas=document.createElement('canvas');faceCanvas.width=270;faceCanvas.height=140;const ctx=faceCanvas.getContext('2d');const tex=new THREE.CanvasTexture(faceCanvas);tex.colorSpace=THREE.SRGBColorSpace;
 const face=new THREE.Mesh(new THREE.PlaneGeometry(.027,.014),new THREE.MeshBasicMaterial({map:tex,toneMapped:false}));
 face.position.set(.0387,0,.1497-.117);face.quaternion.setFromRotationMatrix(new THREE.Matrix4().makeBasis(new THREE.Vector3(0,1,0),new THREE.Vector3(0,0,1),new THREE.Vector3(1,0,0)));trim.add(face);
 // Tiny two-tone trim tabs echo the reference instrument; they are not wired controls.
 for(const [y,color] of [[-.008,'#ed623c'],[.004,'#287b72']]){const tab=new THREE.Mesh(new THREE.BoxGeometry(.001,.010,.002),new THREE.MeshStandardMaterial({color,roughness:.55}));tab.position.set(.0377,y,.132);tab.position.z-=.117;trim.add(tab);additions.push({mesh:tab,role:'detail'});}
 let palette='signal',edition='radio',mechanism=false,mood='curious',lastFace=-1;
 const reduced=window.matchMedia('(prefers-reduced-motion: reduce)').matches;
 function drawFace(t){
  if(t-lastFace<.06)return;lastFace=t;
  ctx.fillStyle='#121a16';ctx.fillRect(0,0,270,140);ctx.fillStyle='#fff5df';
  const phase=t%4.8,blink=reduced?1:(phase<.13?Math.max(.12,Math.abs(phase-.065)/.065):1);
  const look=reduced?0:Math.sin(t*.7)*8;
  for(const cx of [83,187]){
   if(mood==='happy'){ctx.strokeStyle='#fff5df';ctx.lineWidth=10;ctx.lineCap='round';ctx.beginPath();ctx.arc(cx,82,25,Math.PI,2*Math.PI);ctx.stroke();continue;}
   const h=(mood==='sleepy'?12:48)*blink;const yy=mood==='sleepy'?77:70;
   ctx.beginPath();ctx.roundRect(cx-18+look,yy-h/2,36,h,Math.min(7,h/2));ctx.fill();
  }
  tex.needsUpdate=true;
 }
 function updateAppearance(){
  const p=palettes[palette];
  for(const {mesh,name} of meshes){mesh.material.color.set(robotColour(name,palette));mesh.visible=!(edition==='radio'&&(name==='02_trunk_lid'||/^OLED_(eye|screen)/.test(name)));
   const ghost=mechanism&&/^(01_|02_|15_)/.test(name);mesh.material.transparent=ghost;mesh.material.opacity=ghost?.14:1;mesh.material.depthWrite=!ghost;mesh.castShadow=!ghost;}
  trim.visible=edition==='radio'&&!mechanism;
  for(const {mesh,role} of additions)if(role!=='detail'&&role!=='visor')mesh.material.color.set(p[role]);
 }
 function setCamera(which='three'){
  const at=new THREE.Vector3(data.qpos[0],data.qpos[1],.093);controls.target.copy(at);
  const dist=container.clientWidth/container.clientHeight<1.1?1.15:1;
  const offset=which==='front'?new THREE.Vector3(.45,0,.075):which==='side'?new THREE.Vector3(0,-.45,.075):new THREE.Vector3(.34,-.31,.175);
  camera.position.copy(at).add(offset.multiplyScalar(dist));controls.update();
 }
 const previous=new THREE.Vector3(data.qpos[0],data.qpos[1],0);
 const resize=()=>{const {width,height}=container.getBoundingClientRect();if(!width||!height)return;renderer.setSize(width,height);camera.aspect=width/height;camera.fov=parseFloat(getComputedStyle(container).getPropertyValue('--scene-fov'))||34;camera.updateProjectionMatrix();};
 new ResizeObserver(resize).observe(container);resize();setCamera();updateAppearance();
 controls.addEventListener('start',()=>document.querySelectorAll('[data-camera]').forEach(b=>{b.classList.remove('selected');b.setAttribute('aria-pressed','false');}));
 return {count:meshes.length,setPalette(p){if(!palettes[p])return;palette=p;updateAppearance();},setEdition(e){edition=e;updateAppearance();},setMechanism(v){mechanism=v;updateAppearance();},setGrid(v){grid.visible=v;},setMood(m){mood=m;lastFace=-1;},setCamera,draw(follow=true){
  for(const {mesh,id:i} of meshes){const r=data.geom_xmat,p=data.geom_xpos,ri=i*9,pi=i*3;mesh.matrix.set(r[ri],r[ri+1],r[ri+2],p[pi],r[ri+3],r[ri+4],r[ri+5],p[pi+1],r[ri+6],r[ri+7],r[ri+8],p[pi+2],0,0,0,1);mesh.matrixWorldNeedsUpdate=true;}
  bodyMatrix(trim.matrix,data,torsoId);trim.matrixWorldNeedsUpdate=true;
  const now=new THREE.Vector3(data.qpos[0],data.qpos[1],0);if(follow){const delta=now.clone().sub(previous);controls.target.add(delta);camera.position.add(delta);}previous.copy(now);
  light.position.set(now.x+.3,now.y-.4,.8);light.target.position.copy(now);light.target.updateMatrixWorld();
  drawFace(performance.now()/1000);controls.update();renderer.render(scene,camera);
 }};
}
