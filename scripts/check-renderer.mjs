import assert from 'node:assert/strict';
import * as THREE from 'three';
import {SoftwareRenderer} from '../dist/software-renderer.js';
let output;
const noop=()=>{};
const ctx={setTransform:noop,fillRect:noop,createLinearGradient:()=>({addColorStop:noop}),createRadialGradient:()=>({addColorStop:noop}),save:noop,restore:noop,translate:noop,scale:noop,beginPath:noop,arc:noop,fill:noop,moveTo:noop,lineTo:noop,stroke:noop,getImageData:(_x,_y,w,h)=>({data:new Uint8ClampedArray(w*h*4),width:w,height:h}),putImageData:im=>{output=im;}};
globalThis.document={createElement:()=>({style:{},getContext:()=>ctx})};
const r=new SoftwareRenderer();r.setSize(64,64);const scene=new THREE.Scene();
const camera=new THREE.PerspectiveCamera(50,1,.1,10);camera.position.z=4;camera.lookAt(0,0,0);
// Foreground must win even when a larger background triangle is submitted last.
const fg=new THREE.Mesh(new THREE.PlaneGeometry(1.5,1.5),new THREE.MeshStandardMaterial({color:'#ff0000'}));fg.position.z=.5;scene.add(fg);
const bg=new THREE.Mesh(new THREE.PlaneGeometry(3,3),new THREE.MeshStandardMaterial({color:'#0000ff'}));scene.add(bg);
r.last=-1000;r.render(scene,camera);let k=(32*64+32)*4;assert(output.data[k]>150&&output.data[k+2]===0,'Depth occlusion must preserve foreground');
fg.visible=false;r.last=-1000;r.render(scene,camera);assert(output.data[k]===0&&output.data[k+2]>150,'Hidden foreground must reveal background');
console.log('PASS: software renderer depth and visibility checks.');
