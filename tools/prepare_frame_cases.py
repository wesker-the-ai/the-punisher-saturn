"""Independent host specification for the native CPS-object -> VDP1 bridge.

Uses only private command traces and packed graphics for blank-tile evidence.
The residency table is a test fixture: no VRAM upload or palette proof.
"""
import json,struct
from pathlib import Path
root=Path(__file__).resolve().parent.parent;out=root/'work/frame-test';out.mkdir(parents=True,exist_ok=True)
trace=(root/'work/sequence-test/frame-bridge-trace.bin').read_bytes()
magic,count=struct.unpack_from('>II',trace);assert magic==0x46523336 and count==420 and len(trace)==8+count*2050
gfx=(root/'work/sprites/sprites.physical.4bpp.bin').read_bytes();assert len(gfx)==0x400000
end=struct.pack('>4H',0,256,0,0xff00)
def table(entries):return (b''.join(struct.pack('>4H',*e) for e in entries)+end).ljust(2048,b'\0')
def decode(raw,fault=0,capacity=512):
 tiles=[];objects=unmapped=marker=overflow=0
 for x,y,code,attr in struct.iter_unpack('>4H',raw):
  if attr>>8==255:marker=1;break
  objects+=1
  if fault==1:unmapped+=1;continue
  width=((attr>>8)&15)+1;height=((attr>>12)&15)+1;fx=(attr>>5)&1;fy=(attr>>6)&1
  for row in range(height):
   for col in range(width):
    sx=((x+col*16)&511)-64;sy=((y+row*16)&511)-16
    if not(-16<sx<384 and -16<sy<224):continue
    physical=(code&~15)+((code+(width-1-col if fx else col))&15)+(height-1-row if fy else row)*16
    tiles.append((physical,sx,sy,attr&31,fx,fy));overflow|=len(tiles)>capacity
 return tiles,[len(tiles),objects,unmapped,marker,overflow]
raw_cases=[]
for i in range(count):
 reg=struct.unpack_from('>H',trace,8+i*2050)[0];raw=trace[10+i*2050:10+i*2050+2048]
 for screen in [0,1]:raw_cases.append(dict(name=f'scene_{i:03d}_{screen}',reg=reg,screen=screen,raw=raw,fault=0,tc=512,cc=515))
# Nonblank contiguous 2x2 block; verifies source wrapping, flips and ordering.
base=next(c for c in range(0x100,0x7f00) if c&15<14 and all(any(gfx[k*128:(k+1)*128]) for k in [c,c+1,c+16,c+17]))
one=table([(80,48,base,3)]);block=table([(64,16,base,0x1103)])
for flip in [0,32,64,96]:
 for screen in [0,1]:raw_cases.append(dict(name=f'flip_{flip}_{screen}',reg=0x9040,screen=screen,raw=table([(56,8,base,0x1103|flip),(80,48,base+1,4)]),fault=0,tc=512,cc=515))
for name,reg,screen,raw,fault,tc,cc in [
 ('unmapped',0x9000,0,one,1,512,515),('missing',0x9000,0,one,2,512,515),
 ('texture_outside',0x9000,0,one,3,512,515),('unaligned',0x9000,0,one,4,512,515),
 ('clut_outside',0x9000,0,one,5,512,515),('known_blank',0x9000,0,block,6,512,515),
 ('overlap',0x9000,0,one,7,512,515),('null_video',0x9000,0,one,8,512,515),
 ('null_map',0x9000,0,one,9,512,515),('null_resolve',0x9000,0,one,10,512,515),
 ('last_texture',0x9000,0,one,11,512,515),('last_clut',0x9000,0,one,12,512,515),
 ('mid_failure',0x9000,0,block,13,512,515),('no_marker',0x9000,0,bytes(2048),0,512,515),
 ('tile_overflow',0x9000,0,block,0,0,515),('command_overflow',0x9000,0,one,0,512,3),
 ('small_commands',0x9000,0,one,0,512,2),('bad_screen',0x9000,7,one,0,512,515),
 ('bad_buffer',0x9300,0,one,0,512,515),('buffer_tail',0x92ff,0,one,0,512,515),
 ('last_buffer',0x92f8,0,one,0,512,515),('empty',0x9000,0,table([]),0,512,515)]:
 raw_cases.append(dict(name=name,reg=reg,screen=screen,raw=raw,fault=fault,tc=tc,cc=cc))
for screen in [0,1]:raw_cases.append(dict(name=f'code_wrap_{screen}',reg=0x9000,screen=screen,raw=table([(80,48,(base&~15)+15,0x0103)]),fault=0,tc=512,cc=515))
codes=sorted({t[0] for c in raw_cases for t in decode(c['raw'])[0]});assert len(codes)<=2048 and max(codes)<32768
index={c:i for i,c in enumerate(codes)};blank={c:not any(gfx[c*128:(c+1)*128]) for c in codes}
def packed(words):return struct.pack('>16H',*(v&65535 for v in words))
clip=[0]*16;clip[0]=9;clip[10:12]=[351,223]
local=[0]*16;local[0]=10
terminal=[0]*16;terminal[0]=0x8000
empty=packed(clip)+packed(local)+packed(terminal)
raw_cases.sort(key=lambda c:c["name"].startswith("scene_"))
cases=[]
for c in raw_cases:
 fault=c['fault'];offset=(c['reg']<<8)&0x3ffff;result=[0]*12;result[0]=1;commands=empty if c['cc']>=3 else None
 if fault not in [8,9,10] and c['cc']>=3 and c['screen'] in [0,1]:
  result[1]=0x900000+offset;result[7]=3
  if offset>0x2f800:result[0]=2
  else:
   tiles,decoded=decode(c['raw'],fault,c['tc']);result[2:7]=decoded
   if not decoded[3]:result[0]=3
   elif decoded[2]:result[0]=4
   elif decoded[4]:result[0]=5
   else:
    result[0]=0;body=[];calls=0
    for code,x,y,palette,fx,fy in reversed(tiles):
     calls+=1
     if fault==2 or fault==13 and calls==3:result[0]=6;result[10]+=1;break
     if fault==6 or blank[code]:result[9]+=1;continue
     texture=0x25c10000+index[code]*128;clut=0x25c08000+palette*32
     if fault==3:texture=0x25c80000
     if fault==4:texture+=1
     if fault==5:clut=0x25bfffe0
     if fault==7:clut=texture
     if fault==11:texture=0x25c7ff80
     if fault==12:clut=0x25c7ffe0
     if not(0x25c00000<=texture<=0x25c7ff80 and 0x25c00000<=clut<=0x25c7ffe0) or texture<clut+32 and clut<texture+128:
      result[0]=7;result[10]+=1;break
     if texture&7 or clut&31:result[0]=6;result[11]+=1;break
     if len(body)+3>=c['cc']:result[0]=6;break
     sx=lambda n:n*352//384 if c['screen']==0 else n-16
     w=[2|(16 if fx else 0)|(32 if fy else 0),0,0x88,(clut>>3)&65535,(texture>>3)&65535,0x210,
        sx(x),y,sx(x+16)-1,y,sx(x+16)-1,y+15,sx(x),y+15,0,0]
     body.append(packed(w));result[8]+=1
    if not result[0]:commands=packed(clip)+packed(local)+b''.join(body)+packed(terminal);result[7]=len(body)+3
    else:result[7]=3;commands=empty
 entry={k:v for k,v in c.items() if k!='raw'};entry.update(raw=c['raw'].hex(),result=result,commands=commands.hex() if commands is not None else None,returned=0 if result[0]==0 else 0xffffffff);cases.append(entry)
suite=dict(codes=codes,blank=[int(blank[c]) for c in codes],cases=cases,scene_frames=420,screen_modes=2,physical_mapping='identity fixture, supplied callback; not a new PAL validation',resources='planned residency addresses, no upload')
(out/'cases.json').write_text(json.dumps(suite,separators=(',',':')))
print('Bridge cases',len(cases),'unique physical tiles',len(codes))
