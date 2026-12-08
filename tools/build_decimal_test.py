"""Build bounded translated routines for replay against private MAME captures."""
import argparse,json,os,runpy,sys,subprocess
from pathlib import Path
from capstone import Cs,CS_ARCH_M68K,CS_MODE_M68K_000,CS_MODE_BIG_ENDIAN
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path);p.add_argument('--avp',required=True,type=Path)
p.add_argument('--inputs',action='store_true')
p.add_argument('--eeprom',action='store_true')
p.add_argument('--settings',action='store_true')
p.add_argument('--coin',action='store_true')
a=p.parse_args()
if a.settings:a.eeprom=True
root=Path(__file__).resolve().parent.parent;out=root/('work/coin-test' if a.coin else 'work/settings-replay' if a.settings else 'work/eeprom-replay' if a.eeprom else 'work/input-test' if a.inputs else 'work/decimal-test');out.mkdir(parents=True,exist_ok=True)
adapter=out/'adapter';program=root/'work/roms/world.program.bin'
def run(script,args):
    old=sys.argv;sys.argv=[str(script),*map(str,args)]
    try:runpy.run_path(str(script),run_name='__main__')
    finally:sys.argv=old
run(root/'tools/prepare_lifter.py',['--avp',a.avp,'--out',adapter,'--call-abi',*(['--native','a92'] if a.eeprom else [])])
md=Cs(CS_ARCH_M68K,CS_MODE_BIG_ENDIAN|CS_MODE_M68K_000)
entry,end=(0xc3a,0xd00) if a.inputs else (0x6936,0x6986)
ranges=[(0x6c5e,0x6c60),(0x6d48,0x6daa),(0x6f36,0x6f7c)] if a.eeprom else [(entry,end)]
funcs=[0x6d48,0x6f36,0x6f66,0x6c5e] if a.eeprom else [entry]
if a.eeprom:entry=0x6d48
if a.settings:
    ranges=[(0x6bea,0x6c60),(0x6d48,0x6eae),(0x6f36,0x6f92)]
    funcs=[0x6bea,0x6d48,0x6daa,0x6e74,0x6f36,0x6f66,0x6f7c,0x6c5e]
    entry=0x6bea
if a.coin:ranges=[(0x9bdbc,0x9be10)];funcs=[0x9bdbc];entry=0x9bdbc
seen={}
for start,stop in ranges:
    ins=list(md.disasm(program.read_bytes()[start:stop],start))
    if not ins or ins[-1].address+ins[-1].size!=stop:raise RuntimeError('Truncated instruction range')
    seen.update({f'{i.address:x}':i.size for i in ins})
(out/'cfg.json').write_text(json.dumps(dict(seen=seen,funcs=funcs,tables={},leas={})))
os.environ.update(PUNISHER_PROGRAM=str(program),LEARN_OUT=str(out))
run(adapter/'lift68k.py',[out,'local',*[f'{v:x}' for v in funcs]])
(out/'harness.c').write_text('''
#include "punisher_task_call.h"
#include "punisher_decimal.h"
PunisherCpuState decimal_cpu;
unsigned char RAMB[65536],decimal_rom0[65536],ROMB[1],*OPB,*PAGE[256];
unsigned int punisher_lift_return_pc,decimal_fault;
unsigned int f_sbcd(unsigned int a,unsigned int b,int *x){return punisher_sbcd(a,b,x);}
void f_badjump(unsigned int a){decimal_fault=a?a:1;}
void f_unhandled(unsigned int a){decimal_fault=a?a:1;}
''')
if a.eeprom:
    with (out/'harness.c').open('a') as f:f.write('''
#include "punisher_eeprom.h"
PunisherEeprom eeprom_device;
unsigned char eeprom_seed[128];
unsigned char settings_roma[65536];
unsigned int settings_sound_value,settings_sound_writes;
void IOW8(unsigned int a,unsigned int v){if(a!=0xf19ffd){decimal_fault=a;return;}settings_sound_value=v&255;settings_sound_writes++;}
unsigned int f_roxl(unsigned int v,int n,int width,int *x){unsigned int b,mask;int right=width<0;if(right)width=-width;mask=width==32?~0u:(1u<<width)-1;v&=mask;while(n-->0){if(right){b=v&1;v=(v>>1)|((unsigned int)(*x!=0)<<(width-1));}else{b=(v>>(width-1))&1;v=((v<<1)|(unsigned int)(*x!=0))&mask;}*x=(int)b;}return v;}
void eeprom_seed_device(void){punisher_eeprom_init(&eeprom_device,eeprom_seed);}
unsigned int IOR16(unsigned int a){if(a!=0xf1c006){decimal_fault=a;return 0;}return punisher_eeprom_read(&eeprom_device);}
void IOW16(unsigned int a,unsigned int v){if(a!=0xf1c006){decimal_fault=a;return;}punisher_eeprom_write(&eeprom_device,(unsigned short)v);}
register PunisherCpuState *eeprom_cpu_register __asm__("r14");
void f_a92(void){PunisherCpuState *c=eeprom_cpu_register;unsigned int p=c->a[7]&65535;punisher_lift_return_pc=((unsigned int)RAMB[p]<<24)|((unsigned int)RAMB[(p+1)&65535]<<16)|((unsigned int)RAMB[(p+2)&65535]<<8)|RAMB[(p+3)&65535];c->a[7]+=4;}
''')
if a.inputs:
    with (out/'harness.c').open('a') as f:f.write('''
#include "punisher_inputs.h"
PunisherInputs input_latches;
unsigned int input_reads8,input_reads16;
unsigned int IOR8(unsigned int a){unsigned char v=0;input_reads8++;if(punisher_inputs_read8(&input_latches,a,&v))decimal_fault=a;return v;}
unsigned int IOR16(unsigned int a){unsigned short v=0;input_reads16++;if(punisher_inputs_read16(&input_latches,a,&v))decimal_fault=a;return v;}
''')
env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH']);cc=a.toolchain/'bin/sh-elf-gcc.exe'
flags=['-m2','-mb','-O2','-std=c99','-ffreestanding','-fno-builtin','-ffixed-r14','-Werror=implicit-function-declaration','-I',str(root/'saturn')]
sources=[out/'lifted_local.c',out/'harness.c',root/'saturn/punisher_decimal.c',root/'tools/decimal_test.c'];objects=[]
if a.inputs:sources.append(root/'saturn/punisher_inputs.c')
if a.eeprom:sources.append(root/'saturn/punisher_eeprom.c')
for n,src in enumerate(sources):
    obj=out/f'part{n}.o';objects.append(str(obj));subprocess.run([str(cc),*flags,'-c',str(src),'-o',str(obj)],env=env,check=True,timeout=30)
(out/'test.ld').write_text('ENTRY(_decimal_test)\nSECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; }\n')
subprocess.run([str(cc),'-m2','-mb','-nostdlib','-T',str(out/'test.ld'),*objects,'-lgcc','-o',str(out/'test.elf')],env=env,check=True,timeout=30)
subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(out/'test.elf'),str(out/'test.bin')],env=env,check=True,timeout=30)
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'test.elf')],env=env,capture_output=True,text=True,check=True,timeout=30).stdout
symbols={v.split()[2]:int(v.split()[0],16) for v in nm.splitlines() if len(v.split())==3}
(out/'symbols.json').write_text(json.dumps(symbols,indent=2));print('Built bounded SH-2 replay tests:',out)
