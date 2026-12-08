"""Which sound codes each effect set needs, from punisher_host --sound-log files
of whole games (free run with --free-fuzz; the log carries "IRQ stage V" lines:
V = 0x100 if the playing flag FF5B40 is set, plus the stage number FF5BB9).

  python tools/sound_sets.py LOG... --out sets.json

The rule is the one saturn/boot_main.c applies (sound sets): playing and stage
0..5 -> set stage+1; stage 7 (bonus) -> the set that is loaded; anything else
(attract, demonstration, what follows the ending) -> set 0. A new value
counts once it has lasted 8 interrupts. A code used in three or more of the
stage sets goes into all of them (sounds of the players, weapons, pick-ups: a
run that did not use one in a stage could have).
"""
import argparse,collections,json
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('logs',nargs='+',type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--hold',type=int,default=8)
a=p.parse_args();sets=collections.defaultdict(collections.Counter)
def wanted(v,now):
    stage=v&0xff
    if v&0x100 and stage<=5:return stage+1
    if v&0x100 and stage==7:return now
    return 0
for path in a.logs:
    cur={};now=0;pending=None;value=0
    for line in path.read_text().split('\n'):
        if not line:continue
        irq,at,v=line.split();irq=int(irq)
        if pending and irq>=pending[0]:now=pending[1];pending=None
        if at=='stage':
            value=int(v,16);w=wanted(value,now);pending=(irq+a.hold,w) if w!=now else None;continue
        at=int(at,16)
        if at>=0xf18020:continue
        cur[at]=int(v,16)
        if at==0xf1801f:
            code=cur.get(0xf18001,0)<<8|cur.get(0xf18003,0)
            if code<0xff00:sets[now][f'{code:04x}']+=1
stages=[s for s in sets if s]
for code in sorted({c for s in stages for c in sets[s]}):
    if sum(code in sets[s] for s in stages)>=3:
        for s in stages:sets[s][code]+=0
out={str(s):sorted(sets[s]) for s in sorted(sets)}
a.out.write_text(json.dumps(out,indent=1))
for s in sorted(sets):print('set',s,len(sets[s]),'codes')
print('all',len({c for s in sets for c in sets[s]}))
