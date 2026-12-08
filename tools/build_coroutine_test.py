"""Build an isolated SH-2 test image. Contains no ROM bytes."""
import argparse,json,os,subprocess
from pathlib import Path

p=argparse.ArgumentParser()
p.add_argument('--toolchain',required=True,type=Path)
a=p.parse_args()
root=Path(__file__).resolve().parent.parent
out=root/'work/coroutine-test';out.mkdir(parents=True,exist_ok=True)
env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH'])
cc=a.toolchain/'bin/sh-elf-gcc.exe'
flags=['-m2','-mb','-O2','-std=c99','-ffreestanding','-fno-builtin','-Wall','-Wextra','-Werror','-I',str(root/'saturn')]
objects=[]
for source in ('saturn/punisher_coroutine.c','saturn/punisher_coroutine_switch.S',
               'saturn/punisher_tasks.c','saturn/punisher_task_call.c',
               'tools/coroutine_test.c','tools/task_call_test.c'):
    obj=out/(Path(source).stem+'.o');objects.append(str(obj))
    subprocess.run([str(cc),*flags,'-c',str(root/source),'-o',str(obj)],env=env,check=True,timeout=30)
(out/'test.ld').write_text('ENTRY(_coroutine_test)\nSECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; }\n')
subprocess.run([str(cc),'-m2','-mb','-nostdlib','-T',str(out/'test.ld'),*objects,'-lgcc','-o',str(out/'test.elf')],env=env,check=True,timeout=30)
subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(out/'test.elf'),str(out/'test.bin')],env=env,check=True,timeout=30)
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'test.elf')],env=env,capture_output=True,text=True,check=True,timeout=30).stdout
sy={line.split()[2]:int(line.split()[0],16) for line in nm.splitlines() if len(line.split())==3}
sy['image_base']=0x06004000
(out/'symbols.json').write_text(json.dumps(sy,indent=2))
print('Built isolated SH-2 coroutine test:',out)
