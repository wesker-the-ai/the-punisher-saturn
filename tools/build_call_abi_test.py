"""Build strict-ABI fixtures and a bounded real first-task segment privately."""
import argparse,json,os,subprocess,runpy,sys
from pathlib import Path
from capstone import Cs,CS_ARCH_M68K,CS_MODE_M68K_000,CS_MODE_BIG_ENDIAN

p=argparse.ArgumentParser()
p.add_argument('--toolchain',required=True,type=Path)
p.add_argument('--avp',required=True,type=Path)
p.add_argument('--startup',action='store_true')
p.add_argument('--video',action='store_true')
p.add_argument('--palette',action='store_true')
p.add_argument('--decimal',action='store_true')
p.add_argument('--inputs',action='store_true')
p.add_argument('--settings',action='store_true')
p.add_argument('--bootstrap',action='store_true')
p.add_argument('--presentation',action='store_true')
p.add_argument('--handoff',action='store_true')
p.add_argument('--scene',action='store_true')
p.add_argument('--indexed',action='store_true')
p.add_argument('--records',action='store_true')
p.add_argument('--roll',action='store_true')
p.add_argument('--panels',action='store_true')
p.add_argument('--sequence',action='store_true')
p.add_argument('--walk',action='store_true')
p.add_argument('--render',action='store_true')
p.add_argument('--lists',action='store_true')
p.add_argument('--actor',action='store_true')
p.add_argument('--demo',action='store_true')
p.add_argument('--interlude',action='store_true')
p.add_argument('--shared',action='store_true')
p.add_argument('--finale',action='store_true')
p.add_argument('--motion',action='store_true')
p.add_argument('--world',action='store_true')
a=p.parse_args();root=Path(__file__).resolve().parent.parent
if a.sequence:a.walk=True
if a.walk:a.render=True
if a.render:a.lists=True
if a.lists:a.actor=True
if a.actor:a.demo=True
if a.demo:a.interlude=True
if a.interlude:a.shared=True
if a.shared:a.finale=True
if a.finale:a.motion=True
if a.motion:a.world=True
if a.world:a.panels=True
if a.panels:a.roll=True
if a.roll:a.records=True
if a.records:a.indexed=True
if a.indexed:a.scene=True
if a.scene:a.handoff=True
if a.handoff:a.presentation=True
if a.presentation:a.bootstrap=True
if a.bootstrap:a.settings=True
if a.settings:a.inputs=True
if a.inputs:a.decimal=True
if a.decimal:a.palette=True
if a.palette:a.video=True
if a.video:a.startup=True
out=root/('work/sequence-test' if a.sequence else 'work/walk-test' if a.walk else 'work/render-test' if a.render else 'work/lists-test' if a.lists else 'work/actor-test' if a.actor else 'work/demo-test' if a.demo else 'work/interlude-test' if a.interlude else 'work/shared-test' if a.shared else 'work/finale-test' if a.finale else 'work/motion-test' if a.motion else 'work/world-test' if a.world else 'work/panels-test' if a.panels else 'work/roll-test' if a.roll else 'work/records-test' if a.records else 'work/indexed-test' if a.indexed else 'work/scene-test' if a.scene else 'work/handoff-test' if a.handoff else 'work/presentation-test' if a.presentation else 'work/bootstrap-test' if a.bootstrap else 'work/settings-startup-test' if a.settings else 'work/input-startup-test' if a.inputs else 'work/decimal-startup-test' if a.decimal else 'work/palette-startup-test' if a.palette else 'work/video-startup-test' if a.video else 'work/startup-test' if a.startup else 'work/call-abi-test');out.mkdir(parents=True,exist_ok=True)
env=dict(os.environ,PATH=str(a.toolchain/'bin')+os.pathsep+os.environ['PATH'])
adapter=out/'adapter'
world_meta=None
if a.world:
    from world_map_assets import collect
    payload,world_meta=collect((root/'work/roms/world.program.bin').read_bytes(),shared=a.shared,demo=a.demo)
    (out/'world-patches.bin').write_bytes(payload);(out/'world-assets.json').write_text(json.dumps(world_meta,indent=2))
def run_python(script,arguments,variables=None):
    previous_args=sys.argv[:];previous_env=dict(os.environ)
    try:
        os.environ.update(variables or {})
        sys.argv=[str(script),*map(str,arguments)]
        runpy.run_path(str(script),run_name='__main__')
    finally:
        sys.argv=previous_args;os.environ.clear();os.environ.update(previous_env)

natives=['a06','a3c','9c4','67d8','aed90','ada70','9ca4c'] if a.startup else ['a06','67a2']
if a.video:natives[natives.index('67d8')]='682c'
if a.palette:natives[natives.index('682c')]='6832'
if a.decimal:natives[natives.index('6832')]='6836'
if a.inputs:natives[natives.index('6836')]='683a'
if a.settings:natives[natives.index('683a')]='6848';natives.append('a92')
if a.bootstrap:natives[natives.index('6848')]='6856'
if a.presentation:natives[natives.index('6856')]='6910'
if a.handoff:natives[natives.index('6910')]='9e0';natives.extend(['82e0','9cad0','5524','8330'])
if a.scene:natives.remove('82e0');natives.extend(['82e4','a2ce'])
if a.indexed:
    natives.remove('a2ce');natives.extend(['a2da','126dc','12712','12720','12766','1277e','1287e','128e6'])
if a.records:
    natives.remove('126dc');natives.remove('1287e');natives.remove('128e6')
if a.roll:
    for gate in ['12712','12720','12766','1277e','a2da']:natives.remove(gate)
if a.panels:natives.remove('82e4');natives.append('82e8')
if a.world:natives.remove('82e8');natives.extend(['82ec','86b6','9966'])
if a.motion:natives.remove('9966');natives.append('9c9c')
if a.finale:natives.remove('9c9c');natives.append('9140')
if a.shared:natives.remove('9140')
if a.interlude:natives.remove('82ec');natives.extend(['82f0','9f2'])
if a.demo:natives.remove('82f0');natives.extend(['82f4','a72c'])
if a.actor:natives.remove('a72c');natives.append('a736')
if a.lists:natives.remove('a736');natives.append('a73c')
if a.render:natives.remove('a73c');natives.extend(['a750','15e20','159a0','5a1c'])
if a.walk:natives.remove('a750');natives.append('a754')
if a.sequence:natives.remove('a754');natives.remove('82f4')
if a.sequence:natives.append('82f4')
run_python(root/'tools/prepare_lifter.py',['--avp',a.avp,'--out',adapter,
    '--call-abi','--native',*natives])
md=Cs(CS_ARCH_M68K,CS_MODE_M68K_000|CS_MODE_BIG_ENDIAN)

def generate(program,map_name,ranges,functions,entries):
    folder=out/map_name;folder.mkdir(exist_ok=True)
    seen={}
    for begin,end in ranges:
        instructions=list(md.disasm(program.read_bytes()[begin:end],begin))
        if not instructions or instructions[-1].address+instructions[-1].size!=end:
            raise ValueError('Instruction boundary mismatch')
        seen.update({f'{i.address:x}':i.size for i in instructions})
    overlap=sorted({int(v,16) for v in natives}&{int(v,16) for v in seen})
    if overlap:raise ValueError('Native gates overlap recovered instructions: '+','.join(f'{v:x}' for v in overlap))
    if map_name=='startup-map':
        data=program.read_bytes();compares=[int(k,16) for k in seen if next(md.disasm(data[int(k,16):int(k,16)+16],int(k,16),count=1)).mnemonic.split('.')[0] in ('cmp','cmpi','cmpa','cmpm')]
        (out/'reference_cmp_addresses.json').write_text(json.dumps(compares))
    (folder/'cfg.json').write_text(json.dumps(dict(seen=seen,funcs=functions,tables={},leas={})))
    local_env=dict(env,PUNISHER_PROGRAM=str(program),LEARN_OUT=str(folder))
    run_python(adapter/'lift68k.py',[folder,'local',*entries],local_env)
    result=folder/'lifted_local.c'
    if a.world and map_name=='startup-map':
        text=result.read_text()
        for address,name in [('8666','punisher_world_header'),('96aa','punisher_world_layout')]+([('9966','punisher_world_motion')] if a.motion else [])+([('9c9c','punisher_world_finale')] if a.finale else [])+([('9140','punisher_world_shared')] if a.shared else [])+([('a0d4','punisher_interlude_body')] if a.interlude else [])+([('a4e4','punisher_demo_body')] if a.demo else [])+([('24bfc','punisher_actor_body')] if a.actor else [])+([('8fbfe','punisher_lists_body')] if a.lists else [])+([('14c2e','punisher_render_body')] if a.render else []):
            needle=f'void f_{address}(void){{'
            if text.count(needle)!=1:raise ValueError('World wrapper mismatch')
            text=text.replace(needle,f'void {name}(void){{')
        result.write_text(text)
    if a.panels and map_name=='startup-map':
        text=result.read_text();needle='void f_8464(void){'
        if text.count(needle)!=1:raise ValueError('Panel wrapper mismatch')
        result.write_text(text.replace(needle,'void punisher_panels_body(void){'))
    if a.decimal and map_name=='startup-map':
        text=result.read_text();needle='void f_6936(void){'
        if text.count(needle)!=1:raise ValueError('Decimal function wrapper mismatch')
        result.write_text(text.replace(needle,'void punisher_6936_body(void){'))
    if a.inputs and map_name=='startup-map':
        text=result.read_text();needle='void f_c3a(void){'
        if text.count(needle)!=1:raise ValueError('Input function wrapper mismatch')
        result.write_text(text.replace(needle,'void punisher_c3a_body(void){'))
    if a.palette and map_name=='fixture-map':
        with result.open('a') as f:
            f.write('\nu32 punisher_probe_read32(u32 a){return RD32(a);}\nvoid punisher_probe_write32(u32 a,u32 v){WR32(a,v);}\n')
    return result

fixture=bytearray(0x2000)
for address,code in ((0x100,'6100001e4eb9000001404e904e75'),
                     (0x120,'70074e75'),(0x140,'52804e75'),(0x160,'52804e75'),
                     (0x180,'2ebc000002204e75'),(0x200,'4eb9000001804e75')):
    code=bytes.fromhex(code);fixture[address:address+len(code)]=code
if a.indexed:
    fixture[0x300:0x306]=bytes.fromhex('4ebb001e4e75')
    for n in range(6):fixture[0x320+n*4:0x324+n*4]=bytes([0x74,n+1,0x4e,0x75])
program=out/'fixture.bin';program.write_bytes(fixture)
sources=[generate(program,'fixture-map',[(0x100,0x10e),(0x120,0x124),(0x140,0x144),(0x160,0x164),(0x180,0x188),(0x200,0x208),*([(0x300,0x306),(0x320,0x338)] if a.indexed else [])],
    [0x100,0x120,0x140,0x160,0x180,0x200,*([0x300,*range(0x320,0x338,4)] if a.indexed else [])],['100','120','140','160','180','200',*(['300',*[f'{v:x}' for v in range(0x320,0x338,4)]] if a.indexed else [])])]
if a.startup:
    extra=[(0x6916,0x6936),(0xd8c,0xdb2),(0x110e,0x112a)] if a.video else []
    functions=[0x6770,0x682c if a.video else 0x67d8,0x4f28,0x4e24,0xaed66,0xada34,0x9ca42]
    entries=['6770','4f28','4e24','aed66','ada34','9ca42']
    if a.video:functions.extend([0x6916,0xd8c,0x110e]);entries.extend(['6916','d8c','110e'])
    stop=0x6916 if a.handoff else 0x6910 if a.presentation else 0x6856 if a.bootstrap else 0x6848 if a.settings else 0x683a if a.inputs else 0x6836 if a.decimal else 0x6832 if a.palette else 0x682c if a.video else 0x67d8
    functions[1]=stop
    if a.palette:
        extra.append((0x4c14,0x4c88))
        functions.extend([0x4c14,0x4c24,0x4c32,0x4c40,0x4c4e,0x4c5c])
        entries.extend(['4c14','4c24','4c32','4c40','4c4e','4c5c'])
    if a.decimal:extra.append((0x6936,0x6986));functions.append(0x6936);entries.append('6936')
    if a.inputs:extra.append((0xc3a,0xd00));functions.append(0xc3a);entries.append('c3a')
    if a.settings:
        extra.extend([(0x6bea,0x6c60),(0x6d48,0x6eae),(0x6f36,0x6f92)])
        functions.extend([0x6bea,0x6d48,0x6daa,0x6e74,0x6f36,0x6f66,0x6f7c,0x6c5e])
        entries.extend(['6bea','6d48','6daa','6e74','6f36','6f66','6f7c','6c5e'])
    if a.bootstrap:
        extra.extend([(0x6a4e,0x6bbe),(0xadb10,0xadb4a)])
        functions.extend([0x6a4e,0xadb10,0xadb34]);entries.extend(['6a4e','adb10','adb34'])
    if a.presentation:extra.append((0xadb7c,0xadb8c));functions.append(0xadb7c);entries.append('adb7c')
    if a.handoff:
        extra.extend([(0x827c,0x82f4 if a.demo else 0x82f0 if a.interlude else 0x82ec if a.world else 0x82e8 if a.panels else 0x82e4 if a.scene else 0x82e0),(0x832a,0x8330),(0x9bd60,0x9bdb6),(0x9bdbc,0x9be10),(0x9be16,0x9be76),(0x9cac0,0x9cad0)])
        added=[0x827c,0x832a,0x9bd60,0x9bdbc,0x9be16,0x9be64,0x9be66,0x9cac0]
        functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.scene:
        extra.extend([(0xa22e,0xa33e if a.roll else 0xa2da if a.indexed else 0xa2ce),(0x8192,0x81ca)]);functions.extend([0xa22e,0x8192]);entries.extend(['a22e','8192'])
    if a.indexed:
        extra.extend([(0x12676,0x12698),(0x126a4,0x12794 if a.roll else 0x12712 if a.records else 0x126dc),(0x12794,0x1284e),(0x4c98,0x4ca6),(0x4cc2,0x4d08)])
        added=[0x12676,0x126a4,0x12794,0x127fe,0x12822,0x12826,0x1282a,0x4c98,0x4cc2]
        functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.records:
        extra.extend([(0x1284e,0x12a40),(0x12aa0,0x12b4a),(0x13036,0x1307e),(0xaede8,0xaee1a)])
        added=[0x126dc,0x1284e,0x1287e,0x12896,0x128ac,0x128e6,0x12902,0x12948,0x12982,0x129c8,0x12a08,0x12aa0,0x12ad6,0x12aea,0x13036,0x1303c,0xaede8]
        functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.roll:
        added=[0x12712,0x12720,0x12766,0x1277e];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.panels:
        extra.extend([(0x8464,0x8666),(0x4ca6,0x4cb4)]);functions.extend([0x8464,0x4ca6]);entries.extend(['8464','4ca6'])
    if a.world:
        extra.extend([(0x8666,0x86b6),(0x96aa,0x9966),(0x8156,0x818e)]);functions.extend([0x8666,0x96aa,0x8156]);entries.extend(['8666','96aa','8156'])
    if a.motion:
        extra.extend([(0x9966,0x9c9c),(0x4cb4,0x4cc2),(0x4fc0,0x4fc8),(0x4e52,0x4e72),(0xadcb4,0xadcde)])
        added=[0x9966,0x4cb4,0x4fc0,0x4e52,0xadcb4,0xadcc8,0xadcc6];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.finale:
        extra.extend([(0x9c9c,0xa0d4),(0x9480,0x96aa),(0x5600,0x560c),(0x4f02,0x4f28),(0x4fc8,0x4fdc),(0x5004,0x5018)])
        added=[0x9c9c,0x9480,0x964e,0x5600,0x4f02,0x4f0e,0x4fc8,0x5004];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.shared:
        extra.extend([(0x9140,0x92aa),(0xadaf2,0xadb10)])
        added=[0x9140,0xadaf2];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.interlude:
        extra.extend([(0xa0d4,0xa222),(0xaee58,0xaee76),(0xaedd8,0xaede8)])
        added=[0xa0d4,0xaee58,0xaedd8];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.demo:
        extra.extend([(0xa4e4,0xa7e2 if a.sequence else 0xa754 if a.walk else 0xa750 if a.render else 0xa73c if a.lists else 0xa736 if a.actor else 0xa72c),(0x7832,0x78f8),(0x7966,0x7970)])
        added=[0xa4e4,0x7832,0x7852,0x78d8,0x78e4,0x78ec,0x7966,0x8158,0x8194];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.actor:
        extra.extend([(0x24bfc,0x24c08),(0x24c0c,0x24c1e),(0x24c2e,0x24c72),(0x20824,0x2083c),(0x116c,0x11da),(0x13e6,0x141c)])
        added=[0x24bfc,0x24c0c,0x24c2e,0x20824,0x116c,0x13e6];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.lists:
        extra.append((0x8fbfe,0x8fc88));functions.append(0x8fbfe);entries.append('8fbfe')
    if a.render:
        extra.extend([(0x14c2e,0x14d0a),(0x14d82,0x14ffc),(0x15166,0x15168),(0x152c0,0x15384),(0x15b52,0x15b7e),(0x15e18,0x15e20),(0x15f44,0x15f46),(0xd10,0xd58)])
        added=[0x14c2e,0x14c94,0x14cb4,0x14d82,0x14f00,0x14f02,0x14f24,0x14f46,0x14f68,0x14f76,0x14f9a,0x14fcc,0x15166,0x152c0,0x15b52,0x15b7c,0x15e18,0x15f44,0xd10];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.walk:
        extra.extend([(0x24c72,0x24c96),(0xdee,0xe14)])
        added=[0x24c72,0x1174,0xdee];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    if a.sequence:
        extra.extend([(0x24c96,0x24d00),(0x15206,0x152c0),(0x1563e,0x15736)])
        added=[0x24c7e,0x24c96,0x24ca8,0x24cbc,0x24cd0,0x24ce4,0x24cf6,0x24cf8,0x15206,0x1563e];functions.extend(added);entries.extend(f'{v:x}' for v in added)
    sources.append(generate(root/'work/roms/world.program.bin','startup-map',
        [(0x6770,stop),(0x4f28,0x4f34),(0x4e24,0x4e52),
         (0xaed66,0xaed90),(0xada34,0xada70),(0x9ca42,0x9ca4c),*extra],functions,entries))
else:
    sources.append(generate(root/'work/roms/world.program.bin','first-task-map',[(0x6770,0x67a2)],
        [0x6770,0x67a2],['6770']))
sources.extend(root/s for s in ('saturn/punisher_coroutine.c','saturn/punisher_coroutine_switch.S',
    'saturn/punisher_tasks.c','saturn/punisher_task_call.c',
    'tools/startup_test.c' if a.startup else 'tools/call_abi_test.c'))
if a.video:sources.append(root/'saturn/cpsdash_video_ram.c')
if a.decimal:sources.append(root/'saturn/punisher_decimal.c')
if a.inputs:sources.append(root/'saturn/punisher_inputs.c')
if a.settings:sources.append(root/'saturn/punisher_eeprom.c')
cc=a.toolchain/'bin/sh-elf-gcc.exe';objects=[]
flags=['-m2','-mb','-O2','-std=c99','-ffreestanding','-fno-builtin','-ffixed-r14',
       '-Werror=implicit-function-declaration','-Werror=implicit-int','-I',str(root/'saturn')]
if a.video:flags.append('-DPUNISHER_VIDEO_STARTUP=1')
if a.palette:flags.append('-DPUNISHER_PALETTE_STARTUP=1')
if a.decimal:flags.append('-DPUNISHER_DECIMAL_STARTUP=1')
if a.inputs:flags.append('-DPUNISHER_INPUT_STARTUP=1')
if a.settings:flags.append('-DPUNISHER_SETTINGS_STARTUP=1')
if a.bootstrap:flags.append('-DPUNISHER_BOOTSTRAP=1')
if a.presentation:flags.append('-DPUNISHER_PRESENTATION=1')
if a.handoff:flags.append('-DPUNISHER_HANDOFF=1')
if a.scene:flags.append('-DPUNISHER_SCENE=1')
if a.indexed:flags.append('-DPUNISHER_INDEXED=1')
if a.records:flags.append('-DPUNISHER_RECORDS=1')
if a.roll:flags.append('-DPUNISHER_ROLL=1')
if a.panels:flags.append('-DPUNISHER_PANELS=1')
if a.sequence:flags.append('-DPUNISHER_SEQUENCE=1')
if a.walk:flags.append('-DPUNISHER_WALK=1')
if a.render:flags.append('-DPUNISHER_RENDER=1')
if a.lists:flags.append('-DPUNISHER_LISTS=1')
if a.actor:flags.append('-DPUNISHER_ACTOR=1')
if a.demo:flags.append('-DPUNISHER_DEMO=1')
if a.interlude:flags.append('-DPUNISHER_INTERLUDE=1')
if a.shared:flags.append('-DPUNISHER_SHARED=1')
if a.finale:flags.append('-DPUNISHER_FINALE=1')
if a.motion:flags.append('-DPUNISHER_MOTION=1')
if a.world:flags.extend(['-DPUNISHER_WORLD=1',f'-DWORLD_PATCH_BYTES={world_meta["payload_bytes"]}',f'-DWORLD_SHADOW_BYTES={world_meta["shadow_bytes"]}'])
for index,source in enumerate(sources):
    obj=out/f'part{index}.o';objects.append(str(obj))
    subprocess.run([str(cc),*flags,'-c',str(source),'-o',str(obj)],env=env,check=True,timeout=30)
entry='_startup_test' if a.startup else '_first_task_test'
(out/'test.ld').write_text('ENTRY('+entry+')\nSECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; .test_snapshots 0x00200000 (NOLOAD) : { *(.test_snapshots) } .test_rom 0x00260000 (NOLOAD) : { *(.test_rom) } }\n')
subprocess.run([str(cc),'-m2','-mb','-nostdlib','-T',str(out/'test.ld'),*objects,'-lgcc','-o',str(out/'test.elf')],env=env,check=True,timeout=30)
subprocess.run([str(a.toolchain/'bin/sh-elf-objcopy.exe'),'-O','binary',str(out/'test.elf'),str(out/'test.bin')],env=env,check=True,timeout=30)
nm=subprocess.run([str(a.toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'test.elf')],env=env,check=True,capture_output=True,text=True,timeout=30).stdout
sy={line.split()[2]:int(line.split()[0],16) for line in nm.splitlines() if len(line.split())==3}
sy['image_base']=0x06004000
(out/'symbols.json').write_text(json.dumps(sy,indent=2))
print('Built strict call ABI and first task segment:',out)
