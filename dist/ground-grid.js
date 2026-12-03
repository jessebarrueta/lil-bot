import * as THREE from 'three';

export const gridStyle = {spacing: .1, halfSize: 5, majorEvery: 5, minor: '#8c9b7f', major: '#65775c'};

// Thin solid strips have real width in WebGL, where native line widths are
// commonly fixed at one pixel. Every square is 10 cm; bold lines mark 50 cm.
export function createGroundGrid() {
 const positions=[],colors=[];
 const {spacing,halfSize,majorEvery}=gridStyle;
 const strip=(x0,y0,x1,y1,color)=>{
  positions.push(x0,y0,0,x1,y0,0,x1,y1,0,x0,y0,0,x1,y1,0,x0,y1,0);
  for(let i=0;i<6;i++)colors.push(color.r,color.g,color.b);
 };
 for(let i=-halfSize/spacing;i<=halfSize/spacing;i++){
  const major=i%majorEvery===0,width=major?.0018:.001;
  const color=new THREE.Color(major?gridStyle.major:gridStyle.minor),at=i*spacing;
  strip(at-width/2,-halfSize,at+width/2,halfSize,color);
  strip(-halfSize,at-width/2,halfSize,at+width/2,color);
 }
 const geometry=new THREE.BufferGeometry();
 geometry.setAttribute('position',new THREE.Float32BufferAttribute(positions,3));
 geometry.setAttribute('color',new THREE.Float32BufferAttribute(colors,3));
 const grid=new THREE.Mesh(geometry,new THREE.MeshBasicMaterial({vertexColors:true,transparent:true,opacity:.7,depthWrite:false,side:THREE.DoubleSide}));
 grid.name='ground-grid';grid.position.z=.0002;
 return grid;
}

// Clip to the camera's near/far planes before projecting. Long ground lines
// often cross the near plane; dropping the whole line makes the grid vanish.
export function projectGridLine(start,end,matrix,width,height){
 let a=new THREE.Vector4(...start,1).applyMatrix4(matrix),b=new THREE.Vector4(...end,1).applyMatrix4(matrix);
 for(const sign of [1,-1]){
  const da=a.w+sign*a.z,db=b.w+sign*b.z;
  if(da<0&&db<0)return null;
  if(da<0)a.lerp(b,da/(da-db));
  else if(db<0)b.lerp(a,db/(db-da));
 }
 if(a.w<=0||b.w<=0)return null;
 return [a,b].map(p=>[(p.x/p.w+1)*width/2,(1-p.y/p.w)*height/2]);
}
