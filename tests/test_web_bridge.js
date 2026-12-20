const fs=require('node:fs');
const assert=require('node:assert/strict');
const {WASI}=require('node:wasi');
const {buildWorldMesh}=require('../docs/world_mesh.js');
(async()=>{
const wasi=new WASI({version:'preview1',args:[],env:{}});
const wasmPath=process.argv[2]||'docs/frontline_v2.wasm';
const {instance}=await WebAssembly.instantiate(fs.readFileSync(wasmPath),{wasi_snapshot_preview1:wasi.wasiImport});
wasi.initialize(instance);const w=instance.exports;
assert.equal(w.web_init(19390901,0),1);
w.web_set_render_mode(1);w.web_key(26,1);w.web_step_and_render(1/60);w.web_key(26,0);
assert.equal(w.web_get_screen(),1);assert.equal(w.web_get_map_id ? w.web_get_map_id():4,4);
let samples=[];for(let i=0;i<240;i++) {let t=performance.now();w.web_step_and_render(1/60);samples.push(performance.now()-t);}
assert.equal(w.web_get_gpu_hdr() % 4,0);
const W=w.web_get_map_w(),H=w.web_get_map_h();
const grid=new Uint8Array(w.memory.buffer,w.web_pack_map_grid(),W*H*10);
let t=performance.now();const mesh=buildWorldMesh(grid,W,H,4);let meshMs=performance.now()-t;
assert(mesh.every(Number.isFinite));
assert(w.web_get_gpu_box_count()<=1024);assert(w.web_get_gpu_sprite_count()<=256);
assert.equal(w.web_get_fb_w(),480);assert.equal(w.web_get_fb_h(),270);
w.web_focus_lost();w.web_step_and_render(1/60);assert.equal(w.web_get_screen(),2);
samples.sort((a,b)=>a-b);
console.log(JSON.stringify({result:'PASS',wasmBytes:fs.statSync(wasmPath).size,vertices:mesh.length/12,meshBytes:mesh.byteLength,meshBuildMs:meshMs.toFixed(2),bridgeMedianMs:samples[120].toFixed(2),bridgeP95Ms:samples[228].toFixed(2),note:'CPU simulation + HUD + bridge only; excludes GPU work'},null,2));
})();
