"""Build the logic-only boot test (saturn/boot_main.c): the whole translated
program from reset on the native task kernel. No video or sound.

The translated code is linked at the cartridge's cached address and written
to CODE.BIN; A.BIN holds the runtime. The program ROM goes to ROM.BIN
(private: the image must not be distributed).

Example, from punisher-work/:
  python tools/build_boot.py --toolchain <gnu-sh> --lift work/host62/build --out work/boot65/build --date 20261204
"""
import argparse,hashlib,json,os,shutil,struct,subprocess,sys
from pathlib import Path
from make_preview_iso import make_iso
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser()
p.add_argument('--toolchain',required=True,type=Path,help='gnu-sh folder (bin/sh-elf-gcc.exe inside)')
p.add_argument('--lift',required=True,type=Path,help='Host-check build folder with lift/lifted_mem.c and dispatch.c')
p.add_argument('--program',type=Path,default=root/'work/roms/world.program.bin')
p.add_argument('--out',required=True,type=Path,help='Build folder')
p.add_argument('--date',required=True,help='Release date YYYYMMDD for the disc header')
p.add_argument('--name',default='punisher-boot')
p.add_argument('--opt',default='-Os',help='Optimisation of the translated code')
p.add_argument('--define',action='append',default=[],help='C macro for the runtime, e.g. BOOT_NO_HASH (repeatable)')
p.add_argument('--video',type=Path,help='Graphics pack: PGFS (tools/gfx_pack_shared.py) or PGFZ (tools/gfx_pack.py --block 2048): builds the variant with picture (PUNISHER_VIDEO)')
p.add_argument('--select-scene',type=Path,help='With --menu: the scene of the player select screen with nobody in yet (both portraits and both PRESS nP START signs; scene_make with signs=). Play Game waits on it for Start when PLAYER SELECT is on')
p.add_argument('--menu',type=Path,help='Background of the menus: a scene of tools/host/scene_make.c taken at the title screen (PUNISHER_MENU: Start in the attract mode opens Play Game / Options)')
p.add_argument('--loading',type=Path,help='punisher_loading_data.h of tools/loading_screen.py: the loading screen (PUNISHER_LOADING)')
p.add_argument('--nocart',type=Path,help='folder of tools/nocart_screen.py (img_en.bin, img_en_bad.bin, ja, es): NOCART.BIN on the disc, the warning shown without the 4 MB RAM cartridge')
p.add_argument('--regions',type=Path,help='REGION.BIN of tools/region_table.py (made from the regional ROMs the user has): goes to the disc and the menu shows the REGION row with its regions')
p.add_argument('--sound-ja',type=Path,help='Folder of tools/sound_pack.py --sets with the effect sets of the Japanese version (its voices): they go to the disc as SNJn.BIN, loaded when LANGUAGE is JAPANESE')
p.add_argument('--sound-test',type=Path,help='Folder of tools/sound_pack.py --sets with every effect in a few sets, in the order of the codes: the banks of the menu\'s sound test (SNTn.BIN), so that going through it loads little')
p.add_argument('--sound-test-ja',type=Path,help='The same with the Japanese voices (SNUn.BIN)')
p.add_argument('--sound',type=Path,help='Folder of tools/sound_pack.py (SND.BIN and trackNN.bin): builds with sound (PUNISHER_SOUND) and adds the CD audio tracks to the cue sheet')
p.add_argument('--title',default='PUNISHER LOGIC BOOT TEST');p.add_argument('--disc-version',default='V0.065',help='Version in the disc header (V1.000 for a release)');p.add_argument('--volume',help='ISO 9660 volume name (default PUNISHER_PREVIEW); the volume set, publisher, preparer and application fields get the title')
p.add_argument('--lift-define',action='append',default=[],help='C macro for the translated code, e.g. PUNISHER_MEM_CALLS (repeatable)')
p.add_argument('--hot',type=Path,help='Addresses of the functions that run most (tools/hot_functions.py): compiled for speed, with memory accesses in line even under PUNISHER_MEM_CALLS')
p.add_argument('--ram-code',type=Path,help='Addresses of translated functions, the most executed first (tools/hot_functions.py): as many as fit in --ram-budget go to high RAM instead of the cartridge, with the memory helpers and the dispatcher. On the console code read from the cartridge is several times slower to fetch')
p.add_argument('--ram-budget',type=int,default=100000,help='Bytes of translated functions that --ram-code may move to high RAM')
p.add_argument('--hot-opt',default='Os',help='Optimisation of the --hot functions (O2, Os)')
p.add_argument('--hot-fast',type=Path,help='Addresses of the few functions, among those of --hot, compiled with -O2 (it nearly doubles their size)')
p.add_argument('--native',default='all',help='Functions kept as translated code: a file of addresses (tools/hot_functions.py --share 1), all, or none. The rest runs in the 68000 interpreter (saturn/punisher_interp.h)')
a=p.parse_args()
if a.video:a.video=a.video.resolve();a.define.append('PUNISHER_VIDEO')
if a.sound:a.sound=a.sound.resolve();a.define.append('PUNISHER_SOUND')
if a.loading:a.loading=a.loading.resolve();a.define.append('PUNISHER_LOADING')
if a.menu:a.menu=a.menu.resolve();a.define.append('PUNISHER_MENU')
a.lift=a.lift.resolve();a.program=a.program.resolve();toolchain=a.toolchain.resolve();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
lib=toolchain/'sh-elf/lib';env=dict(os.environ,PATH=str(toolchain/'bin')+os.pathsep+os.environ['PATH']);cc=toolchain/'bin/sh-elf-gcc.exe'
def run(args):subprocess.run(list(map(str,args)),cwd=out,env=env,check=True)
# With PUNISHER_SLAVE the second SH-2 runs the picture plan: its stack goes below the master's, in free high RAM.
SLAVE_STACK='0x060f6000' if 'PUNISHER_SLAVE' in a.define else '0x06001e00'
common=['-m2','-mb','-ffixed-r14','-ffunction-sections','-fdata-sections']
runtime=[*common,'-O2','-std=gnu99','-ffreestanding','-fno-builtin','-Werror=implicit-function-declaration','-I',root/'saturn','-I',toolchain/'sh-elf/include/yaul',*(['-I',a.loading.parent] if a.loading else []),*(['-I',a.sound] if a.sound else []),*(['-I',out] if a.menu else []),*['-D'+d for d in a.define]]
headers=list((root/'saturn').glob('*.h'))
# Translated code or interpreter, function by function (tools/punisher_cold.py).
import re,punisher_cold
source_text=(a.lift/'lift/lifted_mem.c').read_text(encoding='utf-8')
defined={int(x,16) for x in re.findall(r'^void f_([0-9a-f]+)\(void\)\{',source_text,re.M)}
declared={int(x,16) for x in re.findall(r'^extern void f_([0-9a-f]+)\(void\);',source_text,re.M)}
sets=json.loads((a.lift/'lift/dispatch_sets.json').read_text())
source_text,compiled,stubs=punisher_cold.apply(source_text,punisher_cold.read_list(a.native),({0xaa6}|set(sets['cont']))&defined)
def put(path,text):
    if not path.exists() or path.read_text(encoding='utf-8')!=text:path.write_text(text,encoding='utf-8',newline='\n')
put(out/'dispatch.c',punisher_cold.dispatch(compiled,stubs,sorted(declared-defined),sets))
if a.hot:
    # The chosen functions between two blocks of directives; everything else as it was.
    HOT_ON='''#pragma GCC push_options
#pragma GCC optimize("HOTOPT")
#if !defined(HOST)&&defined(PUNISHER_MEM_CALLS)
#undef RD8
#undef RD16
#undef RD32
#undef WR8
#undef WR16
#undef WR32
#define RD8(a) (*PA(volatile u8,(u32)(a)))
#define RD16(a) (*PA(volatile u16,(u32)(a)))
#define RD32(a) punisher_page_read32((u32)(a))
#define WR8(a,v) (*PA(volatile u8,(u32)(a))=(v))
#define WR16(a,v) (*PA(volatile u16,(u32)(a))=(v))
#define WR32(a,v) punisher_page_write32((u32)(a),(v))
#endif
'''
    HOT_OFF='''#pragma GCC pop_options
#if !defined(HOST)&&defined(PUNISHER_MEM_CALLS)
#undef RD8
#undef RD16
#undef RD32
#undef WR8
#undef WR16
#undef WR32
#define RD8(a) ((u8)punisher_r8((u32)(a)))
#define RD16(a) ((u16)punisher_r16((u32)(a)))
#define RD32(a) punisher_r32((u32)(a))
#define WR8(a,v) punisher_w8((u32)(a),(v))
#define WR16(a,v) punisher_w16((u32)(a),(v))
#define WR32(a,v) punisher_w32((u32)(a),(v))
#endif
'''
    hot={'f_'+x.strip() for x in a.hot.read_text().split()};fast={'f_'+x.strip() for x in a.hot_fast.read_text().split()} if a.hot_fast else set()
    assert fast<=hot;text=[];inside=False;found=0;head=re.compile(r'^void (f_[0-9a-f]+)\(void\)\{')
    assert {int(x[2:],16) for x in hot}<=compiled,'--hot functions must be among the --native ones'
    for line in source_text.splitlines(True):
        m=head.match(line)
        if m and m[1] in hot:
            assert not inside;text.append(HOT_ON.replace('HOTOPT','O2' if m[1] in fast else a.hot_opt));inside=True;found+=1
        text.append(line)
        if inside and line.rstrip('\n')=='}':text.append(HOT_OFF);inside=False
    assert not inside and found==len(hot),(found,len(hot))
    source_text=''.join(text)
if a.sound:
    # The one instruction that completes a sound packet (4e10: clr.b 31(a0), a0=F18001) hands it to the sound driver.
    # Translated code writes the shared RAM directly; interpreted code goes through IOW8, hooked in boot_main.c.
    SITE='P(0x4e10u);';lines=source_text.splitlines(True);at=[i for i,l in enumerate(lines) if l.startswith(SITE)]
    if at:
        assert len(at)==1 and 'WR8((a0+(31))' in lines[at[0]],lines[at[0]]
        lines[at[0]]=lines[at[0]].rstrip('\n')+'punisher_sound_sent();\n';lines[0]+='extern void punisher_sound_sent(void);\n';source_text=''.join(lines)
if a.menu:
    # Stage select of the menu: right after the game clears the stage number of a new game (7c5e), where its own test
    # flag would set another one (7c6a..7c72).
    # (At 7c76, where both ways meet: in free play the game's test switch is on and 7c72 would overwrite the stage.)
    lines=source_text.splitlines(True);at=[i for i,l in enumerate(lines) if l.startswith('L7c76:;P(0x7c76u);')]
    assert len(at)==1 and 'WR16((a5+(-9522))' in lines[at[0]],'7c76 is not translated code in this build'
    lines[at[0]]=lines[at[0]].rstrip('\n')+'punisher_stage_hook();\n';lines[0]+='extern void punisher_stage_hook(void);extern int punisher_area_force(void);extern int punisher_area_hurry(void);extern void punisher_scores_hook(void);\n'
    # SYSTEM MEMORY (boot_main.c): the score table kept by the program goes back in when the game has made its own
    # (routine 6936, at its RTS 6984).
    at=[i for i,l in enumerate(lines) if l.startswith('P(0x6984u);{punisher_rts();')]
    assert len(at)==1,'6984 is not translated code in this build'
    lines[at[0]]='punisher_scores_hook();'+lines[at[0]]
    # The ending (task 10f06; 116f8 is past its car scene, before the text, whoever the players are): a whole game
    # on HARDEST opens the stage select for good (boot_main.c).
    at=[i for i,l in enumerate(lines) if l.startswith('P(0x116f8u);{{u16 v=((u16)0x9u);')]
    assert len(at)==1,'116f8 is not translated code in this build'
    lines[at[0]]='punisher_ending_hook();'+lines[at[0]];lines[0]+='extern void punisher_ending_hook(void);\n'
    # Start at an area (boot_main.c, analysis/avance_101.md): while the game is being taken to the area asked, state C
    # does not wait for the players to stand (7da2), its script does not wait for them to reach the way out (10790,
    # 107ae, 107cc) and its timed waits end at once (10742, 10758).
    at=[i for i,l in enumerate(lines) if l.startswith('P(0x7da2u);{if(fz)goto L7de2;}')]
    assert len(at)==1,'7da2 is not translated code in this build'
    lines[at[0]]=lines[at[0]].replace('if(fz)','if(fz||punisher_area_force())',1)
    for site,back in (('10790','1077a'),('107ae','10798'),('107cc','107b6')):
        at=[i for i,l in enumerate(lines) if l.startswith('P(0x%su);{if(!fz)goto L%s;}'%(site,back))]
        assert len(at)==1,site+' is not translated code in this build'
        lines[at[0]]=lines[at[0]].replace('if(!fz)','if(!fz&&!punisher_area_force())',1)
    for site in ('10742','10758'):
        at=[i for i,l in enumerate(lines) if l.startswith('P(0x%su);{if(!0){d7='%site)]
        assert len(at)==1,site+' is not translated code in this build'
        lines[at[0]]=lines[at[0]].replace('if(!0)','if(punisher_area_hurry())d7&=0xffff0000u;if(!0)',1)
    source_text=''.join(lines)
import punisher_lang_sites
source_text,_lang_sites=punisher_lang_sites.apply(source_text)   # LANGUAGE: saturn/punisher_lang.c
lifted=out/'lifted_run.c';put(lifted,source_text)
jobs=[(lifted,'lifted.o',[*common,a.opt,'-w','-I',root/'saturn',*['-D'+d for d in a.lift_define]],[root/'saturn'/'punisher_interp.h',root/'saturn'/'punisher_lang_code.h']),
      (out/'dispatch.c','dispatch.o',[*common,a.opt,'-w','-DDISPATCH_TABLE=__attribute__((section(".cart_tables")))'],[])]   # the search tables stay in the cartridge even when the dispatcher runs from RAM
jobs+=[(root/'saturn'/n,Path(n).stem+'.o',runtime,headers) for n in ('boot_main.c','punisher_board.c','punisher_eeprom.c','punisher_decimal.c','punisher_coroutine.c','punisher_coroutine_switch.S')+(('punisher_video.c','punisher_screen.c','punisher_gfx_store.c','punisher_inflate.c','punisher_unpack.c','cpsdash_objects.c') if a.video else ())+(('punisher_sound.c',) if a.sound else ())+(('punisher_menu.c','punisher_hudfit.c','punisher_lang.c') if a.menu else ())]
if a.menu:   # the scene goes to the cartridge with the translated code (private data, generated in the build folder)
    def psnd(f):
        d=f.read_bytes();assert d[0x20:0x24]==b'PSND',f
        clips,musics=int.from_bytes(d[0x26:0x28],'big'),int.from_bytes(d[0x28:0x2a],'big')
        return [int.from_bytes(d[0x30+i*16:0x32+i*16],'big') for i in range(clips)],[int.from_bytes(d[0x30+clips*16+i*4:0x32+clips*16+i*4],'big') for i in range(musics)]
    test_sets={};test_music=[]
    for n,f in enumerate(sorted(a.sound.glob('SND[0-9].BIN')) if a.sound else ()):
        codes,music=psnd(f);test_music=sorted(set(test_music)|set(music))
        for c in codes:test_sets[c]=test_sets.get(c,0)|1<<int(f.stem[3])
    order=sorted(test_sets)
    bank={}
    for f in sorted(a.sound_test.glob('SND[0-9].BIN')) if a.sound_test else ():
        for c in psnd(f)[0]:bank[c]=int(f.stem[3])
    if bank:
        assert set(bank)==set(order),'the sound test banks and the sets of the game do not have the same effects'
        for f in sorted(a.sound_test_ja.glob('SND[0-9].BIN')) if a.sound_test_ja else ():   # the Japanese voices 22..2F stand for B0..BD, in the same bank
            for c in psnd(f)[0]:assert bank.get(c+0xb0-0x22 if 0x22<=c<=0x2f else c)==int(f.stem[3]),(f.name,hex(c))
    put(out/'punisher_test_data.h','enum{PUNISHER_TEST_MUSICS=%d,PUNISHER_TEST_SOUNDS=%d};\n'%(len(test_music),len(order))+''.join('static const %s punisher_test_%s[] __attribute__((section(".cart_data"),aligned(4)))={%s};\n'%(t,k,','.join(map(str,v or [0]))) for t,k,v in (('uint16_t','music',test_music),('uint16_t','sound',order),('uint8_t','sets',[test_sets[c] for c in order]))+((('uint8_t','bank',[bank[c] for c in order]),) if bank else ()))+('#define PUNISHER_TEST_BANKS %d\n'%(max(bank.values())+1) if bank else ''))
    print('sound test: %d musics, %d effects'%(len(test_music),len(order)))
    def scene_pack(d):
        # Runs of equal 32-bit words: (count, 1, word) or (count, 0, count words); boot_main.c scene_unpack. The cartridge has no room for the scenes as they are.
        import struct as _s
        assert len(d)%4==0
        w=[d[i:i+4] for i in range(0,len(d),4)];o=bytearray();i=0
        while i<len(w):
            j=i
            while j<len(w) and w[j]==w[i] and j-i<65535:j+=1
            if j-i>=2:o+=_s.pack('>HH',j-i,1)+w[i];i=j;continue
            j=i
            while j<len(w) and j-i<65535 and not (j+1<len(w) and w[j]==w[j+1]):j+=1
            o+=_s.pack('>HH',j-i,0)+b''.join(w[i:j]);i=j
        return bytes(o)
    scenes=[('menu',a.menu)]+([('select',a.select_scene)] if a.select_scene else [])
    put(out/'punisher_menu_data.h',''.join('enum{PUNISHER_%s_SCENE_BYTES=%d};static const uint8_t punisher_%s_scene[] __attribute__((section(".cart_data"),aligned(4)))={%s};\n'%(k.upper(),len(p.read_bytes()),k,','.join(map(str,scene_pack(p.read_bytes())))) for k,p in scenes)+('#define PUNISHER_SELECT_SCENE 1\n' if a.select_scene else ''))
objects=[]
for source,name,flags,deps in jobs:
    obj=out/name;objects.append(obj);stamp=out/(name+'.flags');recipe=' '.join(map(str,flags))
    newest=max(f.stat().st_mtime for f in [source,*deps])
    if obj.exists() and stamp.exists() and stamp.read_text()==recipe and obj.stat().st_mtime>newest:continue
    print('compiling',source.name,flush=True);run([cc,*flags,'-c',source,'-o',obj]);stamp.write_text(recipe)
cart_objects='*lifted.o(.text .text.* .rodata .rodata.*) *dispatch.o(.text .text.* .rodata .rodata.* .cart_tables) *(.cart_data)';ram_code=None
if a.ram_code:
    # The chosen functions change section name (.text.f_X -> .hot.f_X): the cartridge rule no longer takes them and .text does.
    objdump=toolchain/'sh-elf/bin/objdump.exe';objcopy=toolchain/'bin/sh-elf-objcopy.exe'
    listing=subprocess.run([str(objdump),'-h',str(out/'lifted.o')],env=env,capture_output=True,text=True,check=True).stdout
    sizes={x.split()[1]:int(x.split()[2],16) for x in listing.splitlines() if len(x.split())>=7 and x.split()[1].startswith('.text.')}
    chosen=[s for s in sizes if s.startswith('.text.punisher_') and 'interp' not in s];used=0;taken=0
    for name in a.ram_code.read_text().split():
        s='.text.f_'+name.strip()
        if s not in sizes or used+sizes[s]>a.ram_budget:continue
        chosen.append(s);used+=sizes[s];taken+=1
    (out/'ram_code.rsp').write_text('\n'.join(f'--rename-section {s}=.hot{s[5:]}' for s in chosen)+'\n')
    run([objcopy,'@ram_code.rsp','lifted.o','lifted_ram.o']);objects=[out/'lifted_ram.o' if o.name=='lifted.o' else o for o in objects]
    cart_objects='*lifted_ram.o(.text .text.* .rodata .rodata.*) *dispatch.o(.cart_tables) *(.cart_data)';ram_code=dict(functions=taken,function_bytes=used,helpers=len(chosen)-taken,helper_bytes=sum(sizes[s] for s in chosen)-used)
text=(lib/'ldscripts/yaul.x').read_text()
memory='LENGTH = 0x000FC000'
assert text.count(memory)==1 and text.count('SECTIONS\n{')==1
text=text.replace(memory,memory+'\n  low (Wx) : ORIGIN = 0x00200000, LENGTH = 0x00100000\n  cart (Wx) : ORIGIN = 0x02400000, LENGTH = 0x00380000')
# The translated code must match before the general .text rule.
text=text.replace('SECTIONS\n{','SECTIONS\n{\n  .cart 0x02400000 : { '+cart_objects+' . = ALIGN(4); ___cart_code_end = .; } > cart\n')
text=text.replace('  .text :','  .text 0x06004000 :',1)
assert text.count('     *(.text)\n')==1;text=text.replace('     *(.text)\n','     *(.text)\n     *(.hot.*)\n')
at=text.rfind('}');text=text[:at]+'.game_rom_low 0x00200000 (NOLOAD) : { *(.game_rom_low) } > low\n'+text[at:]
for section in ('.text 0x06004000 :','.rodata :','.data :','.bss :'):assert section in text,section
# Sections after .cart default to the last region used: pin them to ram.
import re
text=re.sub(r'(\n  \.(?:text 0x06004000|rodata|data|bss) :\n  \{.*?\n  \})',lambda m:m[1]+' > ram',text,flags=re.S)
ld=out/'boot.ld';ld.write_text(text)
run([cc,'-m2','-mb','-nostdlib','-static','-T',ld,'-L',lib,lib/'crt0.o',lib/'init.o',*objects,'-Wl,--defsym=___master_stack=0x060ff000','-Wl,--defsym=___slave_stack='+SLAVE_STACK,'-Wl,--gc-sections','-Wl,-Map,boot.map','-lyaul','-lgcc','-o','boot.elf'])
objcopy=toolchain/'bin/sh-elf-objcopy.exe'
run([objcopy,'-O','binary','-R','.cart','boot.elf','A.BIN']);run([objcopy,'-O','binary','-j','.cart','boot.elf','CODE.BIN'])
nm=subprocess.run([str(toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'boot.elf')],env=env,capture_output=True,text=True,check=True).stdout
sy={x.split()[2]:int(x.split()[0],16) for x in nm.splitlines() if len(x.split())==3};(out/'symbols.json').write_text(json.dumps(sy,indent=2))
code=(out/'CODE.BIN').stat().st_size;binary=(out/'A.BIN').stat().st_size
assert sy['___end']<(0x060f0000 if 'PUNISHER_SLAVE' in a.define else 0x060e8000),f"High RAM leaves insufficient stack margin: end {sy['___end']:x}"
pack=a.video.read_bytes() if a.video else b''
room=0x380000-((len(pack)+2047)&~2047)
assert code<=room,f'Translated code ({code}) and packed graphics ({len(pack)}) do not fit before the ROM pages in the cartridge'
assert binary<0x100000,'A.BIN is not the high-RAM image alone'
# The sums boot_main.c checks after loading (load_sums): CODE.BIN, ROM.BIN and GFX.BIN as big-endian words, rotate and add.
def words_sum(data,s=0):
    data=data+bytes(-len(data)%4)
    for (w,) in struct.iter_unpack('>I',data):s=(((s<<1)|(s>>31))+w)&0xffffffff
    return s
if '_load_sums' in sy:
    image=bytearray((out/'A.BIN').read_bytes());at=sy['_load_sums']-0x06004000
    assert image[at:at+16]==struct.pack('>4I',0x53554d30,0,0,0),'load_sums not where A.BIN should have it'
    image[at:at+16]=struct.pack('>4I',0x53554d31,words_sum((out/'CODE.BIN').read_bytes()),words_sum(a.program.read_bytes()),words_sum(pack) if pack else 0)
    (out/'A.BIN').write_bytes(bytes(image))
ipdir=toolchain/'share/yaul/ip';ip=(ipdir/'ip.sx').read_text()
values={'VERSION':a.disc_version,'RELEASE_DATE':a.date,'AREAS':'JTUBKAEL'.ljust(10),'PERIPHERALS':'J'.ljust(16),'TITLE':a.title.ljust(112),'MASTER_STACK_ADDR':'0x060ff000','SLAVE_STACK_ADDR':SLAVE_STACK,'1ST_READ_ADDR':'0x06004000','1ST_READ_SIZE':'0'}
for key,val in values.items():ip=ip.replace('$'+key,val)
(out/'ip.S').write_text(ip);run([cc,'-m2','-mb','-c','ip.S','-Wa,-I'+str(ipdir),'-o','ip.o']);run([cc,'-m2','-mb','-nostdlib','-T',lib/'ldscripts/ip.x','ip.o','-o','IP.BIN'])
cd=out/'cd';cd.mkdir(exist_ok=True)
for file in ['A.BIN','CODE.BIN']:shutil.copyfile(out/file,cd/file)
rom=a.program.read_bytes();assert len(rom)==0x180000;(cd/'ROM.BIN').write_bytes(rom)
if (cd/'REGION.BIN').exists():(cd/'REGION.BIN').unlink()
if (cd/'NOCART.BIN').exists():(cd/'NOCART.BIN').unlink()
if a.nocart:   # the warning without the RAM cartridge (tools/nocart_screen.py): six pictures of 21 sectors, in the order boot_main.c reads them
    data=b''
    for name in ('en','en_bad','ja','ja_bad','es','es_bad'):
        d=(a.nocart/f'img_{name}.bin').read_bytes();assert len(d)==32+352*240//2,name;data+=d+bytes(43008-len(d))
    (cd/'NOCART.BIN').write_bytes(data)
if a.regions:
    data=a.regions.read_bytes();assert data[:4]==b'PREG' and len(data)<=256,a.regions;(cd/'REGION.BIN').write_bytes(data+bytes(2048-len(data)))
if a.video:(cd/'GFX.BIN').write_bytes(pack)
elif (cd/'GFX.BIN').exists():raise SystemExit('GFX.BIN left in the build folder by a build with --video: use another --out')
if a.sound:
    # One image of SCSP RAM, or one per set of effects (sound_pack.py --sets): SND0.BIN, SND1.BIN...
    images=sorted(a.sound.glob('SND[0-9].BIN')) or [a.sound/'SND.BIN'];sound=b''
    for old in cd.glob('SND*.BIN'):old.unlink()
    for image in images:
        data=image.read_bytes();assert len(data)<=0x80000 and not len(data)&2047,image.name;(cd/image.name).write_bytes(data);sound+=data
    for old in cd.glob('SNJ*.BIN'):old.unlink()
    for image in sorted(a.sound_ja.glob('SND[0-9].BIN')) if a.sound_ja else ():   # the sets with the Japanese voices (LANGUAGE): SNJn.BIN
        data=image.read_bytes();assert len(data)<=0x80000 and not len(data)&2047,image.name;(cd/('SNJ'+image.name[3:])).write_bytes(data)
    for old in list(cd.glob('SNT*.BIN'))+list(cd.glob('SNU*.BIN')):old.unlink()
    for folder,name in ((a.sound_test,'SNT'),(a.sound_test_ja,'SNU')):   # the banks of the sound test
        for image in sorted(folder.glob('SND[0-9].BIN')) if folder else ():
            data=image.read_bytes();assert len(data)<=0x80000 and not len(data)&2047,image.name;(cd/(name+image.name[3:])).write_bytes(data)
elif list(cd.glob('SND*.BIN')):raise SystemExit('SND.BIN left in the build folder by a build with --sound: use another --out')
shutil.copyfile(toolchain.parent/'libyaul/LICENSE',cd/'LIBYAUL.TXT')
for file in ['ABS.TXT','BIB.TXT','CPY.TXT']:(cd/file).write_text('Private test. Requires 4 MiB RAM cartridge. No audio.\n')
layout=make_iso(cd,out/'IP.BIN',out/(a.name+'.iso'),a.volume.encode('ascii'),a.title.encode('ascii')) if a.volume else make_iso(cd,out/'IP.BIN',out/(a.name+'.iso'))
cue=f'FILE "{a.name}.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n';tracks=[]
if a.sound:
    # CD audio: raw 44.1 kHz 16-bit stereo little-endian files, one per track, in the order of their numbers.
    for n,source in enumerate(sorted(a.sound.glob('track[0-9][0-9].bin'))):
        assert source.name==f'track{n+2:02d}.bin' and source.stat().st_size%2352==0,source.name
        name=f'{a.name}-{source.name}';tracks.append(name)
        if not (out/name).exists() or (out/name).stat().st_size!=source.stat().st_size or (out/name).stat().st_mtime<source.stat().st_mtime:shutil.copyfile(source,out/name)
        cue+=f'FILE "{name}" BINARY\n  TRACK {n+2:02d} AUDIO\n'+('    PREGAP 00:02:00\n' if n==0 else '')+'    INDEX 01 00:00:00\n'
(out/(a.name+'.cue')).write_text(cue)
meta={'runtime_bytes':binary,'translated_code_bytes':code,'ram_code':ram_code,'high_ram_end':f"{sy['___end']:x}",'translated_functions':len(compiled),'interpreted_functions':len(defined)-len(compiled),'packed_graphics_bytes':len(pack),'sound_bytes':len(sound) if a.sound else 0,'audio_tracks':tracks,'cartridge_free_before_rom':room-code,'defines':a.define,'high_ram_end':hex(sy['___end']),'iso_sha256':hashlib.sha256((out/(a.name+'.iso')).read_bytes()).hexdigest(),'iso_layout':layout}
(out/'build.json').write_text(json.dumps(meta,indent=2));print(json.dumps(meta,indent=2))
