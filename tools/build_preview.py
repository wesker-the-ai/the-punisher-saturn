"""Build a private libyaul boot image from the prepared sprite replay."""
import argparse,hashlib,json,os,shutil,subprocess
from make_preview_iso import make_iso
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--toolchain',required=True,type=Path);p.add_argument('--live',action='store_true');p.add_argument('--scenes',action='store_true');p.add_argument('--kit',type=Path);a=p.parse_args()
assert not(a.live and a.scenes)
root=Path(__file__).resolve().parent.parent;out=root/('work/scene-build' if a.scenes else 'work/live-build' if a.live else 'work/preview-build');lib=a.toolchain/'sh-elf/lib';inc=a.toolchain/'sh-elf/include/yaul'
env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH'])
cc=a.toolchain/'bin/sh-elf-gcc.exe'
def run(args):subprocess.run(list(map(str,args)),cwd=out,env=env,check=True)
prepare=[os.sys.executable,str(root/'tools'/('prepare_scenes.py' if a.scenes else 'prepare_live.py' if a.live else 'prepare_preview.py'))]
if a.scenes:prepare+=['--kit',str(a.kit)]
subprocess.run(prepare,check=True)
flags=['-m2','-mb','-O2','-std=c99','-Wall','-Wextra','-Werror','-ffreestanding','-ffunction-sections','-fdata-sections','-I',inc,'-I',root/'saturn']
objects=[]
if a.live:flags+=['-ffixed-r14']
names=['scene_main'] if a.scenes else ['live_main','live_runtime'] if a.live else ['preview_main']
names+=['cpsdash_objects','punisher_vdp1','punisher_frame','punisher_cache','punisher_present']
if a.live:names+=['punisher_coroutine','punisher_tasks','punisher_task_call','punisher_decimal']
for name in names:
 obj=out/(name+'.o');run([cc,*flags,'-c',root/'saturn'/(name+'.c'),'-o',obj]);objects.append(obj)
run([cc,'-m2','-mb','-c','assets.S','-o','assets.o']);objects.append(out/'assets.o')
ld=lib/'ldscripts/yaul.x'
if a.live:
 for src,objname in [(root/'work/sequence-test/startup-map/lifted_local.c','logic.o'),(root/'saturn/punisher_coroutine_switch.S','switch.o')]:
  run([cc,'-m2','-mb','-O2','-ffreestanding','-fno-builtin','-ffixed-r14','-ffunction-sections','-fdata-sections','-Werror=implicit-function-declaration','-Werror=implicit-int','-c',src,'-o',objname]);objects.append(out/objname)
 text=ld.read_text().replace('LENGTH = 0x000FC000','LENGTH = 0x000FC000\n  low (Wx) : ORIGIN = 0x00200000, LENGTH = 0x00100000')
 at=text.rfind('}');text=text[:at]+'.live_ram 0x00200000 (NOLOAD) : { *(.live_ram) ___live_end = .; } > low\n'+text[at:]
 ld=out/'live.ld';ld.write_text(text)
if a.scenes:
 text=ld.read_text().replace('LENGTH = 0x000FC000','LENGTH = 0x000FC000\n  low (Wx) : ORIGIN = 0x00200000, LENGTH = 0x00100000')
 at=text.rfind('}');text=text[:at]+'.scene_buffer 0x00200000 (NOLOAD) : { *(.scene_buffer) ___scene_end = .; } > low\n'+text[at:]
 ld=out/'scenes.ld';ld.write_text(text)
run([cc,'-m2','-mb','-nostdlib','-static','-T',ld,'-L',lib,
 lib/'crt0.o',lib/'init.o',*objects,'-Wl,--defsym=___master_stack=0x060ff000','-Wl,--defsym=___slave_stack=0x06001e00',
 '-Wl,--gc-sections','-Wl,-Map,preview.map','-lyaul','-lgcc','-o','preview.elf'])
run([a.toolchain/'bin/sh-elf-objcopy.exe','-O','binary','preview.elf','A.BIN'])
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'preview.elf')],env=env,capture_output=True,text=True,check=True).stdout
sy={x.split()[2]:int(x.split()[0],16) for x in nm.splitlines() if len(x.split())==3};(out/'symbols.json').write_text(json.dumps(sy,indent=2))
assert sy['___end']<0x060e0000,'Static allocation collides with reserved stack/heap margin'
if a.live:assert sy['___live_end']<=0x00300000,'Low RAM allocation overflow'
if a.scenes:assert sy['___scene_end']<=0x00300000,'Scene buffer outside low RAM'
ipdir=a.toolchain/'share/yaul/ip';ip=(ipdir/'ip.sx').read_text()
values={'VERSION':'V0.041' if a.scenes else 'V0.040' if a.live else 'V0.039','RELEASE_DATE':'20261201','AREAS':'JTUBKAEL'.ljust(10),'PERIPHERALS':'J'.ljust(16),'TITLE':('PUNISHER FIRST LEVEL SCENE VIEWER' if a.scenes else 'PUNISHER LIVE NATIVE DEMO' if a.live else 'PUNISHER SPRITE REPLAY - NOT GAMEPLAY').ljust(112),
 'MASTER_STACK_ADDR':'0x060ff000','SLAVE_STACK_ADDR':'0x06001e00','1ST_READ_ADDR':'0x06004000','1ST_READ_SIZE':'0'}
for key,val in values.items():ip=ip.replace('$'+key,val)
(out/'ip.S').write_text(ip)
run([cc,'-m2','-mb','-c','ip.S','-Wa,-I'+str(ipdir),'-o','ip.o'])
run([cc,'-m2','-mb','-nostdlib','-T',lib/'ldscripts/ip.x','ip.o','-o','IP.BIN'])
cd=out/'cd';cd.mkdir(exist_ok=True);shutil.copyfile(out/'A.BIN',cd/'A.BIN')
for name in ['ABS.TXT','BIB.TXT','CPY.TXT']:(cd/name).write_text('Private sprite replay preview. Not a complete game.\n')
license_path=a.toolchain.parent/'libyaul/LICENSE'
shutil.copyfile(license_path,cd/'LIBYAUL.TXT')
if a.scenes:shutil.copyfile(out/'SCENES.BIN',cd/'SCENES.BIN')
iso_layout=make_iso(cd,out/'IP.BIN',out/'punisher-preview.iso')
release=root/('outputs/scenes41' if a.scenes else 'outputs/live40' if a.live else 'outputs/preview39');release.mkdir(exist_ok=True)
shutil.copyfile(license_path,release/'LIBYAUL-LICENSE.txt')
image_name='punisher-scenes' if a.scenes else 'punisher-live' if a.live else 'punisher-preview'
shutil.copyfile(out/'punisher-preview.iso',release/(image_name+'.iso'))
(release/(image_name+'.cue')).write_text('FILE "'+image_name+'.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n')
meta={'scope':'Bootable sprite replay; precomputed native frames, no live game logic or backgrounds','binary_bytes':(out/'A.BIN').stat().st_size,
 'static_end':hex(sy['___end']),'diagnostics_address':hex(sy['_preview_diagnostics']),
 'iso_layout':iso_layout,'iso_sha256':hashlib.sha256((release/(image_name+'.iso')).read_bytes()).hexdigest()}
if a.live:meta.update(scope='Live translated A4E4 from one controlled entry seed; no prerecorded object lists. Other tasks/IRQ and backgrounds incomplete.',low_ram_end=hex(sy['___live_end']))
if a.scenes:meta.update(scope='5 frozen first-level scene fixtures: CD loading, VDP2 two-plane composition, VDP1 sprites. No game simulation.',low_ram_end=hex(sy['___scene_end']))
(out/'build.json').write_text(json.dumps(meta,indent=2));print(json.dumps(meta,indent=2))
