"""Pack private native-scene traces for a bootable sprite replay (not gameplay)."""
import hashlib,json,struct
from pathlib import Path
root=Path(__file__).resolve().parent.parent
out=root/'work/preview-build';out.mkdir(parents=True,exist_ok=True)
trace=(root/'work/sequence-test/resource-frame-trace.bin').read_bytes()
magic,n=struct.unpack_from('>II',trace);assert magic==0x46523337 and n==420
codes=json.loads((root/'work/cache-test/cases.json').read_text())['codes']
assert codes==sorted(set(codes))
gfx=(root/'work/sprites/sprites.physical.4bpp.bin').read_bytes()
objects=bytearray();frames=bytearray();palettes=[]
for i in range(n):
 reg=struct.unpack_from('>H',trace,8+i*3074)[0]
 table=trace[10+i*3074:10+i*3074+2048];pal=trace[10+i*3074+2048:8+(i+1)*3074]
 assert len(pal)==1024
 if pal not in palettes:palettes.append(pal)
 size=next(j+8 for j in range(0,2048,8) if struct.unpack_from('>H',table,j+6)[0]&0xff00==0xff00)
 frames+=struct.pack('>HHIHH',reg,palettes.index(pal),len(objects),size,0)
 objects+=table[:size]
assets={'codes':struct.pack('>'+str(len(codes))+'I',*codes),'pixels':b''.join(gfx[c*128:c*128+128] for c in codes),
 'frames':frames,'objects':objects,'palettes':b''.join(palettes),'counts':struct.pack('>III',n,len(codes),len(palettes))}
asm=['.section .rodata',' .balign 4']
for name,data in assets.items():
 (out/(name+'.bin')).write_bytes(data)
 asm+=['.balign 4','.global _preview_'+name,'_preview_'+name+':','.incbin "'+name+'.bin"']
(out/'assets.S').write_text('\n'.join(asm)+'\n')
manifest={'scope':'Replay of precomputed native scene outputs, not live game logic','frames':n,'tiles':len(codes),'palettes':len(palettes),'asset_bytes':sum(map(len,assets.values())),
 'sha256':{k:hashlib.sha256(v).hexdigest() for k,v in assets.items()}}
(out/'assets.json').write_text(json.dumps(manifest,indent=2));print(json.dumps(manifest,indent=2))
