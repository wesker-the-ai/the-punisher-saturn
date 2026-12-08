"""Read-only oracle: use natural MAME video/registers at the next IRQ boundary."""
import argparse,json,struct,sys
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--kit',required=True,type=Path);a=p.parse_args();sys.path.insert(0,str(a.kit/'tools'))
import cfg,cps_video,cps_tiles,video_check
root=Path(__file__).resolve().parents[1];ref=root/'work/game-objects-reference01';out=root/'work/autonomous-scroll-reference51';out.mkdir(exist_ok=True)
c=cfg.load(root/'configs/punisher.video-candidate.yaml');game=video_check.game_video(c);mapper=cps_tiles.mapper_from(c);gfx=(root/'work/video-start-01/scene/gfx.bin').read_bytes()
for i in range(31):
 frame=1292+i;ram=(ref/f'f{frame:05d}.video').read_bytes();registers=(ref/f'f{frame:05d}.regs').read_bytes();ra,rb=cps_video.regs(registers)
 assert ram==(root/f'work/scheduler-autonomous-frames/{i:04d}.video').read_bytes(),'Oracle timing mismatch'
 f=cps_video.Frame(ram,ra,rb,game,gfx,mapper);order=f.order();assert order.count(0)==1;slot=order.index(0);bg=[0xbff]*384;front=[0]*384
 for k,on in enumerate(order):
  if not on or not f.enabled(on-1):continue
  for x,(pen,index,group) in enumerate(f.scroll_line(on-1,111)):
   if pen!=15:bg[x]=index;front[x]|=int(k>slot)
   if k+1==slot and (rb[game['priority'][group]//2]>>pen)&1:front[x]=1
 (out/f'{i:04d}.background').write_bytes(struct.pack('>384H',*bg));(out/f'{i:04d}.front').write_bytes(bytes(front));(out/f'{i:04d}.regs').write_bytes(registers)
(out/'manifest.json').write_text(json.dumps({'cases':31,'y':111,'source_frames':[1292,1322],'scope':'Natural MAME state at next IRQ equals preceding native end-round video. Files are read-only comparison outputs, never injected into native RAM/registers.'},indent=2));print('Prepared 31 autonomous scroll comparison rows')
