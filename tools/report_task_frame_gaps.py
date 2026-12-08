"""Summarize reference changes and traced services outside a native task frame."""
import argparse,collections,json,re
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--frames',required=True,type=Path);p.add_argument('--gaps',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
manifest=json.loads((a.frames/'window.json').read_text());folders=sorted(x.parent for x in a.frames.rglob('states.json'))
assert manifest['task_frame_calls']==len(folders)
counts=collections.Counter();samples={};video=0
for before,after in zip(folders,folders[1:]):
 b0=(before/'after.ram').read_bytes();b1=(after/'before.ram').read_bytes();assert len(b0)==len(b1)==65536
 for i,(x,y) in enumerate(zip(b0,b1)):
  if x!=y:counts[i]+=1;samples.setdefault(i,[]).append([x,y])
 v0=(before/'after.video').read_bytes();v1=(after/'before.video').read_bytes();assert len(v0)==len(v1)==196608
 video+=sum(x!=y for x,y in zip(v0,v1))
report={'frames':len(folders),'ram_changed_bytes':sum(counts.values()),'video_changed_bytes':video,'addresses':{f'{i:04x}':{'transitions':counts[i],'examples':samples[i][:4]} for i in sorted(counts)}}
a.out.mkdir(parents=True,exist_ok=True)
(a.out/'task_frame_external_changes_45.json').write_text(json.dumps(report,indent=2))
interesting={0xaa6:'IRQ2 entry',0xaae:'frame counter FF5ADE',0xafa:'graphics-ready flag FF5B49',0xa806:'counter FF5BD0',0xa06:'task sleep entry',0xa12:'task sleep trap handler',0x94a:'scheduler restore'}
events=collections.Counter();unique=set();lines={};gaps=sorted(a.gaps.rglob('gap.log'))
assert json.loads((a.gaps/'window.json').read_text())['traced_gaps'] and len(gaps)>0
for file in gaps:
 for line in file.read_text().splitlines():
  match=re.match(r'^([0-9A-Fa-f]+):',line)
  if match:
   pc=int(match[1],16);unique.add(pc)
   if pc in interesting:events[pc]+=1;lines[pc]=line
trace={'scope':'Observed arcade work between task-frame captures, not native execution coverage. Counter destinations are derived from A5=FFFF8000 in these captures.','gaps':len(gaps),'unique_instruction_addresses':len(unique),'selected_events':[{'pc':f'{pc:x}','meaning':label,'observed_executions':events[pc],'trace':lines.get(pc)} for pc,label in interesting.items()]}
(a.out/'task_frame_gap_trace_45.json').write_text(json.dumps(trace,indent=2))
print('Reference transitions:',len(folders)-1,'RAM bytes:',sum(counts.values()),'video bytes:',video,'traced gaps:',len(gaps))
