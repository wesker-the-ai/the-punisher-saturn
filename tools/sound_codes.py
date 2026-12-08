"""Sound packets the game sent, from punisher_host --sound-log files.

  python tools/sound_codes.py LOG... [--out codes.json]
Prints, per code (first two bytes of the 16-byte packet at 0xF18001..1F, odd
addresses): how often, in which logs, first interrupt, and the other bytes seen.
"""
import argparse,collections,json
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('logs',nargs='+',type=Path);p.add_argument('--out',type=Path);p.add_argument('--list',type=Path,help='also write "interrupt code pan" lines per log next to it')
a=p.parse_args();codes={}
for path in a.logs:
    packets=[];cur=None
    for line in path.read_text().split('\n'):
        if not line:continue
        irq,at,v=line.split()
        if at=='stage':continue             # stage marker lines of the free run
        irq=int(irq);at=int(at,16);v=int(v,16)
        if at>=0xf18020:continue
        if at==0xf18001:cur=[irq,[None]*16];packets.append(cur)
        if cur:cur[1][(at-0xf18001)//2]=v
    for irq,b in packets:
        if b[1] is None:continue
        code=b[0]<<8|b[1];c=codes.setdefault(code,dict(count=0,logs=[],first=irq,pans=collections.Counter(),rest=collections.Counter()))
        c['count']+=1;c['pans'][b[7]]+=1;c['rest'][tuple(b[k] for k in (3,4,6,8,9,10,11,12,15))]+=1
        if path.stem not in c['logs']:c['logs'].append(path.stem)
        c['first']=min(c['first'],irq)
for code in sorted(codes):
    c=codes[code];rest=c['rest'].most_common(2)
    print(f"{code:04x} x{c['count']:<5} first {c['first']:<6} pans {len(c['pans']):<3} rest {' | '.join(' '.join(f'{x:02x}' for x in r)+f' x{n}' for r,n in rest)}  {','.join(l.replace('log-','') for l in c['logs'])}")
print(len(codes),'codes')
if a.out:a.out.write_text(json.dumps({f'{k:04x}':dict(count=c['count'],first=c['first'],logs=c['logs'],rest=[list(r) for r,_ in c['rest'].most_common(1)][0]) for k,c in sorted(codes.items())},indent=1))
