"""Disassemble a stretch of the 68000 program (capstone, from --deps).

  python tools/dis68k.py --program world.program.bin --deps work/python-deps FROM[:TO] ...

Addresses in hex. A5-relative operands are annotated with the RAM address
(the game keeps A5 = FF8000). Study aid only.
"""
import argparse,re,sys
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--program',required=True,type=Path);p.add_argument('--deps',required=True,type=Path);p.add_argument('ranges',nargs='+')
a=p.parse_args();sys.path.insert(0,str(a.deps))
import capstone
rom=a.program.read_bytes();md=capstone.Cs(capstone.CS_ARCH_M68K,capstone.CS_MODE_M68K_000)
for r in a.ranges:
    lo,_,hi=r.partition(':');lo=int(lo,16);hi=int(hi,16) if hi else lo+0x60
    for i in md.disasm(rom[lo:hi+10],lo):
        if i.address>=hi:break
        text=f'{i.mnemonic} {i.op_str}'
        note=''.join(f'  ; FF{(0x8000+(int(m[1],16)*(-1 if m[0]=="-" else 1)))&0xffff:04X}' for m in re.findall(r'(-?)\$([0-9a-f]+)\(a5\)',text))
        print(f'{i.address:06x}  {text}{note}')
    print()
