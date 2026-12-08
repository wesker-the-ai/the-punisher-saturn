"""Compile visible-row residency planning and cached 2-word map generation."""
import argparse,json,os,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path);a=p.parse_args()
root=Path(__file__).resolve().parents[1];out=root/'work/maps-compact58';out.mkdir(exist_ok=True)
env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH']);cc=a.toolchain/'bin/sh-elf-gcc.exe';objects=[]
for i,src in enumerate(['tools/compact_maps_test.c','saturn/punisher_maps.c','saturn/punisher_cells.c','saturn/punisher_hud.c']):
 obj=out/f'part{i}.o';objects.append(str(obj))
 subprocess.run([str(cc),'-m2','-mb','-O2','-std=c99','-Wall','-Wextra','-Werror','-ffreestanding','-fno-builtin','-I',str(root/'saturn'),'-I',str(a.toolchain/'sh-elf/include/yaul'),'-c',str(root/src),'-o',str(obj)],env=env,check=True)
(out/'test.ld').write_text('ENTRY(_maps_test_build)\nSECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; }\n')
subprocess.run([str(cc),'-m2','-mb','-nostdlib','-T',str(out/'test.ld'),*objects,'-lgcc','-o',str(out/'test.elf')],env=env,check=True)
subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(out/'test.elf'),str(out/'test.bin')],env=env,check=True)
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'test.elf')],env=env,capture_output=True,text=True,check=True).stdout
(out/'symbols.json').write_text(json.dumps({x.split()[2]:int(x.split()[0],16) for x in nm.splitlines() if len(x.split())==3},indent=2));print('Map planner native image:',(out/'test.bin').stat().st_size)
