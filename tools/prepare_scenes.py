"""Private first-level scene fixtures: separate VDP2 planes and VDP1 resources.
Snapshots validate graphics; they do not supply a game simulation.
"""
import argparse,json,struct,sys
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('--kit',required=True,type=Path);a=p.parse_args();sys.path.insert(0,str(a.kit/'tools'))
import cfg,cps_video,cps_tiles,cps_objects,golden_reader,video_check
root=Path(__file__).resolve().parent.parent;out=root/'work/scene-build';out.mkdir(parents=True,exist_ok=True)
run=root/'work/video-start-01/scene';c=cfg.load(root/'configs/punisher.video-candidate.yaml');game=video_check.game_video(c);g=cps_objects.geometry(c);mapper=cps_tiles.mapper_from(c)
_,frames=video_check.read_frames(run);need={irq-2 for _,irq,_,_ in frames};_,ws,osz=golden_reader.sizes(c)
tables={n:img[ws:ws+osz] for n,_,img in golden_reader.records(run/'golden.bin',ws,osz,True) if n in need}
planar=(run/'gfx.bin').read_bytes();packed=(root/'work/sprites/sprites.physical.4bpp.bin').read_bytes()
empty=bytes(6)+b'\xff\x00'+bytes(2040);blobs=[];metadata=[]
for number,irq,_,_ in frames:
 base=run/'frames'/f'f{number:05d}';ram=base.with_suffix('.gfx').read_bytes();ra,rb=cps_video.regs(base.with_suffix('.regs').read_bytes());f=cps_video.Frame(ram,ra,rb,game,planar,mapper);obj=tables[irq-2]
 order=f.order();assert order.count(0)==1;slot=order.index(0)
 bg=cps_video.render(f,empty,g);full=cps_video.render(f,obj,g);mask=[False]*(384*224)
 if slot and order[slot-1]:
  layer=order[slot-1]-1
  if f.enabled(layer):
   priorities=[f.reg_b(x) if x>=0 else 0 for x in game['priority']]
   for y in range(224):
    for x,(pen,index,group) in enumerate(f.scroll_line(layer,y)):mask[y*384+x]=bool((priorities[group]>>pen)&1)
 for layer in order[slot+1:]:
  if layer and f.enabled(layer-1):
   for y in range(224):
    for x,(pen,index,group) in enumerate(f.scroll_line(layer-1,y)):
     if pen!=15:mask[y*384+x]=True
 enabled=f.enabled;f.enabled=lambda layer:False;sprites=cps_video.render(f,obj,g);f.enabled=enabled
 recomposed=[bg[i] if mask[i] or sprites[i]==cps_video.BACKGROUND else sprites[i] for i in range(len(bg))]
 assert recomposed==full,'Layer split differs from reference renderer'
 pal=video_check.palette(run,number)
 assert b''.join(pal[i] for i in full)==video_check.mame_picture(run,number,384,224,'le')[2],'Reference differs from captured arcade picture'
 colors=[0x8000|(v[0]>>3)|((v[1]>>3)<<5)|((v[2]>>3)<<10) for v in pal]
 planes=[bytearray(512*256*2),bytearray(512*256*2)]
 expected=bytearray()
 for y in range(224):
  for x in range(352):
   src=y*384+x+16;at=(y*512+x)*2
   struct.pack_into('>H',planes[0],at,colors[bg[src]])
   if mask[src]:struct.pack_into('>H',planes[1],at,colors[bg[src]])
   v=colors[full[src]];expected+=bytes((((v&31)<<3)|((v&31)>>2),(((v>>5)&31)<<3)|(((v>>5)&31)>>2),(((v>>10)&31)<<3)|(((v>>10)&31)>>2)))
 Image.frombytes('RGB',(352,224),bytes(expected)).save(out/f'expected-{number}.png')
 codes=sorted({t.code for t,on in cps_objects.tiles(obj,g,lambda x:mapper.map('sprites',x)) if on})
 payload=b''.join(packed[k*128:k*128+128] for k in codes)
 # Layout: fixed header, 2 RGB555 bitmaps, object table, raw and latched sprite palettes, codes, packed tiles.
 blob=struct.pack('>4I',0x53434e31,number,len(codes),0)+b''.join(planes)+obj+ram[0x14000:0x14400]+struct.pack('>512H',*colors[:512])+struct.pack('>'+str(len(codes))+'I',*codes)+payload
 assert len(blob)<768*1024;blobs.append(blob)
 metadata.append(dict(frame=number,tiles=len(codes),bytes=len(blob),layer_order=order,overlay_pixels=sum(mask),reference_exact=True))
header=bytearray(2048);struct.pack_into('>2I',header,0,0x53433431,len(blobs));data=header;sector=1
for i,blob in enumerate(blobs):
 struct.pack_into('>2I',data,8+i*8,sector,len(blob));data+=blob+bytes((-len(blob))%2048);sector=len(data)//2048
(out/'SCENES.BIN').write_bytes(data)
(out/'assets.S').write_text('.section .rodata\n.balign 4\n.global _scene_count\n_scene_count: .long '+str(len(blobs))+'\n')
(out/'assets.json').write_text(json.dumps({'scope':'5 frozen first-level CPS snapshots, separated background/occlusion bitmaps and original sprite objects; not live gameplay','crop_x':16,'width':352,'height':224,'scenes':metadata},indent=2));print((out/'assets.json').read_text())
