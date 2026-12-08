"""Pack one controlled entry seed, ROM data, textures and verification hashes.
No per-frame object lists or palettes are embedded in the live image.
"""
import hashlib,json,struct
from pathlib import Path
root=Path(__file__).resolve().parent.parent;out=root/'work/live-build';out.mkdir(exist_ok=True)
raw=b''.join((out/n).read_bytes() for n in ['seed-cpu.bin','seed-page-map.bin','seed-pages.bin','seed-ram.bin','seed-video.bin']);assert len(raw)==721236
def pack(data):
 out=bytearray();literals=bytearray();i=0
 def flush():
  if literals:out.append(len(literals)-1);out.extend(literals);literals.clear()
 while i<len(data):
  n=1
  while i+n<len(data) and n<128 and data[i+n]==data[i]:n+=1
  if n>=4:flush();out.extend((0x80|n-1,data[i]));i+=n
  else:
   literals.append(data[i]);i+=1
   if len(literals)==128:flush()
 flush();return bytes(out)
def unpack(data):
 result=bytearray();i=0
 while i<len(data):
  tag=data[i];i+=1;n=(tag&127)+1
  if tag&128:result.extend(data[i:i+1]*n);i+=1
  else:result.extend(data[i:i+n]);i+=n
 return bytes(result)
compressed=pack(raw);assert unpack(compressed)==raw
previous=json.loads((root/'work/cache-test/cases.json').read_text());codes=previous['codes'];gfx=(root/'work/sprites/sprites.physical.4bpp.bin').read_bytes()
trace=(root/'work/sequence-test/resource-frame-trace.bin').read_bytes();assert len(trace)==8+420*3074
hashes=[]
for i in range(420):
 value=2166136261
 for b in trace[8+i*3074:8+(i+1)*3074]:value=((value^b)*16777619)&0xffffffff
 hashes.append(value)
assets={'preview_codes':struct.pack('>'+str(len(codes))+'I',*codes),'preview_pixels':b''.join(gfx[c*128:c*128+128] for c in codes),
 'preview_counts':struct.pack('>III',420,len(codes),1),'live_seed_packed':compressed,'live_seed_size':struct.pack('>I',len(compressed)),
 'live_expected_hashes':struct.pack('>420I',*hashes)}
asm=[]
for name,data in assets.items():
 (out/(name+'.bin')).write_bytes(data);asm+=['.section .rodata.'+name,'.balign 4','.global _'+name,'_'+name+':','.incbin "'+name+'.bin"']
(out/'assets.S').write_text('\n'.join(asm)+'\n')
(out/'assets.json').write_text(json.dumps({'scope':'Single native entry seed; live A4E4 output generation; hashes validate but do not supply frames','raw_seed_bytes':len(raw),'packed_seed_bytes':len(compressed),'raw_seed_sha256':hashlib.sha256(raw).hexdigest(),'asset_bytes':sum(map(len,assets.values()))},indent=2))
print((out/'assets.json').read_text())
