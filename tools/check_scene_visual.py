"""Compare Saturn scene captures against the independently checked CPS composition.
Comparison is exact at RGB555 precision, before differing RGB888 expansion rules.
"""
import argparse,json
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('capture',type=Path);p.add_argument('--expect-failure',action='store_true');a=p.parse_args()
root=Path(__file__).resolve().parent.parent;metadata=json.loads((root/'work/scene-build/assets.json').read_text());results=[]
for i,scene in enumerate(metadata['scenes']):
 actual=Image.open(a.capture/f'scene-{i}.png').convert('RGB');expected=Image.open(root/f'work/scene-build/expected-{scene["frame"]}.png').convert('RGB')
 assert actual.size==expected.size==(352,224)
 x,y=actual.tobytes(),expected.tobytes();changed=sum(any((x[j+k]>>3)!=(y[j+k]>>3) for k in range(3)) for j in range(0,len(x),3))
 results.append({'scene':i,'arcade_frame':scene['frame'],'pixels':352*224,'changed_rgb555_pixels':changed})
summary={'scope':'Exact RGB555 pixel comparison of frozen scene graphics; does not validate game logic or physical Saturn','scenes':results,'pixels_compared':5*352*224,'passed':all(r['changed_rgb555_pixels']==0 for r in results)}
(a.capture/'visual.json').write_text(json.dumps(summary,indent=2));print(json.dumps(summary,indent=2))
if summary['passed']==a.expect_failure:raise SystemExit(1)
