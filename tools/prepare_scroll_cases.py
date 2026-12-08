"""Independent Python oracle from the supplied CPS video reference."""
import argparse,itertools,json,struct,sys
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--kit',required=True,type=Path);a=p.parse_args();sys.path.insert(0,str(a.kit/'tools'))
import cfg,cps_video,cps_tiles,video_check
root=Path(__file__).resolve().parents[1];out=root/'work/scroll-test';out.mkdir(exist_ok=True)
c=cfg.load(root/'configs/punisher.video-candidate.yaml');game=video_check.game_video(c);mapper=cps_tiles.mapper_from(c)
run=root/'work/video-start-01/scene';gfx=(run/'gfx.bin').read_bytes();cases=[]
def add(name,ram,ra,rb,y,synthetic=False,unmap=False):
 class OddMapper:
  def map(self,layer,code):return None if code&1 else mapper.map(layer,code)
 f=cps_video.Frame(ram,ra,rb,game,gfx,OddMapper() if unmap else mapper)
 bg=[0xbff]*384;front=[0]*384;order=f.order();assert order.count(0)==1;slot=order.index(0)
 layers=[]
 for layer in range(3):
  row=list(f.scroll_line(layer,y))
  layers.append([((group<<12)|index) if f.enabled(layer) else 15 for pen,index,group in row])
 for k,on in enumerate(order):
  if not on or not f.enabled(on-1):continue
  for x,(pen,index,group) in enumerate(f.scroll_line(on-1,y)):
   if pen!=15:bg[x]=index;front[x]|=int(k>slot)
   if k+1==slot and (rb[game['priority'][group]//2]>>pen)&1:front[x]=1
 folder=out/f'case{len(cases):03d}';folder.mkdir(exist_ok=True)
 (folder/'video.bin').write_bytes(ram);(folder/'regs.bin').write_bytes(struct.pack('>64H',*(ra+rb)))
 (folder/'background.bin').write_bytes(struct.pack('>384H',*bg));(folder/'front.bin').write_bytes(bytes(front))
 for layer,row in enumerate(layers):(folder/f'layer{layer}.bin').write_bytes(struct.pack('>384H',*row))
 cases.append(dict(name=name,path=str(folder.resolve()),y=y,synthetic=synthetic,unmap_odd=unmap))
for frame in [1200,1500,1800,2100,2399]:
 base=run/'frames'/f'f{frame:05d}';ram=base.with_suffix('.gfx').read_bytes();ra,rb=cps_video.regs(base.with_suffix('.regs').read_bytes())
 for y in [0,111,223]:add(f'captured_{frame}_{y}',ram,ra,rb,y)
base=run/'frames/f01800';ram=base.with_suffix('.gfx').read_bytes();ra,rb=cps_video.regs(base.with_suffix('.regs').read_bytes())
for order in itertools.permutations(range(4)):
 b=rb[:];b[0x12//2]=(b[0x12//2]&~0x3fc0)|sum(v<<(6+i*2) for i,v in enumerate(order))
 for off,value in zip(game['priority'],[0xffff,0x8000,0xaaaa,0x5555]):b[off//2]=value
 add('order_'+''.join(map(str,order)),ram,ra,b,111,True)
a2=ra[:];r2=bytearray(ram);a2[4]=0x9200;a2[0x20//2]=0x3ff;a2[0x22//2]|=1
for i in range(1024):struct.pack_into('>H',r2,0x20000+i*2,((i*37)^0x1234)&0xffff)
for y in [0,1,111,223]:add('rowscroll_'+str(y),r2,a2,rb,y,True)
a2=ra[:]
for i in range(6,12):a2[i]=0xffff
add('wrapped_scroll',ram,a2,rb,223,True)
r2=bytearray(ram)
for layer in range(3):
 off=cps_video.gfx_base(ra[1+layer],0x4000)
 for i in range(4096):
  at=off+i*4+2;attr=struct.unpack_from('>H',r2,at)[0];struct.pack_into('>H',r2,at,attr^0x60)
add('flipped_tiles',r2,ra,rb,111,True)
b=rb[:];b[0x12//2]&=~0x26;add('disabled_layers',ram,ra,b,111,True)
add('unmapped_odd_codes',ram,ra,rb,111,True,True)
(out/'cases.json').write_text(json.dumps({'cases':cases,'scope':'15 real scene scanlines plus synthetic register/map variants. Python supplied-kit renderer oracle; packed native source decoded independently from the planar ROM.'},indent=2))
print('Prepared scroll cases:',len(cases))
