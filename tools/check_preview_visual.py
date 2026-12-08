"""Conservative stale-pixel check, not an exact VDP1 rasterization oracle.
Opaque pixels must remain inside nearby source frames' sprite rectangles.
Two-pixel margins allow edge rasterization; masks do not prove sprite colours.
"""
import argparse,json,struct
from pathlib import Path
from PIL import Image,ImageDraw
p=argparse.ArgumentParser();p.add_argument('capture',type=Path);a=p.parse_args()
root=Path(__file__).resolve().parent.parent
suite=json.loads((root/'work/cache-test/cases.json').read_text());frames={c['name']:c for c in suite['cases']}
run=json.loads((a.capture/'result.json').read_text());diagnostics={d['frame']:d for d in run['diagnostics']}
results=[]
for shot in run['captures']:
 if shot['width']!=352:continue
 marks=diagnostics[shot['frame']]['markers']
 if not marks:continue
 raw=bytes.fromhex(marks[0]['raw']);raw=b''.join(raw[i:i+2][::-1] for i in range(0,len(raw),2))
 magic,stage,index,error,submitted=struct.unpack('>5I',raw)
 if stage!=1 or not submitted:continue
 mask=Image.new('1',(352,224));draw=ImageDraw.Draw(mask)
 for delta in range(-2,3):
  commands=bytes.fromhex(frames[f'scene_{(index+delta)%420:03d}']['commands'])
  for j in range(64,len(commands)-32,32):
   xa,ya,xb,yb,xc,yc,xd,yd=struct.unpack_from('>8h',commands,j+12)
   draw.rectangle((min(xa,xb,xc,xd)-2,min(ya,yb,yc,yd)-2,max(xa,xb,xc,xd)+2,max(ya,yb,yc,yd)+2),fill=1)
 image=Image.open(a.capture/shot['file']).convert('RGB');outside=sum(1 for rgb,inside in zip(image.getdata(),mask.getdata()) if any(rgb) and not inside)
 results.append({'emulator_frame':shot['frame'],'source_frame':index,'pixels_outside_geometry':outside})
summary={'scope':'Conservative stale-pixel check; +/-2 source frames and 2-pixel edge margins, not pixel-exact rendering','captures':results,'passed':bool(results and all(r['pixels_outside_geometry']==0 for r in results))}
(a.capture/'visual.json').write_text(json.dumps(summary,indent=2));print(json.dumps(summary,indent=2))
