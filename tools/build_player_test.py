"""Translate observed real player-update paths; compile a native differential harness.
Trace coverage is bounded to the captured inputs/states, not the whole controller.
"""
import argparse,json,os,re,subprocess,sys
from pathlib import Path
from capstone import Cs,CS_ARCH_M68K,CS_MODE_M68K_000,CS_MODE_BIG_ENDIAN
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path);p.add_argument('--avp',required=True,type=Path);p.add_argument('--window',action='store_true');p.add_argument('--irq-body',action='store_true');p.add_argument('--aux-tasks',action='store_true');p.add_argument('--aux-cycle',action='store_true');p.add_argument('--task-round',action='store_true');p.add_argument('--scheduler-step',action='store_true');p.add_argument('--cycle-references',nargs='*',type=Path,default=[]);p.add_argument('--references',nargs='*',type=Path,default=[]);a=p.parse_args()
bus_mode=a.irq_body or a.aux_tasks or a.aux_cycle or a.task_round or a.scheduler_step
root=Path(__file__).resolve().parent.parent;out=root/('work/scheduler-step-build' if a.scheduler_step else 'work/task-round-build' if a.task_round else 'work/aux-cycle-build' if a.aux_cycle else 'work/aux-task-build' if a.aux_tasks else 'work/irq-body-build' if a.irq_body else 'work/player-window-build' if a.window else 'work/player-build');out.mkdir(exist_ok=True)
program=root/'work/roms/world.program.bin';rom=program.read_bytes();md=Cs(CS_ARCH_M68K,CS_MODE_M68K_000|CS_MODE_BIG_ENDIAN)
seen={};functions=set() if bus_mode else {0x17216};dispatch=set();cases=[];roots=set();checkpoints=set()
folders=[] if bus_mode else sorted((root/'work/player-reference-02').iterdir())+[root/'work/player-reference-01/walk-right']
for reference in a.references:
 manifest=json.loads((reference/'window.json').read_text());found=sorted(s.parent for s in reference.rglob('states.json'))
 if len(found)!=manifest['calls']:raise RuntimeError('Incomplete consecutive capture: '+str(reference))
 folders+=found
for folder in folders:
 if not (folder/'states.json').exists():continue
 states=json.loads((folder/'states.json').read_text());end=states['after']['PC'];entry=states['before']['PC'];roots.add(entry);functions.add(entry)
 pcs=[int(x,16) for x in re.findall(r'^([0-9A-Fa-f]+):', (folder/'trace.log').read_text(),re.M)];pcs=[entry]+[x for x in pcs if x!=end]
 for i,pc in enumerate(pcs):
  insn=next(md.disasm(rom[pc:pc+16],pc,count=1));seen[f'{pc:x}']=insn.size
  if insn.mnemonic in ('jsr','bsr','bsr.w','bsr.b','bsr.l','jmp') and i+1<len(pcs):
   target=pcs[i+1];functions.add(target)
   if insn.mnemonic=='jmp' and '(' in insn.op_str:dispatch.add(target)
   if insn.mnemonic=='jsr' and '(' in insn.op_str:dispatch.add(target)
 case={'name':folder.name,'path':str(folder.resolve()),'instructions':len(pcs),'before':states['before'],'after':states['after']}
 if (folder/'metadata.json').exists():
  meta=json.loads((folder/'metadata.json').read_text())
  if meta.get('checkpoint_pc') is not None:checkpoints.add(meta['checkpoint_pc'])
  if 'consecutive_group' in meta:case.update(group=meta['consecutive_group'],index=meta['consecutive_index'],phase=meta.get('phase','player'))
 cases.append(case)
pea_returns={}
for key in list(seen):
 insn=next(md.disasm(rom[int(key,16):int(key,16)+16],int(key,16),count=1))
 if insn.mnemonic.split('.')[0]!='pea' or not re.fullmatch(r'\$[0-9a-f]+\(pc\)',insn.op_str):continue
 target=int(re.search(r'\$([0-9a-f]+)',insn.op_str)[1],16);at=insn.address+insn.size
 for _ in range(8):
  following=next(md.disasm(rom[at:at+16],at,count=1));mnemonic=following.mnemonic.split('.')[0]
  if mnemonic=='jmp' and re.fullmatch(r'\(a[0-7]\)',following.op_str):
   assert f'{target:x}' in seen;functions.add(target);pea_returns[f'{at:x}']=f'{target:x}';break
  if mnemonic in ('jsr','bsr','rts','pea') or mnemonic.startswith('b') or 'a7' in following.op_str:break
  at+=following.size
adapter=out/'adapter';subprocess.run([sys.executable,str(root/'tools/prepare_lifter.py'),'--avp',str(a.avp),'--out',str(adapter),'--call-abi'],check=True)
(out/'cfg.json').write_text(json.dumps({'seen':seen,'funcs':sorted(functions),'tables':{},'leas':{},'pea_returns':pea_returns}))
env=dict(os.environ,PUNISHER_PROGRAM=str(program),LEARN_OUT=str(out),PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH'])
subprocess.run([sys.executable,str(adapter/'lift68k.py'),str(out),'local',*[f'{x:x}' for x in sorted(functions)]],env=env,check=True)
aborts=(out/'aborts_local.txt').read_text().strip()
if aborts:raise RuntimeError('Unhandled translated instructions: '+aborts)
source=out/'lifted_local.c';profiled=source.read_text()
profiled=re.sub(r'PAGE\[([^\]]+)\]',lambda m:m[0] if m[1].strip()=='256' else 'punisher_profile_page('+m[1]+')',profiled)
profiled=profiled.replace('#ifdef HOST','extern volatile u8 player_pages_used[256];\nextern u8 *PAGE[256];\nstatic inline u8 *punisher_profile_page(unsigned page){player_pages_used[page]=1;return PAGE[page];}\n#ifdef HOST',1)
if bus_mode:
 # Dynamic A0 accesses to the QSound mailbox must use the device bus,
 # not an unmapped PAGE[F1] that happens to read zero in the host emulator.
 header_end=profiled.index('extern void f_',profiled.index('extern u32 punisher_lift_return_pc;'))
 bus_adapter="""
static inline u32 irq_dynamic_read8(u32 a){
 if((a&0xffffffu)>=0xf18000u&&(a&0xffffffu)<0xf1a000u)return IOR8(a&0xffffffu);
 return *(volatile u8*)(PAGE[(a>>16)&255]+(a&65535));
}
static inline void irq_dynamic_write8(u32 a,u32 v){
 if((a&0xffffffu)>=0xf18000u&&(a&0xffffffu)<0xf1a000u){IOW8(a&0xffffffu,v);return;}
 *(volatile u8*)(PAGE[(a>>16)&255]+(a&65535))=(u8)v;
}
#undef RD8
#undef WR8
#define RD8(a) irq_dynamic_read8((u32)(a))
#define WR8(a,v) irq_dynamic_write8((u32)(a),(u32)(v))
"""
 profiled=profiled[:header_end]+bus_adapter+profiled[header_end:]
source.write_text(profiled)
dispatch.update(roots)
dispatch_source='#include "punisher_task_call.h"\nextern volatile uint32_t player_fault,player_dispatch;\nvoid f_dispatch(uint32_t pc){player_dispatch=pc;switch(pc){\n'
for x in sorted(dispatch):dispatch_source+=f'case 0x{x:x}:{{extern void f_{x:x}(void);f_{x:x}();return;}}\n'
dispatch_source+='}if(!player_fault)player_fault=pc?pc:1;}\n'
text=source.read_text();defined=set(re.findall(r'void f_([0-9a-f]+)\(void\)\{',text));refs=set(re.findall(r'\bf_([0-9a-f]+)\(',text));missing=refs-defined-{'abcd'}
assert not any(x in seen for x in missing),'Observed code must never be replaced by an unseen-path gate'
for x in sorted(missing,key=lambda x:int(x,16)):
 if int(x,16) in checkpoints:dispatch_source+=f'void f_{x}(void){{extern uint32_t punisher_lift_return_pc;punisher_lift_return_pc=0x{x};}}\n'
 else:dispatch_source+=f'void f_{x}(void){{if(!player_fault)player_fault=0x{x};}}\n'
missing={x for x in missing if int(x,16) not in checkpoints}
(out/'dispatch.c').write_text(dispatch_source)
if a.aux_cycle or a.task_round or a.scheduler_step:
 cases=[]
 for reference in a.cycle_references:
  manifest=json.loads((reference/'window.json').read_text());found=sorted(x.parent for x in reference.rglob('states.json'));assert len(found)==manifest['scheduler_steps' if a.scheduler_step else 'task_rounds' if a.task_round else 'auxiliary_cycles']
  for folder in found:
   states=json.loads((folder/'states.json').read_text());meta=json.loads((folder/'metadata.json').read_text())
   cases.append({'name':folder.name,'path':str(folder.resolve()),'before':states['before'],'after':states['after'],'group':meta['consecutive_group'],'index':meta['consecutive_index'],'phase':meta['phase']})
 assert cases,'Cycle references required'
(out/'cases.json').write_text(json.dumps({'cases':cases,'functions':len(functions),'instructions':len(seen),'dispatch_targets':sorted(dispatch),'checkpoints':sorted(checkpoints),'unseen_gates':sorted(missing,key=lambda x:int(x,16))},indent=2))
cc=a.toolchain/'bin/sh-elf-gcc.exe';flags=['-m2','-mb','-O2','-std=c99','-ffreestanding','-fno-builtin','-ffixed-r14','-Werror=implicit-function-declaration','-Werror=implicit-int','-I',str(root/'saturn')];objects=[]
if a.aux_cycle or a.task_round or a.scheduler_step:flags += ['-DPUNISHER_TASK_CYCLE']
if a.task_round or a.scheduler_step:flags += ['-DPUNISHER_TASK_ROUND']
if a.scheduler_step:flags += ['-DPUNISHER_SCHEDULER_STEP']
sources=[out/'lifted_local.c',out/'dispatch.c',root/('tools/irq_body_test.c' if bus_mode else 'tools/player_test.c'),root/'saturn/punisher_decimal.c']
if bus_mode:sources += [root/'saturn/cpsdash_irq_io.c',root/'saturn/punisher_inputs.c',root/'saturn/cpsdash_palette_latch.c',root/'saturn/cpsdash_object_latch.c',root/'saturn/cpsdash_scroll.c']
if a.aux_cycle or a.task_round or a.scheduler_step:sources += [root/'saturn/punisher_task_cycle.c',root/'saturn/punisher_tasks.c',root/'saturn/punisher_task_call.c',root/'saturn/punisher_coroutine.c',root/'saturn/punisher_coroutine_switch.S']
if a.task_round or a.scheduler_step:sources += [root/'saturn/punisher_task_round.c']
if a.scheduler_step:sources += [root/'saturn/punisher_scheduler_step.c']
for i,src in enumerate(sources):
 obj=out/f'part{i}.o';objects.append(str(obj));subprocess.run([str(cc),*flags,'-c',str(src),'-o',str(obj)],env=env,check=True)
(out/'test.ld').write_text('ENTRY(_player_test_run)\nSECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; }\n')
subprocess.run([str(cc),'-m2','-mb','-nostdlib','-T',str(out/'test.ld'),*objects,'-lgcc','-o',str(out/'test.elf')],env=env,check=True)
subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(out/'test.elf'),str(out/'test.bin')],env=env,check=True)
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'test.elf')],env=env,capture_output=True,text=True,check=True).stdout
sy={line.split()[2]:int(line.split()[0],16) for line in nm.splitlines() if len(line.split())==3};sy['image_base']=0x06004000;(out/'symbols.json').write_text(json.dumps(sy,indent=2))
print('Player native harness:',len(cases),'cases',len(functions),'functions',len(seen),'instructions')
