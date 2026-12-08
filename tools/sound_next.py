"""Which music comes next: a table for the Saturn version to put the CD drive at the
start of the track before the game asks for it (saturn/punisher_sound.c, cue).

  python tools/sound_next.py LOG... --codes punisher_test_data.h --out DIR/punisher_cue_data.h

LOG: punisher_host --sound-log files of whole games (as tools/sound_sets.py reads
them). --codes: the header build_boot.py writes for the sound test; its
punisher_test_music list says which codes are musics.
after[prev] = the music most often asked for after music prev (0xffff: none yet,
from reset), kept only when it is so three times out of four; first[set] = the first music after the effect set changes to set
(set = stage + 1, the rule of sound_sets.py). Prints the share of each choice.
"""
import argparse,collections,re
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('logs',nargs='+',type=Path);p.add_argument('--codes',required=True,type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--hold',type=int,default=8)
a=p.parse_args()
m=re.search(r'punisher_test_music\[[^=]*=\s*\{([^}]*)\}',a.codes.read_text());musics={int(x,0) for x in m.group(1).split(',')}
after=collections.defaultdict(collections.Counter);first=collections.defaultdict(collections.Counter)
def wanted(v,now):
    stage=v&0xff
    if v&0x100 and stage<=5:return stage+1
    if v&0x100 and stage==7:return now
    return 0
for path in a.logs:
    cur={};now=0;pending=None;last=0xffff;fresh=None
    for line in path.read_text().split('\n'):
        if not line:continue
        irq,at,v=line.split();irq=int(irq)
        if pending and irq>=pending[0]:
            now=pending[1];pending=None;fresh=now
        if at=='stage':
            w=wanted(int(v,16),now);pending=(irq+a.hold,w) if w!=now else None;continue
        at=int(at,16)
        if at>=0xf18020:continue
        cur[at]=int(v,16)
        if at==0xf1801f:
            code=cur.get(0xf18001,0)<<8|cur.get(0xf18003,0)
            if code in musics:
                if code!=last:after[last][code]+=1
                if fresh:first[fresh][code]+=1
                fresh=None;last=code
rows=[]
for prev in sorted(after):
    code,n=after[prev].most_common(1)[0];total=sum(after[prev].values())
    if n*4>=total*3:rows.append((prev,code))   # only what is nearly always so: a wrong guess is a seek for nothing
    print(f'after {prev:04x}: {code:04x} {n}/{total}',dict((f'{k:04x}',c) for k,c in after[prev].items()))
firsts=[0xffff]*8
for s in sorted(first):
    code,n=first[s].most_common(1)[0];firsts[s]=code;print(f'set {s}: {code:04x} {n}/{sum(first[s].values())}')
a.out.write_text('/* Made by tools/sound_next.py from recorded games: the music that usually comes next. */\n'
    f'#define PUNISHER_CUE_ROWS {len(rows)}u\nstatic const uint16_t punisher_cue_after[PUNISHER_CUE_ROWS][2]={{'+','.join(f'{{0x{x:04x},0x{y:04x}}}' for x,y in rows)+'};\n'
    'static const uint16_t punisher_cue_first[8]={'+','.join(f'0x{x:04x}' for x in firsts)+'};\n')
