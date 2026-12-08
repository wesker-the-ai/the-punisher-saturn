import argparse,json,os,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path);a=p.parse_args()
root=Path(__file__).resolve().parent.parent;out=root/'work/palette-latch-build';out.mkdir(exist_ok=True)
env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH']);cc=a.toolchain/'bin/sh-elf-gcc.exe'
sources=[root/'tools/palette_latch_test.c']+[root/'saturn'/n for n in ['cpsdash_irq_io.c','cpsdash_palette_latch.c','punisher_inputs.c','punisher_cache.c']];objects=[]
for i,src in enumerate(sources):
 obj=out/f'part{i}.o';objects.append(str(obj));subprocess.run([str(cc),'-m2','-mb','-O2','-std=c99','-Wall','-Wextra','-Werror','-ffreestanding','-fno-builtin','-I',str(root/'saturn'),'-I',str(a.toolchain/'sh-elf/include/yaul'),'-c',str(src),'-o',str(obj)],env=env,check=True)
(out/'test.ld').write_text('ENTRY(_palette_test_init)\nSECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; }\n')
subprocess.run([str(cc),'-m2','-mb','-nostdlib','-T',str(out/'test.ld'),*objects,'-lgcc','-o',str(out/'test.elf')],env=env,check=True)
subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(out/'test.elf'),str(out/'test.bin')],env=env,check=True)
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'test.elf')],env=env,capture_output=True,text=True,check=True).stdout
sy={x.split()[2]:int(x.split()[0],16) for x in nm.splitlines() if len(x.split())==3};(out/'symbols.json').write_text(json.dumps(sy,indent=2));print('Palette latch native image:',(out/'test.bin').stat().st_size)
