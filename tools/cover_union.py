"""Union of coverage files written by punisher_host --cover (one hex instruction address per line).

cover_union.py --program ROM --deps PYTHON_DEPS [--out UNION.txt] COVER...
Prints instructions and 68000 bytes per file, for the union, and what each file adds to the ones before it.
"""
import argparse,sys
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--program',required=True,type=Path);p.add_argument('--deps',type=Path)
p.add_argument('--out',type=Path);p.add_argument('covers',nargs='+',type=Path);a=p.parse_args()
if a.deps:sys.path.insert(0,str(a.deps))
import capstone
rom=a.program.read_bytes();md=capstone.Cs(capstone.CS_ARCH_M68K,capstone.CS_MODE_M68K_000|capstone.CS_MODE_BIG_ENDIAN)
size={}
def length(x):
    if x not in size:
        i=next(md.disasm(rom[x:x+10],x,1),None);size[x]=i.size if i else 2
    return size[x]
union=set()
for f in a.covers:
    s={int(l,16) for l in f.read_text().split()};new=s-union;union|=s
    print(f'{f.name}: {len(s)} instructions, {sum(map(length,s))} bytes; adds {len(new)} ({sum(map(length,new))} bytes)')
print(f'union: {len(union)} instructions, {sum(map(length,union))} bytes')
if a.out:a.out.write_text(''.join(f'{x:x}\n' for x in sorted(union)))
