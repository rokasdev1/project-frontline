"""Deterministic three-file web release; verify compressed bytes round-trip."""
from pathlib import Path
import gzip, hashlib, json, zipfile
root=Path(__file__).resolve().parents[1]
out=root/'release';out.mkdir(exist_ok=True)
names=['index.html','world_mesh.js','frontline_v2.wasm']
report={}
with zipfile.ZipFile(out/'kill-area-web.zip','w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
 for name in names:
  data=(root/'docs'/name).read_bytes()
  info=zipfile.ZipInfo(name,(2026,1,1,0,0,0));info.compress_type=zipfile.ZIP_DEFLATED;info.external_attr=0o644<<16
  z.writestr(info,data,compresslevel=9)
  packed=gzip.compress(data,compresslevel=9,mtime=0)
  assert gzip.decompress(packed)==data
  (out/(name+'.gz')).write_bytes(packed)
  report[name]={'bytes':len(data),'gzip9':len(packed),'sha256':hashlib.sha256(data).hexdigest()}
with zipfile.ZipFile(out/'kill-area-web.zip') as z:
 for name in names:assert z.read(name)==(root/'docs'/name).read_bytes()
report['zipBytes']=(out/'kill-area-web.zip').stat().st_size
(out/'size-report.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
