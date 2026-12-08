"""Cell pixel oracle from the supplied planar CPS renderer, not packed data."""
import argparse,json,struct,sys
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--kit',required=True,type=Path);a=p.parse_args();sys.path.insert(0,str(a.kit/'tools'))
import cfg,cps_video,cps_tiles,video_check
root=Path(__file__).resolve().parents[1];out=root/'work/cells-test';out.mkdir(exist_ok=True)
run=root/'work/video-start-01/scene';gfx=(run/'gfx.bin').read_bytes();config=cfg.load(root/'configs/punisher.video-candidate.yaml');game=video_check.game_video(config);mapper=cps_tiles.mapper_from(config)
fixtures=[]
for n in [1200,1500,1800,2100,2399]:
 b=run/'frames'/f'f{n:05d}';ra,rb=cps_video.regs(b.with_suffix('.regs').read_bytes());fixtures.append((str(n),b.with_suffix('.gfx').read_bytes(),ra,rb,False,False))
_,ram,ra,rb,_,_=fixtures[2]
for name,modify,unmap,front in [('flips',0x60,False,False),('palette',3,False,False),('unmapped',0,True,False),('filtered',0,False,True)]:
 r=bytearray(ram)
 if modify:
  for layer in range(3):
   base=cps_video.gfx_base(ra[1+layer],0x4000)
   for i in range(4096):
    at=base+i*4+2;attr=struct.unpack_from('>H',r,at)[0]
    attr=attr^0x60 if name=='flips' else (attr&~31)|((attr+3)&31)
    struct.pack_into('>H',r,at,attr)
 fixtures.append((name,r,ra,rb,unmap,front))
cases=[]
class OddMapper:
 def map(self,layer,code):return None if code&1 else mapper.map(layer,code)
for name,ram,ra,rb,unmap,front in fixtures:
 f=cps_video.Frame(ram,ra,rb,game,gfx,OddMapper() if unmap else mapper)
 def expected(layer,col,row):
  sub=1<<layer;col&=64*sub-1;row&=64*sub-1;index=cps_video.scan(layer,col//sub,row//sub)
  px,colour,group=f.tile(layer,index);attr=f.word(cps_video.gfx_base(ra[1+layer],0x4000)+index*4+2)
  mask=rb[game['priority'][group]//2] if front else 0x7fff
  assert not mask&0x8000
  pens=[15 if px is None else px[(row%sub)*8+y][(col%sub)*8+x] for y in range(8) for x in range(8)]
  pens=[p if mask>>p&1 else 15 for p in pens]
  return dict(pixels=[colour+p for p in pens],attributes=(((attr>>6)&1)<<31)|(((attr>>5)&1)<<30)|((colour//16-32)<<16))
 requests=[];rects=[]
 for layer in range(3):
  for row in [0,1,2,3,255]:
   for col in [0,1,2,3,63,255]:requests.append(dict(layer=layer,col=col,row=row,**expected(layer,col,row)))
  for vy in [0,111,223]:
   sx=ra[6+2*layer];sy=ra[7+2*layer];size=(8<<layer)*64
   if layer==1 and ra[0x22//2]&1:sx+=f.word(cps_video.gfx_base(ra[4],0x800)+2*((vy+16+ra[0x20//2])&1023))
   for vx in [0,48,96,144,192,240,288,336,383]:
    col=((sx+64+vx)%size)//8;row=((sy+16+vy)%size)//8
    requests.append(dict(layer=layer,col=col,row=row,**expected(layer,col,row)))
  sx=ra[6+2*layer];sy=ra[7+2*layer]
  if layer==1 and ra[0x22//2]&1:sx+=f.word(cps_video.gfx_base(ra[4],0x800)+2*((16+ra[0x20//2])&1023))
  col=(sx+64)//8;row=(sy+16)//8
  rects.append(dict(layer=layer,col=col,row=row,cells=[expected(layer,col+x,row+y) for y in range(3) for x in range(4)]))
 folder=out/name;folder.mkdir(exist_ok=True);(folder/'video.bin').write_bytes(ram);(folder/'regs.bin').write_bytes(struct.pack('>64H',*(ra+rb)))
 cases.append(dict(name=name,path=str(folder.resolve()),unmap=unmap,front=front,requests=requests,rects=rects))
(out/'cases.json').write_text(json.dumps({'fixtures':cases},indent=2));print('Prepared cell fixtures:',len(cases),'cells:',sum(len(c['requests'])+36 for c in cases))
