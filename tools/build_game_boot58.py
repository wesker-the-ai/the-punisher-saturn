"""Build the bounded seeded runtime with real VDP1/VDP2 and CD resources."""
import argparse,hashlib,json,os,shutil,subprocess
from pathlib import Path
from make_preview_iso import make_iso
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path)
p.add_argument('--out',type=Path,default=root/'work/game-build',help='Build folder (default: work/game-build)')
p.add_argument('--release',type=Path,default=root/'outputs/game58',help='ISO/CUE folder (default: outputs/game58)')
a=p.parse_args();a.toolchain=a.toolchain.resolve();a.release=a.release.resolve();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
subprocess.run([os.sys.executable,str(root/'tools/prepare_game_boot.py'),'--out',str(out)],check=True)
lib=a.toolchain/'sh-elf/lib';env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH']);cc=a.toolchain/'bin/sh-elf-gcc.exe'
def run(args):subprocess.run(list(map(str,args)),cwd=out,env=env,check=True)
flags=['-m2','-mb','-O2','-std=c99','-ffreestanding','-fno-builtin','-ffixed-r14','-ffunction-sections','-fdata-sections','-I',root/'saturn','-I',a.toolchain/'sh-elf/include/yaul']
names=['game_main','game_runtime','cpsdash_irq_io','cpsdash_palette_latch','cpsdash_object_latch','punisher_inputs','punisher_decimal','punisher_scheduler_step','punisher_task_round','punisher_task_cycle','punisher_tasks','punisher_task_call','punisher_coroutine','punisher_maps','punisher_hud','punisher_cells','punisher_bg_banks','punisher_vdp2','cpsdash_objects','punisher_vdp1','punisher_frame','punisher_cache','punisher_present']
sources=[root/'saturn'/(n+'.c') for n in names]+[out/'lifted_runtime.c',root/'work/scheduler-step-build/dispatch.c',root/'saturn/punisher_coroutine_switch.S'];objects=[]
for i,src in enumerate(sources):
 obj=out/f'part{i}.o';objects.append(obj)
 dependencies=[src,Path(__file__),*list((root/'saturn').glob('*.h'))]
 if not obj.exists() or max(p.stat().st_mtime for p in dependencies)>obj.stat().st_mtime:
  run([cc,*flags,'-Werror=implicit-function-declaration','-Werror=implicit-int','-c',src,'-o',obj])
text=(lib/'ldscripts/yaul.x').read_text().replace('LENGTH = 0x000FC000','LENGTH = 0x000FC000\n low (Wx) : ORIGIN = 0x00200000, LENGTH = 0x00100000')
at=text.rfind('}');text=text[:at]+'.game_rom_low 0x00200000 (NOLOAD) : { *(.game_rom_low) ___game_rom_end = .; } > low\n'+text[at:];ld=out/'game.ld';ld.write_text(text)
run([cc,'-m2','-mb','-nostdlib','-static','-T',ld,'-L',lib,lib/'crt0.o',lib/'init.o',*objects,'-Wl,--defsym=___master_stack=0x060ff000','-Wl,--defsym=___slave_stack=0x06001e00','-Wl,--gc-sections','-Wl,-Map,game.map','-lyaul','-lgcc','-o','game.elf'])
run([a.toolchain/'bin/sh-elf-objcopy.exe','-O','binary','game.elf','A.BIN'])
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'game.elf')],env=env,capture_output=True,text=True,check=True).stdout
sy={x.split()[2]:int(x.split()[0],16) for x in nm.splitlines() if len(x.split())==3};(out/'symbols.json').write_text(json.dumps(sy,indent=2))
assert sy['___end']<0x060e8000,'High RAM leaves insufficient heap/stack margin'
assert sy['___game_rom_end']<=0x00300000,'ROM pages overflow low RAM'
ipdir=a.toolchain/'share/yaul/ip';ip=(ipdir/'ip.sx').read_text()
values={'VERSION':'V0.058','RELEASE_DATE':'20261202','AREAS':'JTUBKAEL'.ljust(10),'PERIPHERALS':'J'.ljust(16),'TITLE':'PUNISHER SEEDED 32-STEP INTEGRATION'.ljust(112),'MASTER_STACK_ADDR':'0x060ff000','SLAVE_STACK_ADDR':'0x06001e00','1ST_READ_ADDR':'0x06004000','1ST_READ_SIZE':'0'}
for key,val in values.items():ip=ip.replace('$'+key,val)
(out/'ip.S').write_text(ip);run([cc,'-m2','-mb','-c','ip.S','-Wa,-I'+str(ipdir),'-o','ip.o']);run([cc,'-m2','-mb','-nostdlib','-T',lib/'ldscripts/ip.x','ip.o','-o','IP.BIN'])
cd=out/'cd';cd.mkdir(exist_ok=True)
for name in ['A.BIN','SEED.BIN','ROM.BIN']:shutil.copyfile(out/name,cd/name)
shutil.copyfile(root/'work/sprites/sprites.physical.4bpp.bin',cd/'GFX.BIN')
license_path=a.toolchain.parent/'libyaul/LICENSE';shutil.copyfile(license_path,cd/'LIBYAUL.TXT')
for name in ['ABS.TXT','BIB.TXT','CPY.TXT']:(cd/name).write_text('Private seeded 32-step integration prototype. Requires 4 MiB RAM cartridge. No full game or audio.\n')
layout=make_iso(cd,out/'IP.BIN',out/'punisher-game58.iso');release=a.release;release.mkdir(parents=True,exist_ok=True)
shutil.copyfile(out/'punisher-game58.iso',release/'punisher-game58.iso');(release/'punisher-game58.cue').write_text('FILE "punisher-game58.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n');shutil.copyfile(license_path,release/'LIBYAUL-LICENSE.txt')
meta={'scope':'Bounded 32 native normal-play steps from one MAME seed. Automatic 8 idle +24 Left, loops via CD seed reload. Real graphics/backend; not clean boot, free controls or full level. Requires 4 MiB cartridge.','binary_bytes':(out/'A.BIN').stat().st_size,'static_end':hex(sy['___end']),'low_end':hex(sy['___game_rom_end']),'iso_sha256':hashlib.sha256((release/'punisher-game58.iso').read_bytes()).hexdigest(),'iso_layout':layout}
(out/'build.json').write_text(json.dumps(meta,indent=2));print(json.dumps(meta,indent=2))
