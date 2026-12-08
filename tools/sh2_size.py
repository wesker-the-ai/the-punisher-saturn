"""Sum the code and read-only data sections of SH-2 objects (objdump -h).

sh2_size.py --toolchain GNU_SH [--m68k-bytes N] OBJECT...
Prints text and rodata bytes per object; with --m68k-bytes, also SH-2 bytes per 68000 byte.
"""
import argparse,os,re,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path);p.add_argument('--m68k-bytes',type=int)
p.add_argument('objects',nargs='+',type=Path);a=p.parse_args()
objdump=a.toolchain/'sh-elf/bin/objdump.exe'
for o in a.objects:
    env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH'])
    text=subprocess.run([str(objdump),'-h',str(o)],capture_output=True,text=True,check=True,env=env).stdout.splitlines()
    code=data=0
    for k,l in enumerate(text):
        m=re.match(r'\s*\d+\s+(\S+)\s+([0-9a-f]{8})\s',l)
        if not m:continue
        flags=text[k+1] if k+1<len(text) else ''
        if 'CODE' in flags:code+=int(m[2],16)
        elif 'READONLY' in flags and 'ALLOC' in flags:data+=int(m[2],16)
    ratio=f'  {(code+data)/a.m68k_bytes:.2f} B/B' if a.m68k_bytes else ''
    print(f'{o.name}: text {code}  rodata {data}  total {code+data}{ratio}')
