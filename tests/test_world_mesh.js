const assert = require('node:assert/strict');
const { buildWorldMesh } = require('../docs/world_mesh.js');
const W=112,H=112, cells=new Uint8Array(W*H*10);
for(let y=0;y<H;y++) for(let x=0;x<W;x++) cells.set([0,80,80,83,0,0,1,160,0,84],(y*W+x)*10);
// Solid short machinery used to suppress its ceiling entirely.
cells[(52*W+55)*10]=1; cells[(52*W+55)*10+4]=58;
const mesh=buildWorldMesh(cells,W,H,4), ceilings=new Map(), transitions=[];
for(let i=0;i<mesh.length;i+=72) {
  const q=mesh.subarray(i,i+72);
  if(q[5]===-1) ceilings.set(`${Math.floor(q[0])},${Math.floor(q[1]-1)}`,q[2]);
  if(q[8]===80 && q[2]===2.375 && q[26]===4.125) transitions.push(q);
}
for(let y=2;y<H-2;y++) for(let x=2;x<W-2;x++)
  assert.equal(ceilings.get(`${x},${y}`), x>=41&&x<=71&&y>=43&&y<=67 ? 4.125:2.375, `sealed roof ${x},${y}`);
assert.equal(transitions.length,2*(31+25),'all tall-hall perimeter edges sealed');
assert(mesh.every(Number.isFinite));
// Every upward ray from the hall, stairs and tunnel should hit the enclosure.
function rayHit(o,d) {
  for(let i=0;i<mesh.length;i+=36) {
    const a=mesh.subarray(i,i+3),b=mesh.subarray(i+12,i+15),c=mesh.subarray(i+24,i+27);
    const e1=b.map((v,k)=>v-a[k]),e2=c.map((v,k)=>v-a[k]);
    const cross=(v,w)=>[v[1]*w[2]-v[2]*w[1],v[2]*w[0]-v[0]*w[2],v[0]*w[1]-v[1]*w[0]];
    const dot=(v,w)=>v[0]*w[0]+v[1]*w[1]+v[2]*w[2];
    const h=cross(d,e2),det=dot(e1,h); if(Math.abs(det)<1e-7) continue;
    const s=o.map((v,k)=>v-a[k]),u=dot(s,h)/det; if(u<0||u>1)continue;
    const q=cross(s,e1),v=dot(d,q)/det;if(v<0||u+v>1)continue;
    if(dot(e2,q)/det>0.001)return true;
  } return false;
}
for(const o of [[56.5,55.5,.6],[68.5,49.5,1.6],[56.5,68.5,.6],[55.5,52.5,2]])
 for(let a=0;a<16;a++) for(const z of [.2,.7,1.5])
  assert(rayHit(o,[Math.cos(a*Math.PI/8),Math.sin(a*Math.PI/8),z]),`roof ray ${o} ${a} ${z}`);
console.log('PASS: 11,664 roof panels, 112 transition faces, 192 upward enclosure rays');
