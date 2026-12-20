"""Isolated scene controls on the real shipped renderer."""
from pathlib import Path
html=Path('docs/index.html').read_text().replace('world_mesh.js','../docs/world_mesh.js').replace("fetch('frontline_v2.wasm?v=solo1'", "fetch('qa.wasm'")
html=html.replace('  boot();', '''
  const controls=document.createElement('div');controls.style.cssText='position:fixed;bottom:0;right:0;z-index:99;background:#111';
  function button(name,action){const b=document.createElement('button');b.textContent=name;b.onclick=action;controls.append(b);}
  for(const [i,n] of ['Signals','Cold Storage','Rail Depot','Reactor','Maintenance'].entries())button(n,()=>wasm.qa_scene(i));
  button('Fire',()=>{wasm.web_mouse_btn(0,1);setTimeout(()=>wasm.web_mouse_btn(0,0),250)});
  let aim=false;button('Aim',()=>{aim=!aim;wasm.web_mouse_btn(2,aim?1:0)});
  button('Minigun',()=>wasm.qa_weapon(3));button('Rocket',()=>wasm.qa_weapon(4));
  document.body.append(controls);boot();''')
Path('build/qa.html').write_text(html)
