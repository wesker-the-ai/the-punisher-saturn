"""Order translated functions for build_boot.py --ram-code from Ymir profiles.

  python tools/ymir_hot.py --symbols symbols.json --profile prof_A_B.txt [--profile ...]
                           [--then LIST ...] --out FILE

A profile is what the Ymir runner writes with YPROF=from:to (tools/run_ymir.py
--env YPROF=...): samples of the program counter of each processor, so a
function weighs what it costs on the console model, cache misses included.
Output: the translated functions (f_X) the master was seen in while they were
still in the cartridge, the heaviest first, then the functions of each --then
list not yet named (e.g. the list of tools/hot_functions.py, which covers the
levels the profiles did not play). Several profiles of different builds may be
given: each one adds what is still read from the cartridge in its build.
"""
import argparse,bisect,collections,json
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--symbols',required=True,type=Path,action='append');p.add_argument('--profile',required=True,type=Path,action='append')
p.add_argument('--then',type=Path,action='append',default=[]);p.add_argument('--out',required=True,type=Path)
a=p.parse_args();assert len(a.symbols) in (1,len(a.profile)),'one symbols file, or one per profile'
heat=collections.Counter()
for n,profile in enumerate(a.profile):
    s=json.loads(a.symbols[n if len(a.symbols)>1 else 0].read_text());s=s.get('symbols',s);syms=sorted((v,k) for k,v in s.items());addrs=[x for x,_ in syms]
    for line in profile.read_text().split('\n'):
        if not line.startswith('M '):continue
        _,pc,count=line.split();pc=int(pc,16)&0x07ffffff
        if pc>>24!=2:continue
        name=syms[bisect.bisect_right(addrs,pc)-1][1]
        if name.startswith('_f_') and name[3:].isalnum() and all(c in '0123456789abcdef' for c in name[3:]):heat[name[3:]]+=int(count)
order=[f for f,_ in heat.most_common()];seen=set(order)
for path in a.then:
    for f in path.read_text().split():
        if f not in seen:seen.add(f);order.append(f)
a.out.write_text('\n'.join(order)+'\n');print(len(heat),'from the profiles,',len(order),'in all')
