"""Compile the native staging/cache integration test against installed libyaul."""
import argparse,json,os,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path);p.add_argument('--present',action='store_true');a=p.parse_args()
root=Path(__file__).resolve().parent.parent;out=root/('work/present-test' if a.present else 'work/cache-test');out.mkdir(parents=True,exist_ok=True)
env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH']);cc=a.toolchain/'bin/sh-elf-gcc.exe'
flags=['-m2','-mb','-O2','-std=c99','-Wall','-Wextra','-Werror','-ffreestanding','-fno-builtin','-I',str(root/'saturn'),'-I',str(a.toolchain/'sh-elf/include/yaul')]
sources=['tools/present_test.c' if a.present else 'tools/cache_test.c','saturn/cpsdash_objects.c','saturn/punisher_vdp1.c','saturn/punisher_frame.c','saturn/punisher_cache.c'];sources+=['saturn/punisher_present.c'] if a.present else [];objects=[]
for i,src in enumerate(sources):
 obj=out/f'part{i}.o';objects.append(str(obj));subprocess.run([str(cc),*flags,'-c',str(root/src),'-o',str(obj)],env=env,check=True)
(out/'test.ld').write_text('ENTRY(_cache_test)\nSECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; }\n')
subprocess.run([str(cc),'-m2','-mb','-nostdlib','-T',str(out/'test.ld'),*objects,'-lgcc','-o',str(out/'test.elf')],env=env,check=True)
subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(out/'test.elf'),str(out/'test.bin')],env=env,check=True)
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'test.elf')],env=env,capture_output=True,text=True,check=True).stdout
sy={line.split()[2]:int(line.split()[0],16) for line in nm.splitlines() if len(line.split())==3};sy['image_base']=0x06004000
(out/'symbols.json').write_text(json.dumps(sy,indent=2));print('Cache integration compiled:',out)
