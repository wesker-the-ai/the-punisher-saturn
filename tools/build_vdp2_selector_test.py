"""Link selector to the actual installed libyaul, not SDK call mocks."""
import argparse,json,os,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path);a=p.parse_args()
root=Path(__file__).resolve().parents[1];out=root/'work/vdp2-selector-test';out.mkdir(exist_ok=True)
env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH']);cc=a.toolchain/'bin/sh-elf-gcc.exe';objects=[]
for i,src in enumerate(['tools/vdp2_selector_test.c','saturn/punisher_vdp2.c','saturn/punisher_bg_banks.c','saturn/punisher_cache.c']):
 obj=out/f'part{i}.o';objects.append(str(obj))
 subprocess.run([str(cc),'-m2','-mb','-O2','-std=c99','-Wall','-Wextra','-Werror','-ffreestanding','-fno-builtin','-ffunction-sections','-fdata-sections','-I',str(root/'saturn'),'-I',str(a.toolchain/'sh-elf/include/yaul'),'-c',str(root/src),'-o',str(obj)],env=env,check=True)
(out/'test.ld').write_text('ENTRY(_sel_test_prepare)\nSECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; }\n')
# Keep the three entry points used externally by the emulator.
subprocess.run([str(cc),'-m2','-mb','-nostdlib','-Wl,--gc-sections','-Wl,-u,_sel_test_bind','-Wl,-u,_sel_test_commit','-T',str(out/'test.ld'),*objects,'-L',str(a.toolchain/'sh-elf/lib'),'-lyaul','-lgcc','-o',str(out/'test.elf')],env=env,check=True)
subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(out/'test.elf'),str(out/'test.bin')],env=env,check=True)
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'test.elf')],env=env,capture_output=True,text=True,check=True).stdout
(out/'symbols.json').write_text(json.dumps({x.split()[2]:int(x.split()[0],16) for x in nm.splitlines() if len(x.split())==3},indent=2));print('Actual libyaul selector image:',(out/'test.bin').stat().st_size)
