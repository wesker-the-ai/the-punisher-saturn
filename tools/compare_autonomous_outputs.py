"""Compare a single-seed native run with independently captured arcade rounds.
Only the inactive IRQ working stack is excluded from work RAM comparison:
CPU frame (6), MOVEM (60), two nested logical return slots (8). It differs
with the interrupted busy-loop context under cooperative IRQ delivery.
All video RAM, task records, user stacks and other RAM remain compared.
"""
import argparse,collections,hashlib,json
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--root',required=True,type=Path);p.add_argument('--reference',required=True,type=Path);p.add_argument('--route',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
root=a.root;build=root/'work/scheduler-step-build';native=root/'work/scheduler-autonomous-frames'
suite=json.loads((build/'cases.json').read_text());seed=suite['cases'][0];base=(seed['before']['SP']+6)&65535
seed_frame=seed['before']['FRAME'];exclude_start=base-74
manifest=json.loads((a.reference/'window.json').read_text());folders=sorted(x.parent for x in a.reference.rglob('states.json'))
assert manifest['calls']==len(folders)==32
ram_bad=collections.Counter();stack_bad=collections.Counter();video_bad=0;positions=[];frames=[]
for i,folder in enumerate(folders):
 states=json.loads((folder/'states.json').read_text());frame=states['after']['FRAME'];frames.append(frame)
 assert frame==seed_frame+i and states['after']['SP']&65535==base,'Reference timing/stack boundary mismatch'
 actual=(native/f'{i:04d}.ram').read_bytes();expected=(folder/'after.ram').read_bytes();assert len(actual)==len(expected)==65536
 for off,(x,y) in enumerate(zip(actual,expected)):
  if x!=y:(stack_bad if exclude_start<=off<base else ram_bad)[off]+=1
 v0=(native/f'{i:04d}.video').read_bytes();v1=(folder/'after.video').read_bytes();assert len(v0)==len(v1)==196608
 video_bad+=sum(x!=y for x,y in zip(v0,v1))
 positions.append({'frame':frame,'native_x':int.from_bytes(actual[0x8e88:0x8e8a],'big'),'mame_x':int.from_bytes(expected[0x8e88:0x8e8a],'big')})
report={'passed':not ram_bad and video_bad==0,'cases':32,'first_frame':frames[0],'last_frame':frames[-1],'ram_bytes_compared_per_frame':65536-74,'video_bytes_compared_per_frame':196608,'ram_differing_bytes_outside_irq_stack':sum(ram_bad.values()),'video_differing_bytes':video_bad,'excluded_irq_stack':{'start':hex(0xff0000+exclude_start),'end_exclusive':hex(0xff0000+base),'bytes':74,'differing_byte_events':sum(stack_bad.values()),'differing_addresses':{hex(0xff0000+k):v for k,v in sorted(stack_bad.items())}},'unexpected_ram_addresses':{hex(0xff0000+k):v for k,v in sorted(ram_bad.items())},'positions':positions,'sha256':{'native_image':hashlib.sha256((build/'test.bin').read_bytes()).hexdigest(),'input_route':hashlib.sha256(a.route.read_bytes()).hexdigest()},'scope':'Native execution used one seed only; this read-only comparison does not inject reference states. Full video RAM and all work RAM except 74 bytes of inactive IRQ stack match independent MAME outputs. Cooperative IRQ placement changes interrupted CPU context; this does not verify general preemption, rendering/audio on Saturn, or the rest of the level.'}
a.out.write_text(json.dumps(report,indent=2));print(json.dumps({k:report[k] for k in ['passed','cases','ram_differing_bytes_outside_irq_stack','video_differing_bytes']}))
if not report['passed']:raise SystemExit('Autonomous reference mismatch; inspect report')
