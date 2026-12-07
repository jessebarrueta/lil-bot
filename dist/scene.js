import * as THREE from 'three';
import {robotColour,palettes} from './colours.js';
import {SoftwareRenderer} from './software-renderer.js';
import {OrbitControls} from './vendor/three/OrbitControls.js';
import {createGroundGrid} from './ground-grid.js';
import {personality,paintFace} from './personality.js';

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
 const controls=new OrbitControls(camera,renderer.domElement);controls.target.set(0,0,.072);controls.enableDamping=true;controls.dampingFactor=.075;controls.minDistance=.18;controls.maxDistance=1.2;controls.maxPolarAngle=Math.PI*.49;controls.enablePan=true;
 scene.add(new THREE.HemisphereLight('#fffff0','#969e8d',2.0));
 const light=new THREE.DirectionalLight('#fff9ea',3.5);light.position.set(.3,-.4,.8);light.castShadow=true;light.shadow.mapSize.set(2048,2048);Object.assign(light.shadow.camera,{left:-.35,right:.35,top:.35,bottom:-.35,near:.01,far:3});light.shadow.bias=-.00012;light.shadow.normalBias=.0003;light.shadow.radius=4;scene.add(light,light.target);
 const fill=new THREE.DirectionalLight('#eaf1fa',1.8);fill.position.set(-.3,.4,.6);scene.add(fill);
 const floor=new THREE.Mesh(new THREE.PlaneGeometry(20,20),new THREE.MeshStandardMaterial({color:'#e0e5d8',roughness:.95}));floor.position.z=-.0003;floor.receiveShadow=true;scene.add(floor);
 const grid=createGroundGrid();scene.add(grid);
 const ring=new THREE.Mesh(new THREE.RingGeometry(.18,.18035,100),new THREE.MeshBasicMaterial({color:'#bac4ae',transparent:true,opacity:.45,side:THREE.DoubleSide}));ring.position.z=.0003;scene.add(ring);
 const geometries=new Map(),meshes=[];
 const dialEntries=new Set();
 const dialRot=new THREE.Matrix4(),torsoInv=new THREE.Matrix4();
 for(let i=0;i<model.ngeom;i++){
  if(model.geom_group[i]===3||model.geom_rgba[4*i+3]<.01||model.geom_type[i]===0)continue;
  let geometry,name='';
  if(model.geom_type[i]===7){const id=model.geom_dataid[i];const accessor=model.mesh(id);name=accessor.name;accessor.delete();
   if(!geometries.has(id)){geometry=new THREE.BufferGeometry();const va=model.mesh_vertadr[id],vn=model.mesh_vertnum[id],fa=model.mesh_faceadr[id],fn=model.mesh_facenum[id];geometry.setAttribute('position',new THREE.BufferAttribute(Float32Array.from(model.mesh_vert.slice(3*va,3*(va+vn))),3));geometry.setIndex(new THREE.BufferAttribute(Uint32Array.from(model.mesh_face.slice(3*fa,3*(fa+fn))),1));geometry.computeVertexNormals();geometries.set(id,geometry);}geometry=geometries.get(id);
  }else if(model.geom_type[i]===6)geometry=new THREE.BoxGeometry(...Array.from(model.geom_size.slice(i*3,i*3+3),v=>2*v));else continue;
  const isServo=/servos/.test(name);
  const isMetal=name==='r02_mj_torso_hardware';
  const isGlass=name==='r02_mj_oled_screen'||/OLED/.test(name);
  const material=new THREE.MeshStandardMaterial({color:robotColour(name),roughness:isGlass?.12:isMetal?.28:isServo?.38:.58,metalness:isMetal?.85:.04,transparent:isServo,opacity:isServo?.85:1});
  const mesh=new THREE.Mesh(geometry,material);mesh.castShadow=true;mesh.receiveShadow=true;mesh.matrixAutoUpdate=false;scene.add(mesh);
  const entry={mesh,id:i,name};meshes.push(entry);
  if(name==='r02_mj_torso_dial'||name==='r02_mj_torso_dial_indicator')dialEntries.add(entry);
 }
 const accessor=model.body('torso'),torsoId=Number(accessor.id);accessor.delete();
 const faceRig=new THREE.Group();faceRig.matrixAutoUpdate=false;scene.add(faceRig);
 // Dynamic emissive OLED canvas seated inside the Radio / 02 visor window (28.0 × 14.6 mm at x=+32.2 mm, z=107 mm).
 const faceCanvas=document.createElement('canvas');faceCanvas.width=280;faceCanvas.height=146;const ctx=faceCanvas.getContext('2d');const tex=new THREE.CanvasTexture(faceCanvas);tex.colorSpace=THREE.SRGBColorSpace;
 const face=new THREE.Mesh(new THREE.PlaneGeometry(.028,.0146),new THREE.MeshBasicMaterial({map:tex,toneMapped:false}));
 face.position.set(.0322,0,.107-.088);face.quaternion.setFromRotationMatrix(new THREE.Matrix4().makeBasis(new THREE.Vector3(0,1,0),new THREE.Vector3(0,0,1),new THREE.Vector3(1,0,0)));faceRig.add(face);
 let palette='signal',edition='radio',mechanism=false,mood='curious',mischief=0,dialAngle=0,lastFace=-1;
 const reduced=window.matchMedia('(prefers-reduced-motion: reduce)').matches;
 function drawFace(t){
  if(t-lastFace<.06)return;lastFace=t;
  paintFace(ctx,{time:t,mood,mischief,reducedMotion:reduced});
  tex.needsUpdate=true;
 }
 function updateAppearance(){
  for(const {mesh,name} of meshes){
   mesh.material.color.set(robotColour(name,palette));
   const isServo=/servos/.test(name);
   const ghost=mechanism&&name==='r02_mj_torso_cream';
   mesh.material.transparent=ghost||isServo;
   mesh.material.opacity=ghost?.16:isServo?.85:1;
   mesh.material.depthWrite=!ghost;
   mesh.castShadow=!ghost;
   if(name==='r02_mj_torso_dial'||name==='r02_mj_torso_dial_indicator'||name==='r02_mj_torso_teal')mesh.visible=edition==='radio';
  }
  faceRig.visible=!mechanism;
 }
 function setCamera(which='three'){
  const at=new THREE.Vector3(data.qpos[0],data.qpos[1],.072);controls.target.copy(at);
  const dist=container.clientWidth/container.clientHeight<1.1?1.15:1;
  const offset=which==='front'?new THREE.Vector3(.38,0,.055):which==='side'?new THREE.Vector3(0,-.38,.055):new THREE.Vector3(.29,-.26,.145);
  camera.position.copy(at).add(offset.multiplyScalar(dist));controls.update();
 }
 const previous=new THREE.Vector3(data.qpos[0],data.qpos[1],0);
 const resize=()=>{const {width,height}=container.getBoundingClientRect();if(!width||!height)return;renderer.setSize(width,height);camera.aspect=width/height;camera.fov=parseFloat(getComputedStyle(container).getPropertyValue('--scene-fov'))||34;camera.updateProjectionMatrix();};
 new ResizeObserver(resize).observe(container);resize();setCamera();updateAppearance();
 controls.addEventListener('start',()=>document.querySelectorAll('[data-camera]').forEach(b=>{b.classList.remove('selected');b.setAttribute('aria-pressed','false');}));
 return {count:meshes.length,setPalette(p){if(!palettes[p])return;palette=p;updateAppearance();},setEdition(e){edition=e;updateAppearance();},setMechanism(v){mechanism=v;updateAppearance();},setGrid(v){grid.visible=v;},setMood(m){mood=m;lastFace=-1;},setMischief(v){const p=personality(v);mischief=p.amount;dialAngle=-p.angle*Math.PI/180;lastFace=-1;},setCamera,draw(follow=true){
  bodyMatrix(faceRig.matrix,data,torsoId);faceRig.matrixWorldNeedsUpdate=true;
  for(const entry of meshes){
   const {mesh,id:i}=entry;
   const r=data.geom_xmat,p=data.geom_xpos,ri=i*9,pi=i*3;
   mesh.matrix.set(r[ri],r[ri+1],r[ri+2],p[pi],r[ri+3],r[ri+4],r[ri+5],p[pi+1],r[ri+6],r[ri+7],r[ri+8],p[pi+2],0,0,0,1);
   if(dialEntries.has(entry)&&dialAngle!==0){torsoInv.copy(faceRig.matrix).invert();dialRot.makeRotationZ(dialAngle);mesh.matrix.premultiply(torsoInv).premultiply(dialRot).premultiply(faceRig.matrix);}
   mesh.matrixWorldNeedsUpdate=true;
  }
  const now=new THREE.Vector3(data.qpos[0],data.qpos[1],0);if(follow){const delta=now.clone().sub(previous);controls.target.add(delta);camera.position.add(delta);}previous.copy(now);
  light.position.set(now.x+.3,now.y-.4,.8);light.target.position.copy(now);light.target.updateMatrixWorld();
  drawFace(performance.now()/1000);controls.update();renderer.render(scene,camera);
 }};
}
