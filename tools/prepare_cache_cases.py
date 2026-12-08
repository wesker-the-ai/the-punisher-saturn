"""Resource/transfer oracle using verified bridge packets and MAME pen colours."""
import json,struct
from pathlib import Path
root=Path(__file__).resolve().parent.parent;out=root/'work/cache-test';out.mkdir(parents=True,exist_ok=True)
previous=json.loads((root/'work/frame-test/cases.json').read_text());codes=previous['codes']
gfx=(root/'work/sprites/sprites.physical.4bpp.bin').read_bytes()
(out/'payload.bin').write_bytes(b''.join(gfx[c*128:(c+1)*128] for c in codes))
argb=(root/'work/palette-oracle-01/colors.argb').read_bytes();assert len(argb)==65536*4
rgb555=[]
for (color,) in struct.iter_unpack('>I',argb):rgb555.append(0x8000|((color>>19)&31)|(((color>>11)&31)<<5)|(((color>>3)&31)<<10))
(out/'palette.expected.bin').write_bytes(struct.pack('>65536H',*rgb555))
trace=(root/'work/sequence-test/resource-frame-trace.bin').read_bytes();magic,count=struct.unpack_from('>II',trace);assert magic==0x46523337 and count==420 and len(trace)==8+count*3074
frames=sorted([c for c in previous['cases'] if c['name'].startswith('scene_') and c['screen']==0],key=lambda c:c['name'])
empty=bytes.fromhex(next(c for c in previous['cases'] if c['name']=='empty')['commands'])
def sprite_codes(c):
 data=bytes.fromhex(c['commands']);return [codes[(struct.unpack_from('>H',data,i+8)[0]*8-0x10000)//128] for i in range(64,len(data)-32,32)]
sample=next(i for i,c in enumerate(frames) if len(set(sprite_codes(c)))>2)
cases=[]
for i in range(420):cases.append((f'scene_{i:03d}',i,i&1,0))
for fault in [1,2,3,4,5,6,7,8]:cases.insert(fault-1,(f'fault_{fault}',sample,fault&1,fault))
result=[]
for name,i,bank,fault in cases:
 at=8+i*3074;reg=struct.unpack_from('>H',trace,at)[0];raw=trace[at+2:at+2050];palette=trace[at+2050:at+3074]
 packet=bytearray.fromhex(frames[i]['commands']);base=0x25c20000+bank*0x10000;clut=0x25c10000+bank*1024
 if fault==8:clut=0x25c7fc00
 tile_keys=[];palettes=set();error=0;begin=0;returned=0;transfers=[]
 if fault in [3,4,5]:error=1;begin=0xffffffff;returned=0xffffffff;packet=bytearray(empty)
 elif fault==1:error=2;returned=0xffffffff;packet=bytearray(empty)
 elif fault==2:error=3;returned=0xffffffff;packet=bytearray(empty)
 elif fault==7:error=0;returned=0xffffffff;packet=bytearray(empty)
 elif fault==6:packet=bytearray(empty)
 else:
  for j in range(64,len(packet)-32,32):
   oldtexture,=struct.unpack_from('>H',packet,j+8);code=codes[(oldtexture*8-0x10000)//128]
   oldclut,=struct.unpack_from('>H',packet,j+6);pal=(oldclut*8-0x8000)//32
   if code not in tile_keys:tile_keys.append(code)
   palettes.add(pal)
   struct.pack_into('>H',packet,j+8,((base+tile_keys.index(code)*128)>>3)&65535)
   struct.pack_into('>H',packet,j+6,((clut+pal*32)>>3)&65535)
  if tile_keys:transfers.append(dict(kind="textures",destination=base,data=b''.join(gfx[k*128:(k+1)*128] for k in tile_keys).hex()))
  if palettes:
   colors=[0]*512
   for pal in palettes:
    for pen in range(15):colors[pal*16+pen+1]=rgb555[struct.unpack_from('>H',palette,(pal*16+pen)*2)[0]]
   transfers.append(dict(kind="cluts",destination=clut,data=struct.pack('>512H',*colors).hex()))
 result.append(dict(name=name,reg=reg,raw=raw.hex(),palette=palette.hex(),bank=bank,fault=fault,commands=packet.hex(),transfers=transfers,error=error,begin=begin,returned=returned,tiles=len(tile_keys),palette_mask=sum(1<<p for p in palettes)))
(out/'cases.json').write_text(json.dumps(dict(codes=codes,cases=result),separators=(',',':')))
print('Cache cases',len(result),'palette values',len(rgb555),'resource tiles',len(codes))
