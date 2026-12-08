"""Reconstruct full cropped frames from actual native PND/cache/scroll output.
Sprites and colour tables use the existing independent capture/reference;
this is not a GPU execution or an autonomous gameplay renderer.
"""
import argparse,hashlib,json,struct,sys
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('--kit',required=True,type=Path);p.add_argument('--selector',action='store_true');p.add_argument('--report',type=Path);a=p.parse_args();sys.path.insert(0,str(a.kit/'tools'))
import cfg,cps_video,cps_tiles,cps_objects,golden_reader,video_check
root=Path(__file__).resolve().parents[1];out=root/'work/maps-test';run=root/'work/video-start-01/scene'
behavior=json.loads((root/'work/lift-test/maps_behavior.json').read_text());assert behavior['passed']
c=cfg.load(root/'configs/punisher.video-candidate.yaml');game=video_check.game_video(c);g=cps_objects.geometry(c);mapper=cps_tiles.mapper_from(c)
_,frames=video_check.read_frames(run);need={irq-2 for _,irq,_,_ in frames};_,ws,osz=golden_reader.sizes(c)
tables={n:img[ws:ws+osz] for n,_,img in golden_reader.records(run/'golden.bin',ws,osz,True) if n in need};byframe={n:irq for n,irq,_,_ in frames}
planar=(run/'gfx.bin').read_bytes();layout=struct.unpack('>6I',(out/'layout.bin').read_bytes());samples=[]
for sample in behavior['frames']:
 n=sample['frame'];plan=(out/f'f{n}.plan').read_bytes();atlas=(out/f'f{n}.pixels').read_bytes();assert len(plan)==layout[0]
 head=struct.unpack_from('>8I',plan);assert head[0]==1 and head[1]==0
 names=struct.unpack_from('>16384I',plan,layout[1]);lines=struct.unpack_from('>224I',plan,layout[2]);sx=struct.unpack_from('>4I',plan,layout[3]);sy=struct.unpack_from('>4I',plan,layout[4]);charbase=sample['char_base']//32
 if a.selector:
  from selector_registers import decode
  bank=sample['char_base']//0x40000
  regs=(root/f'work/vdp2-selector-test/f{n}.regs').read_bytes();decoded=decode(regs,bank)
  assert decoded['enabled_mask']==head[2] and decoded['scroll_x']==list(sx) and decoded['scroll_y']==list(sy)
  sx=decoded['scroll_x'];sy=decoded['scroll_y']
 base=run/'frames'/f'f{n:05d}';ra,rb=cps_video.regs(base.with_suffix('.regs').read_bytes());f=cps_video.Frame(base.with_suffix('.gfx').read_bytes(),ra,rb,game,planar,mapper)
 def pixel(plane,x,y):
  tx=(x+((lines[y] if plane==1 else sx[plane])>>16))&511;ty=(y+(sy[plane]>>16))&511
  name=names[plane*4096+(ty//8)*64+tx//8];slot=(name&0x7fff)-charbase
  assert 0<=slot<sample['cached_cells'],'Native name references outside resident cache'
  px=tx&7;py=ty&7
  if name&0x40000000:px=7-px
  if name&0x80000000:py=7-py
  value=atlas[slot*32+py*4+px//2];nibble=(value&15) if px&1 else value>>4
  return 512+((name>>16)&127)*16+((nibble+15)&15),nibble!=0
 layers=[[] for _ in range(4)]
 for y in range(224):
  for layer in range(3):
   expected=list(f.scroll_line(layer,y))[16:368]
   for x,(pen,index,group) in enumerate(expected):
    actual,opaque=pixel(layer,x,y);assert opaque==(pen!=15) and (not opaque or actual==index),(n,layer,x,y,actual,index)
    layers[layer].append((actual,opaque))
    if layer==2:
     actual,opaque=pixel(3,x,y);mask=rb[game['priority'][group]//2];wanted=pen!=15 and bool(mask>>pen&1)
     assert opaque==wanted and (not opaque or actual==index),(n,'front',x,y,actual,index)
     layers[3].append((actual,opaque))
 obj=tables[byframe[n]-2];expected=cps_video.render(f,obj,g);pal=video_check.palette(run,n)
 assert b''.join(pal[i] for i in expected)==video_check.mame_picture(run,n,384,224,'le')[2],'Existing full reference no longer matches MAME'
 enabled=f.enabled;f.enabled=lambda layer:False;sprites=cps_video.render(f,obj,g);f.enabled=enabled
 rgb=bytearray();composed=[]
 for y in range(224):
  for x in range(352):
   at=y*352+x;source=y*384+x+16;index=0xbff
   for layer in [1,2]:
    value,opaque=layers[layer][at]
    if opaque:index=value
   if sprites[source]!=0xbff:index=sprites[source]
   for layer in [3,0]:
    value,opaque=layers[layer][at]
    if opaque:index=value
   assert index==expected[source],(n,'composite',x,y,index,expected[source])
   rgb+=pal[index];composed.append(index)
 Image.frombytes('RGB',(352,224),bytes(rgb)).save(out/f'{"selector" if a.selector else "model"}-{n}.png')
 samples.append(dict(frame=n,pixels=352*224,layer_pixels=352*224*4,cached_cells=sample['cached_cells'],rgb_sha256=hashlib.sha256(rgb).hexdigest()))
 print('Native '+('SDK selector' if a.selector else 'map')+' model matched full MAME crop',n)
report={'passed':True,'frames':5,'picture_pixels_compared':5*352*224,'layer_pixels_compared':5*352*224*4,'samples':samples,'native_image_sha256':hashlib.sha256((out/'test.bin').read_bytes()).hexdigest(),'scope':'Full software reconstruction of actual SH-2 PND/cache/line-scroll output versus independent planar layer oracle and captured MAME picture. Sprite-only composition and latched colours come from existing reference captures. No VDP1/VDP2 hardware execution, live gameplay or frame-rate measurement.'}
if a.selector:
 report['selector_image_sha256']=hashlib.sha256((root/'work/vdp2-selector-test/test.bin').read_bytes()).hexdigest()
 report['actual_sdk_registers_decoded']=True
 from selector_registers import decode
 assert decode((root/'work/vdp2-selector-test/disabled.regs').read_bytes(),1)['enabled_mask']==0
 report['scope']='Full software reconstruction from SH-2 maps/cache and actual installed libyaul register-shadow output, decoded into map addresses, scroll, transparency and priorities. MAME sprite/colour reference remains host-side. No physical GPU execution, timing proof or live game integration.'
(a.report if a.report else root/('analysis/vdp2_model_55.json' if a.selector else 'analysis/maps_model_54.json')).write_text(json.dumps(report,indent=2));print(json.dumps({k:report[k] for k in ['passed','frames','picture_pixels_compared','layer_pixels_compared']}))
