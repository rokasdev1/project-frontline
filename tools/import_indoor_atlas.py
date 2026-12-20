#!/usr/bin/env python3
"""Import the user's numbered sheets. Offline stdlib packer; no runtime dependencies."""
from pathlib import Path
import sys,re,json,struct,zlib,hashlib,subprocess,tempfile
sys.path.insert(0,str(Path(__file__).parent))
from pack_atlas import load_bmp_rgb,quantize_tile_128
ROOT=Path(__file__).resolve().parents[1]
# Four materials + four equipment surfaces per base. Reuse 40 existing slots.
SELECTION=[(3,[0,4,6,1],4,[10,0,15,7]),(5,[0,4,6,13],6,[4,11,3,1]),(7,[0,4,12,1],8,[4,10,15,0]),(9,[0,4,12,2],10,[13,0,11,7]),(1,[0,4,6,1],2,[0,13,4,7])]
def compress(data):
    # LZSS: literal runs <=128, matches length 3..130 / distance 1..65535.
    out=bytearray();lits=bytearray();table={};i=0
    def flush():
        if lits:out.append(len(lits)-1);out.extend(lits);lits.clear()
    while i<len(data):
        key=data[i:i+3];candidates=table.get(key,[]);best=0;distance=0
        for j in reversed(candidates[-24:]):
            if i-j>65535:continue
            n=0
            while n<130 and i+n<len(data) and data[j+n]==data[i+n]:n+=1
            if n>best:best=n;distance=i-j
        n=best if best>=4 else 1
        if best>=4:flush();out.extend([128+best-3,distance&255,distance>>8])
        else:
            lits.append(data[i])
            if len(lits)==128:flush()
        for k in range(n):
            kk=data[i+k:i+k+3];lst=table.setdefault(kk,[]);lst.append(i+k)
            if len(lst)>32:del lst[:-24]
        i+=n
    flush();return bytes(out)
def decompress(data):
    out=bytearray();i=0
    while i<len(data):
        c=data[i];i+=1
        if c<128:out.extend(data[i:i+c+1]);i+=c+1
        else:
            d=data[i]|data[i+1]<<8;i+=2
            for _ in range((c&127)+3):out.append(out[-d])
    return bytes(out)
def main():
    art=ROOT/'art';art.mkdir(exist_ok=True)
    shared=art/'shared_sprites.z'
    if not shared.exists():
        s=(ROOT/'src/core/atlas_data.h').read_text();p=s[s.index('ATLAS_PAL'):s.index('ATLAS_IDX')];pal=[int(x,16) for x in re.findall(r'0x[0-9A-Fa-f]+',p)]
        idx=s[s.index('= {',s.index('ATLAS_IDX'))+3:s.rindex('};')];indices=list(map(int,re.findall(r'\b\d+\b',idx)))
        raw=bytearray()
        for t in range(96):raw.extend(struct.pack('<16H',*pal[t*16:t*16+16]));raw.extend(bytes(indices[t*8192:(t+1)*8192]))
        shared.write_bytes(zlib.compress(raw,9))
    raw=zlib.decompress(shared.read_bytes());tiles=[];dims=[]
    for t in range(96):tiles.append((list(struct.unpack_from('<16H',raw,t*8224)),raw[t*8224+32:(t+1)*8224]));dims.append(128)
    folder=Path(sys.argv[1]) if len(sys.argv)>1 else Path('/Volumes/External SSD/graphics')
    sheets={};manifest=[]
    for n in range(1,11):
        src=folder/f'{n}.jpeg'
        with tempfile.NamedTemporaryFile(suffix='.bmp') as f:
            subprocess.run(['sips','-z','512','512','-s','format','bmp',str(src),'--out',f.name],check=True,stdout=subprocess.DEVNULL)
            _,_,sheets[n]=load_bmp_rgb(f.name)
        manifest.append({'sheet':n,'sha256':hashlib.sha256(src.read_bytes()).hexdigest()})
    for theme,(s1,a,s2,b) in enumerate(SELECTION):
        base=theme*8 if theme<4 else 80
        for k,(sn,tile) in enumerate([(s1,x) for x in a]+[(s2,x) for x in b]):
            img=sheets[sn];ox=(tile%4)*128;oy=(tile//4)*128
            pix=[img[oy+y][ox+x] for y in range(128) for x in range(128)]
            pal,packed=quantize_tile_128(pix)
            # Preserve major shapes; 64px materials, 128px shared weapons/guards.
            small=[]
            for y in range(64):
                for x in range(64):
                    z=(y*2)*128+x*2;v=packed[z//2];small.append((v>>(4*(z&1)))&15)
            data=bytes(small[i]|small[i+1]<<4 for i in range(0,len(small),2))
            tiles[base+k]=(pal,data);dims[base+k]=64
            manifest.append({'slot':base+k,'theme':theme,'sheet':sn,'tile':tile,'dimension':64})
    # No outdoor scenery, friendly faction, bomber, portrait or vehicle art in solo mode.
    for t in [33,34,35,36,38,48,49,50,51,56,57,58,59,60,61,62,63,78,79]:
        tiles[t]=([0xF81F]+[0]*15,bytes(dims[t]*dims[t]//2))
    stream=bytearray();offset=[]
    for (_,data) in tiles:offset.append(len(stream));stream.extend(data)
    packed=compress(bytes(stream));assert decompress(packed)==stream
    h=['#ifndef FRONTLINE_ATLAS_DATA_H','#define FRONTLINE_ATLAS_DATA_H','#include <stdint.h>','#define ATLAS_TILE_COUNT 96']
    def arr(name,typ,vals,fmt=str):
        h.append(f'static const {typ} {name}[{len(vals)}] = {{')
        for i in range(0,len(vals),32):h.append(','.join(fmt(v) for v in vals[i:i+32])+',')
        h.append('};')
    arr('ATLAS_PAL','uint16_t',[c for pal,_ in tiles for c in pal],hex)
    arr('ATLAS_DIM','uint8_t',dims);arr('ATLAS_OFFSET','uint32_t',offset)
    arr('ATLAS_LZ','uint8_t',packed);h+=['#endif']
    (ROOT/'src/core/atlas_data.h').write_text('\n'.join(h)+'\n')
    (art/'manifest.json').write_text(json.dumps({'sources':manifest,'unpacked_indices':len(stream),'packed_indices':len(packed),'material_resolution':64,'sprite_resolution':128},indent=2))
    print(f'Atlas: {len(stream):,} index bytes -> {len(packed):,} LZ bytes; 40 materials / 56 shared tiles')
if __name__=='__main__':main()
