// Canvas2D fallback for devices where WebGL is disabled. Renders the actual
// Three.js mesh transforms from MuJoCo; physics and controls are unchanged.
import * as THREE from 'three';
import {gridStyle,projectGridLine} from './ground-grid.js';
export class SoftwareRenderer {
 constructor(){this.domElement=document.createElement('canvas');this.ctx=this.domElement.getContext('2d',{alpha:false});if(!this.ctx)throw Error('Neither WebGL nor Canvas2D is available.');this.shadowMap={};this.pixelRatio=1;this.width=1;this.height=1;this.last=0;this.software=true;}
 setPixelRatio(r){this.pixelRatio=1;}
 setSize(w,h){this.width=Math.round(w);this.height=Math.round(h);this.domElement.width=Math.round(w*this.pixelRatio);this.domElement.height=Math.round(h*this.pixelRatio);this.domElement.style.width=w+'px';this.domElement.style.height=h+'px';}
 render(scene,camera){
  const now=performance.now();if(now-this.last<65)return;this.last=now;
  const c=this.ctx,w=this.width,h=this.height;c.setTransform(this.pixelRatio,0,0,this.pixelRatio,0,0);c.globalAlpha=1;c.fillStyle='#eceee6';c.fillRect(0,0,w,h);
  const bg=c.createLinearGradient(0,0,0,h);bg.addColorStop(0,'#eceee6');bg.addColorStop(1,'#e1e6d9');c.fillStyle=bg;c.fillRect(0,0,w,h);
  scene.updateMatrixWorld();camera.updateMatrixWorld();const vp=new THREE.Matrix4().multiplyMatrices(camera.projectionMatrix,camera.matrixWorldInverse);
  const project=v=>{v.applyMatrix4(vp);return[(v.x+1)*w/2,(1-v.y)*h/2,v.z];};
  const root=scene.children.find(o=>o.type==='Group');const center=root?new THREE.Vector3().setFromMatrixPosition(root.matrixWorld):new THREE.Vector3();
  const foot=project(new THREE.Vector3(center.x,center.y,0));c.save();c.translate(foot[0],foot[1]);c.scale(1,.32);const sh=c.createRadialGradient(0,0,5,0,0,w*.12);sh.addColorStop(0,'rgba(72,82,61,.20)');sh.addColorStop(1,'rgba(72,82,61,0)');c.fillStyle=sh;c.beginPath();c.arc(0,0,w*.12,0,Math.PI*2);c.fill();c.restore();
  const grid=scene.getObjectByName('ground-grid');
  if(grid?.visible){const {halfSize,spacing,majorEvery}=gridStyle;c.globalAlpha=.7;for(let a=-halfSize/spacing;a<=halfSize/spacing;a++)for(let dir=0;dir<2;dir++){
   const line=projectGridLine([dir?a*spacing:-halfSize,dir?-halfSize:a*spacing,0],[dir?a*spacing:halfSize,dir?halfSize:a*spacing,0],vp,w,h);
   if(!line)continue;const [p,q]=line,major=a%majorEvery===0;c.strokeStyle=major?gridStyle.major:gridStyle.minor;c.lineWidth=major?1.8:1.15;
   c.beginPath();c.moveTo(...p);c.lineTo(...q);c.stroke();
  }c.globalAlpha=1;}
  const draws=[],v=new THREE.Vector3(),a=new THREE.Vector3(),b=new THREE.Vector3(),n=new THREE.Vector3(),light=new THREE.Vector3(.35,-.5,1).normalize();
  scene.traverseVisible(mesh=>{
   if(!mesh.isMesh||!mesh.geometry.attributes.position||mesh.name==='ground-grid')return;
   const g=mesh.geometry;if(g.type==='RingGeometry'||g.parameters?.width>=10)return;
   const mat=mesh.material;if(!mat||Array.isArray(mat))return;
   const ps=g.attributes.position,ix=g.index?.array,count=ix?ix.length:ps.count;
   const mvp=new THREE.Matrix4().multiplyMatrices(vp,mesh.matrixWorld),nm=new THREE.Matrix3().getNormalMatrix(mesh.matrixWorld);
   const p=new Float32Array(ps.count*3);for(let i=0;i<ps.count;i++){v.fromBufferAttribute(ps,i).applyMatrix4(mvp);p[i*3]=(v.x+1)*w/2;p[i*3+1]=(1-v.y)*h/2;p[i*3+2]=v.z;}
   const col=mat.color.clone().convertLinearToSRGB();
   if(mat.map?.image&&g.type==='PlaneGeometry'){
    const points=[0,1,3,2].map(i=>[p[i*3],p[i*3+1],p[i*3+2]]);
    // Plane normal faces camera when projected corners have this winding.
    if((points[1][0]-points[0][0])*(points[3][1]-points[0][1])-(points[1][1]-points[0][1])*(points[3][0]-points[0][0])>0)draws.push({texture:mat.map.image,points,z:points.reduce((s,q)=>s+q[2],0)/4,alpha:1});return;
   }
   for(let j=0;j<count;j+=3){const ia=ix?ix[j]:j,ib=ix?ix[j+1]:j+1,ic=ix?ix[j+2]:j+2;const x1=p[ia*3],y1=p[ia*3+1],z1=p[ia*3+2],x2=p[ib*3],y2=p[ib*3+1],z2=p[ib*3+2],x3=p[ic*3],y3=p[ic*3+1],z3=p[ic*3+2];
    if(z1>1||z2>1||z3>1||z1<0||z2<0||z3<0||Math.max(x1,x2,x3)<0||Math.min(x1,x2,x3)>w||Math.max(y1,y2,y3)<0||Math.min(y1,y2,y3)>h)continue;
    const area=(x2-x1)*(y3-y1)-(y2-y1)*(x3-x1);if(area>=0&&mat.side!==THREE.DoubleSide)continue;if(Math.abs(area)<.008)continue;
    v.fromBufferAttribute(ps,ia);a.fromBufferAttribute(ps,ib).sub(v);b.fromBufferAttribute(ps,ic).sub(v);n.crossVectors(a,b).applyMatrix3(nm).normalize();
    const shade=.62+.38*Math.max(0,n.dot(light));const color=`rgb(${Math.round(col.r*255*shade)},${Math.round(col.g*255*shade)},${Math.round(col.b*255*shade)})`;
    draws.push({p:[x1,y1,x2,y2,x3,y3],zs:[z1,z2,z3],z:(z1+z2+z3)/3,rgb:[col.r*255*shade,col.g*255*shade,col.b*255*shade],alpha:mat.opacity});
   }
  });
  const pixels=c.getImageData(0,0,w,h),rgba=pixels.data,depth=new Float32Array(w*h);depth.fill(Infinity);
  const raster=(p,zs,rgb,alpha,texture,uv)=>{
   const [x0,y0,x1,y1,x2,y2]=p,den=(y1-y2)*(x0-x2)+(x2-x1)*(y0-y2);if(Math.abs(den)<1e-8)return;
   const minX=Math.max(0,Math.floor(Math.min(x0,x1,x2))),maxX=Math.min(w-1,Math.ceil(Math.max(x0,x1,x2))),minY=Math.max(0,Math.floor(Math.min(y0,y1,y2))),maxY=Math.min(h-1,Math.ceil(Math.max(y0,y1,y2)));
   for(let y=minY;y<=maxY;y++)for(let x=minX;x<=maxX;x++){
    const a=((y1-y2)*(x+.5-x2)+(x2-x1)*(y+.5-y2))/den,b=((y2-y0)*(x+.5-x2)+(x0-x2)*(y+.5-y2))/den,d=1-a-b;if(a<-.0001||b<-.0001||d<-.0001)continue;
    const z=a*zs[0]+b*zs[1]+d*zs[2],i=y*w+x;if(z>depth[i]+1e-8)continue;
    let r=rgb?.[0],g=rgb?.[1],blue=rgb?.[2];
    if(texture){const tx=Math.max(0,Math.min(texture.width-1,Math.round(a*uv[0][0]+b*uv[1][0]+d*uv[2][0]))),ty=Math.max(0,Math.min(texture.height-1,Math.round(a*uv[0][1]+b*uv[1][1]+d*uv[2][1]))),ti=(ty*texture.width+tx)*4;r=texture.data[ti];g=texture.data[ti+1];blue=texture.data[ti+2];}
    const k=i*4;rgba[k]=r*alpha+rgba[k]*(1-alpha);rgba[k+1]=g*alpha+rgba[k+1]*(1-alpha);rgba[k+2]=blue*alpha+rgba[k+2]*(1-alpha);if(alpha>.9)depth[i]=z;
   }
  };
  // A depth buffer preserves openings and intersecting parts. Painter ordering alone
  // is incorrect for the CAD's long, narrow coplanar triangles.
  draws.sort((a,b)=>Number(b.alpha>.9)-Number(a.alpha>.9)||b.z-a.z);
  for(const d of draws){if(d.texture){const q=d.points,t=d.texture.getContext('2d').getImageData(0,0,d.texture.width,d.texture.height);for(const ids of [[0,1,3],[1,2,3]]){const uvs=[[0,0],[t.width,0],[t.width,t.height],[0,t.height]];raster(ids.flatMap(i=>q[i].slice(0,2)),ids.map(i=>q[i][2]),null,1,t,ids.map(i=>uvs[i]));}}else raster(d.p,d.zs,d.rgb,d.alpha);}
  c.putImageData(pixels,0,0);c.globalAlpha=1;
 }

}
