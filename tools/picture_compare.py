"""Compare the PC picture reference (punisher_host --picture-dir) with MAME
snapshots of the same route (tools/route_view.py --snap N).

Snapshot k (0-based) is MAME frame (k+1)*N; the interrupt of that frame is
frame-82 in the recordings. The reference is written for interrupts
frame-82-1, frame-82 and frame-82+1, so the alignment is measured, not
assumed.

  python tools/picture_compare.py --snaps DIR --pictures DIR --snap 100 [--out FILE] [--save-diff DIR]
"""
import argparse,json
from pathlib import Path
from PIL import Image,ImageChops
p=argparse.ArgumentParser()
p.add_argument('--snaps',required=True,type=Path);p.add_argument('--pictures',required=True,type=Path)
p.add_argument('--snap',type=int,default=100);p.add_argument('--out',type=Path);p.add_argument('--save-diff',type=Path)
a=p.parse_args()
snaps=sorted(a.snaps.rglob('*.png'));rows=[];totals={-1:0,0:0,1:0};exact={-1:0,0:0,1:0}
for k,path in enumerate(snaps):
    mame=Image.open(path).convert('RGB')
    if mame.size!=(384,224):raise SystemExit(f'{path}: unexpected size {mame.size}')
    row=dict(snapshot=path.name,frame=(k+1)*a.snap)
    for d in (-1,0,1):
        irq=(k+1)*a.snap-82+d;f=a.pictures/f'irq-{irq:05d}.rgb';bad=a.pictures/f'irq-{irq:05d}-bad.rgb'
        if bad.exists():f=bad;row['layer_control_rejected']=True
        if not f.exists():row[d]=None;continue
        ours=Image.frombytes('RGB',(384,224),f.read_bytes())
        diff=ImageChops.difference(mame,ours).convert('L').point(lambda v:255 if v else 0)
        n=sum(1 for v in diff.getdata() if v);row[d]=n;totals[d]+=n;exact[d]+=n==0
        if a.save_diff and d==0 and n:
            a.save_diff.mkdir(parents=True,exist_ok=True)
            sheet=Image.new('RGB',(384*3,224));sheet.paste(mame,(0,0));sheet.paste(ours,(384,0));sheet.paste(diff.convert('RGB'),(768,0))
            sheet.save(a.save_diff/f'{path.stem}-irq{irq}.png')
    rows.append(row)
result=dict(snapshots=len(snaps),pixels_each=384*224,
    identical_by_offset={str(d):exact[d] for d in exact},different_pixels_by_offset={str(d):totals[d] for d in totals},
    not_identical_at_offset_0=[r for r in rows if r.get(0)])
if a.out:a.out.write_text(json.dumps(dict(result,rows=rows),indent=1))
short=dict(result);short['not_identical_at_offset_0']=[(r['frame'],r[0]) for r in result['not_identical_at_offset_0']][:60]
print(json.dumps(short))
