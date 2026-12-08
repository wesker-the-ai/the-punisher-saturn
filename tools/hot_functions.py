"""Which translated functions run most, from host profiles.

Input: lifted_mem.c (to know which 68000 instructions each function holds)
and one or more profiles written by punisher_host --profile (address,
executions). Output: the functions that together account for --share of the
executed instructions, most executed first, one address per line; and a
summary with what they are in the console build if --nm is given
(sh-elf-nm -n of a boot.elf).

  python tools/hot_functions.py --lift LIFTED.c --profile P [--profile P]... --share 0.9 --out FILE [--nm NM.txt]
"""
import argparse,json,re
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--lift',required=True,type=Path);p.add_argument('--profile',action='append',required=True,type=Path)
p.add_argument('--share',type=float,default=0.9);p.add_argument('--weights',type=Path,help='also write address and share of every executed function');p.add_argument('--out',required=True,type=Path);p.add_argument('--nm',type=Path)
a=p.parse_args()
count={}
for path in a.profile:
    rows=[l.split() for l in path.read_text().splitlines()];total=sum(int(n) for _,n in rows)
    for at,n in rows:count[int(at,16)]=count.get(int(at,16),0)+int(n)/total      # every profile weighs the same
owner={};instructions={};current=None
head=re.compile(r'^void (f_[0-9a-f]+)\(void\)\{');place=re.compile(r'P\(0x([0-9a-f]+)u\)')
for line in a.lift.open(encoding='utf-8'):
    m=head.match(line)
    if m:current=m[1];instructions[current]=0
    if current:
        for x in place.findall(line):owner[int(x,16)]=current;instructions[current]+=1
heat={}
for at,n in count.items():
    if at in owner:heat[owner[at]]=heat.get(owner[at],0)+n
inside=sum(heat.values());everything=sum(count.values())
order=sorted(heat,key=lambda f:-heat[f]);chosen=[];got=0
for f in order:
    if got>=a.share*inside:break
    chosen.append(f);got+=heat[f]
size={}
if a.nm:
    rows=[l.split() for l in a.nm.read_text().splitlines() if len(l.split())==3]
    for (at,_,name),(nxt,_,_) in zip(rows,rows[1:]):
        if name.startswith('_f_'):size[name[1:]]=int(nxt,16)-int(at,16)
a.out.write_text(''.join(f[2:]+'\n' for f in chosen))
if a.weights:a.weights.write_text(''.join(f'{f[2:]} {heat[f]/inside:.8f}\n' for f in order))
print(json.dumps(dict(functions=len(instructions),functions_executed=len(heat),chosen=len(chosen),share_of_translated_execution=round(got/inside,4),
    executed_outside_translated_functions=round(1-inside/everything,4),chosen_68000_instructions=sum(instructions[f] for f in chosen),
    all_68000_instructions=sum(instructions.values()),chosen_console_bytes=sum(size.get(f,0) for f in chosen) if size else None,
    top=[(f,round(heat[f]/inside*100,1)) for f in order[:12]])))
