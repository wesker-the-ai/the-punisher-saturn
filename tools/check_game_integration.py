"""Check actual Saturn-core state and scanout against independent references."""
import argparse,json,struct,sys,hashlib
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('--capture',required=True,type=Path);p.add_argument('--kit',required=True,type=Path);p.add_argument('--hud-safe',action='store_true');p.add_argument('--hud-compact',action='store_true');a=p.parse_args();sys.path.insert(0,str(a.kit/'tools'))
import cfg,cps_video,cps_tiles,cps_objects,video_check
root=Path(__file__).resolve().parents[1];r=json.loads((a.capture/'result.json').read_text());assert r['passed'] and r['recorded_ticks']==32
c=cfg.load(root/'configs/punisher.video-candidate.yaml');game=video_check.game_video(c);mapper=cps_tiles.mapper_from(c);geometry=cps_objects.geometry(c);planar=(root/'work/video-start-01/scene/gfx.bin').read_bytes()
references=sorted(x.parent for x in (root/'work/scheduler-autonomous-reference02').rglob('states.json'));assert len(references)==32
samples=[];pixel_total=0;bad_pixels=0
for i,reference in enumerate(references):
 folder=a.capture/f'{i:04d}';ram=(folder/'ram.bin').read_bytes();video=(folder/'video.bin').read_bytes();regs=(folder/'regs.bin').read_bytes();cpu=(folder/'cpu.bin').read_bytes();objects=(folder/'objects.bin').read_bytes();palette=(folder/'palette.bin').read_bytes()
 # Full 64 KiB must match the earlier same-cooperative-runtime SH-2 run.
 assert ram==(root/f'work/scheduler-autonomous-frames/{i:04d}.ram').read_bytes(),f'Native runtime RAM changed at tick {i}'
 assert video==(root/f'work/scheduler-autonomous-frames/{i:04d}.video').read_bytes(),f'Native runtime video changed at tick {i}'
 assert regs==(root/f'work/scheduler-autonomous-frames/{i:04d}.regs').read_bytes(),f'Native runtime registers changed at tick {i}'
 expected=(reference/'after.ram').read_bytes();assert ram[:0x5060]==expected[:0x5060] and ram[0x50aa:]==expected[0x50aa:],f'Independent MAME RAM changed at tick {i}'
 assert video==(reference/'after.video').read_bytes(),f'Independent MAME video changed at tick {i}'
 states=json.loads((reference/'states.json').read_text())['after'];values=[states[f'D{n}'] for n in range(8)]+[states[f'A{n}'] for n in range(7)]+[states['SP']]+[int(bool(states['SR']&m)) for m in [4,8,1,2,16]]
 assert cpu==struct.pack('>21I',*values),f'Native logical CPU differs from MAME at tick {i}'
 assert objects==(root/f'work/game-objects-reference01/f{1291+i:05d}.obj').read_bytes(),f'Object latch tick {i}'
 source=(references[0]/'before.video').read_bytes() if i==0 else (root/f'work/scheduler-autonomous-frames/{i-1:04d}.video').read_bytes()
 assert palette==source[0x14000:0x15800],f'Palette latch tick {i}'
 ra,rb=cps_video.regs(regs);f=cps_video.Frame(video,ra,rb,game,planar,mapper)
 if a.hud_safe or a.hud_compact:
  if a.hud_compact:
   from hud_layout58 import compact_rows
   compact=compact_rows(f)
  original=f.scroll_line
  def scroll_line(layer,y):
   row=list(original(layer,y))
   if layer==0:
    if a.hud_compact:
     row[16:368]=compact[y];return iter(row)
    source=row[:]
    gaps=range(224,256) if y>=8 else list(range(128,144))+list(range(240,256))
    assert all(source[x][0]==15 for x in gaps),f'HUD remap would discard opaque content at y={y}'
    for x in range(352):row[x+16]=source[x if x<(128 if y<8 else 224) else x+32 if x>=224 else x+16]
   return iter(row)
  f.scroll_line=scroll_line
 pixels=cps_video.render(f,objects,geometry)
 colors=[]
 for at in range(0,6144,2):
  raw=int.from_bytes(palette[at:at+2],'big');light=15+2*(raw>>12);colors.append(tuple((((raw>>shift)&15)*17*light//45)>>3 for shift in [8,4,0]))
 actual=Image.open(a.capture/f'tick-{i:02d}.png').convert('RGB');assert actual.size==(352,224),actual.size
 data=actual.tobytes();expected_rgb=bytearray();different=0
 for y in range(224):
  for x in range(352):
   wanted=colors[pixels[y*384+x+16]];at=(y*352+x)*3
   different+=int(any((data[at+k]>>3)!=wanted[k] for k in range(3)))
   expected_rgb.extend((v<<3)|(v>>2) for v in wanted)
 Image.frombytes('RGB',(352,224),bytes(expected_rgb)).save(a.capture/f'expected-{i:02d}.png')
 bad_pixels+=different;pixel_total+=352*224
 samples.append(dict(tick=i,x=int.from_bytes(ram[0x8e88:0x8e8a],'big'),different_pixels=different))
 print('Checked actual Saturn tick',i,'different pixels',different,flush=True)
report={'passed':bad_pixels==0,'native_steps':32,'full_ram_bytes_compared_per_step':65536,'independent_mame_ram_bytes_per_step':65462,'excluded_mame_irq_stack_bytes':74,'video_bytes_compared_per_step':196608,'logical_cpu_bytes_per_step':84,'picture_pixels_compared':pixel_total,'different_pixels':bad_pixels,'samples':samples,'missed_safe_windows':max(item['game'][7] for item in r['records']),'scope':'Actual Saturn core executes CD-loaded sparse ROM pages, native compiled game and real VDP1/VDP2. Target RAM/video/logical CPU and device latches match independent MAME references; scanout compared with independent planar CPS renderer of those verified latched inputs. No physical-console result, clean boot, free controller or full level.'}
report['passed']=report['passed'] and report['missed_safe_windows']==0
report['hud_safe']=a.hud_safe
report['hud_compact']=a.hud_compact
if a.hud_compact:report['scope']+=' Independent compact-HUD mapping: native faces/names/clock/scores, bars 144 to 120, scores in top row; scenery and sprites remain at native scale.'
if a.hud_safe:report['scope']+=' Scroll1 HUD is repositioned at native scale, preserving life bar and TIME. Top score stays centred. Discarded gaps are checked transparent in every reference. Other layers retain the original centre crop.'
(a.capture/'verification.json').write_text(json.dumps(report,indent=2));print(json.dumps({k:report[k] for k in ['passed','native_steps','different_pixels','missed_safe_windows']}))
if not report['passed']:raise SystemExit(1)
