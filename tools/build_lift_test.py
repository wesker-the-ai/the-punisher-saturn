"""Link a private SH-2 function-test image, not a bootable Saturn game."""
from pathlib import Path
import argparse,json,os,subprocess


def main():
    p=argparse.ArgumentParser()
    p.add_argument('--toolchain',required=True,type=Path)
    p.add_argument('--lifted',required=True,type=Path)
    p.add_argument('--out',required=True,type=Path)
    p.add_argument('--kernel',type=Path)
    a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    cc=a.toolchain/'bin/sh-elf-gcc.exe'
    tools=a.toolchain/'sh-elf/bin'
    env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH'])
    (a.out/'harness.c').write_text('''
typedef unsigned char u8; typedef unsigned int u32;
typedef struct {u32 d[8],a[8],ccz,ccn,ccc,ccv,ccx;} Cpu;
Cpu test_cpu;
u8 *PAGE[256]; u8 RAMB[65536]; u8 ROMB[1]; u8 *OPB;
volatile u32 unexpected_io;
u32 IOR8(u32 a){(void)a;unexpected_io++;return 0;}
u32 IOR16(u32 a){return IOR8(a);}
u32 IOR32(u32 a){return IOR8(a);}
void IOW8(u32 a,u32 b){(void)a;(void)b;unexpected_io++;}
void IOW16(u32 a,u32 b){IOW8(a,b);}
void IOW32(u32 a,u32 b){IOW8(a,b);}
''')
    (a.out/'test.ld').write_text('''ENTRY(_f_6b94)
SECTIONS { . = 0x06004000;
.text : { *(.text*) *(.rodata*) }
.data : { *(.data*) }
.bss : { *(.bss*) *(COMMON) }
}
''')
    flags=['-m2','-mb','-std=gnu99','-O2','-ffixed-r14','-ffreestanding','-fno-builtin',
        '-Werror=implicit-function-declaration','-Werror=implicit-int']
    for src,name in ((a.lifted,'lifted'),(a.out/'harness.c','harness')):
        subprocess.run([str(cc),*flags,'-c',str(src),'-o',str(a.out/(name+'.o'))],env=env,check=True)
    extra=[]
    if a.kernel:
        obj=a.out/'tasks.o'
        subprocess.run([str(cc),*flags,'-c',str(a.kernel),'-o',str(obj)],env=env,check=True)
        extra=[str(obj)]
    elf=a.out/'test.elf'
    subprocess.run([str(cc),'-m2','-mb','-nostdlib','-T',str(a.out/'test.ld'),
        str(a.out/'lifted.o'),str(a.out/'harness.o'),*extra,'-lgcc','-o',str(elf)],env=env,check=True)
    subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(elf),str(a.out/'test.bin')],env=env,check=True)
    nm=subprocess.run([str(tools/'nm.exe'),'-n',str(elf)],env=env,capture_output=True,check=True,text=True).stdout
    symbols={}
    for line in nm.splitlines():
        fields=line.split()
        if len(fields)==3: symbols[fields[2]]=int(fields[0],16)
    needed=['_f_6b94','_PAGE','_RAMB','_test_cpu','_unexpected_io']
    result={n:symbols[n] for n in needed}
    if a.kernel:
        for name in ('create','cancel','hold','wake','sleep','yield','resume'):
            result['_punisher_task_'+name]=symbols['_punisher_task_'+name]
        result['_punisher_tasks_tick']=symbols['_punisher_tasks_tick']
        result['_punisher_tasks_find_dispatch']=symbols['_punisher_tasks_find_dispatch']
        result['_punisher_task_dispatch']=symbols['_punisher_task_dispatch']
    result.update(image_base=0x06004000,entry=symbols['_f_6b94'])
    (a.out/'symbols.json').write_text(json.dumps(result,indent=2))
    print(json.dumps(result,indent=2))


if __name__=='__main__': main()
