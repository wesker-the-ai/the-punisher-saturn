"""Build and (optionally) run the graphics decoder timing test
(saturn/gfx_time_main.c). The image contains sample graphics: private.

  python tools/build_gfx_time.py --toolchain <gnu-sh> --samples DIR --out DIR --date YYYYMMDD
      [--core CORE.dll --system BIOS_DIR]
DIR for --samples holds sample-raw.bin, sample-z2k.pgfz, sample-z4k.pgfz, sample-lz4k.pgfx.
"""
import argparse,ctypes as C,json,os,shutil,struct,subprocess
from pathlib import Path
from make_preview_iso import make_iso
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser()
p.add_argument('--toolchain',required=True,type=Path);p.add_argument('--samples',required=True,type=Path)
p.add_argument('--out',required=True,type=Path);p.add_argument('--date',required=True)
p.add_argument('--core',type=Path);p.add_argument('--system',type=Path)
a=p.parse_args();toolchain=a.toolchain.resolve();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True);samples=a.samples.resolve()
lib=toolchain/'sh-elf/lib';env=dict(os.environ,PATH=str(toolchain/'bin')+os.pathsep+os.environ['PATH']);cc=toolchain/'bin/sh-elf-gcc.exe'
def run(args):subprocess.run(list(map(str,args)),cwd=out,env=env,check=True)
names=dict(raw='sample-raw.bin',z2k='sample-z2k.pgfz',z4k='sample-z4k.pgfz',lz4k='sample-lz4k.pgfx')
(out/'samples.S').write_text('.section .rodata\n'+''.join(f'.align 2\n.global _sample_{k}\n_sample_{k}:\n.incbin "{(samples/v).as_posix()}"\n' for k,v in names.items()))
flags=['-m2','-mb','-O2','-std=gnu99','-ffreestanding','-fno-builtin','-I',root/'saturn','-I',toolchain/'sh-elf/include/yaul']
objects=[]
for source in [root/'saturn/gfx_time_main.c',root/'saturn/punisher_inflate.c',root/'saturn/punisher_gfx_pack.c',out/'samples.S']:
    obj=out/(source.stem+'.o');objects.append(obj);run([cc,*flags,'-c',source,'-o',obj])
run([cc,'-m2','-mb','-nostdlib','-static','-T',lib/'ldscripts/yaul.x','-L',lib,lib/'crt0.o',lib/'init.o',*objects,'-Wl,--defsym=___master_stack=0x060ff000','-Wl,--defsym=___slave_stack=0x06001e00','-lyaul','-lgcc','-o','time.elf'])
run([toolchain/'bin/sh-elf-objcopy.exe','-O','binary','time.elf','A.BIN'])
nm=subprocess.run([str(toolchain/'sh-elf/bin/nm.exe'),'-n',str(out/'time.elf')],env=env,capture_output=True,text=True,check=True).stdout
sy={x.split()[2]:int(x.split()[0],16) for x in nm.splitlines() if len(x.split())==3}
ipdir=toolchain/'share/yaul/ip';ip=(ipdir/'ip.sx').read_text()
values={'VERSION':'V0.067','RELEASE_DATE':a.date,'AREAS':'JTUBKAEL'.ljust(10),'PERIPHERALS':'J'.ljust(16),'TITLE':'PUNISHER GRAPHICS DECODER TIMING'.ljust(112),'MASTER_STACK_ADDR':'0x060ff000','SLAVE_STACK_ADDR':'0x06001e00','1ST_READ_ADDR':'0x06004000','1ST_READ_SIZE':'0'}
for key,val in values.items():ip=ip.replace('$'+key,val)
(out/'ip.S').write_text(ip);run([cc,'-m2','-mb','-c','ip.S','-Wa,-I'+str(ipdir),'-o','ip.o']);run([cc,'-m2','-mb','-nostdlib','-T',lib/'ldscripts/ip.x','ip.o','-o','IP.BIN'])
cd=out/'cd';cd.mkdir(exist_ok=True);shutil.copyfile(out/'A.BIN',cd/'A.BIN')
for file in ['ABS.TXT','BIB.TXT','CPY.TXT']:(cd/file).write_text('Private timing test.\n')
make_iso(cd,out/'IP.BIN',out/'gfx-time.iso');(out/'gfx-time.cue').write_text('FILE "gfx-time.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n')
print('built',out/'gfx-time.cue')
if not a.core:raise SystemExit
# ---- run in the emulator (observation only) ----
class Variable(C.Structure):_fields_=[('key',C.c_char_p),('value',C.c_char_p)]
class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t);POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
buffers={};options={}
def string_ptr(data,key,value):
    if key not in buffers:buffers[key]=C.create_string_buffer(str(value).encode())
    C.cast(data,C.POINTER(C.c_void_p))[0]=C.cast(buffers[key],C.c_void_p)
def environment(cmd,data):
    if cmd in [9,30,31]:string_ptr(data,str(cmd),a.system.resolve() if cmd==9 else out);return True
    if cmd==10:return C.cast(data,C.POINTER(C.c_int))[0] in [0,1,2]
    if cmd==16:
        table=C.cast(data,C.POINTER(Variable));i=0
        while table[i].key:
            key=table[i].key.decode();values=table[i].value.decode().split(';',1)[1].strip().split('|');value=values[0]
            if 'region' in key:value=next((v for v in values if 'North America' in v or v=='USA'),value)
            options[key]=C.create_string_buffer(value.encode());i+=1
        return True
    if cmd==15:
        v=C.cast(data,C.POINTER(Variable))[0];key=v.key.decode()
        if key not in options:return False
        v.value=C.cast(options[key],C.c_char_p);return True
    if cmd in [2,3,17,49]:C.cast(data,C.POINTER(C.c_bool))[0]=(cmd==3);return True
    if cmd in [39,52]:C.cast(data,C.POINTER(C.c_uint))[0]=0;return True
    return cmd in [6,8,11,18,32,35,42,51]
callbacks=[ENV(environment),VIDEO(lambda data,w,h,pitch:None),AUDIO(lambda l,r:None),BATCH(lambda data,n:n),POLL(lambda:None),INPUT(lambda port,device,index,ident:0)]
core=C.CDLL(str(a.core.resolve()))
for name,cb in zip(['environment','video_refresh','audio_sample','audio_sample_batch','input_poll','input_state'],callbacks):
    f=getattr(core,'retro_set_'+name);f.argtypes=[type(cb)];f(cb)
core.retro_load_game.argtypes=[C.POINTER(Game)];core.retro_load_game.restype=C.c_bool
core.retro_get_memory_data.argtypes=[C.c_uint];core.retro_get_memory_data.restype=C.c_void_p
core.retro_init();game=Game(str(out/'gfx-time.cue').encode(),None,0,None)
if not core.retro_load_game(C.byref(game)):raise RuntimeError('Core rejected image')
def native(address,bytes_):
    base=core.retro_get_memory_data(2);raw=C.string_at(base+address-0x06000000+0x100000,bytes_);r=bytearray(bytes_);r[0::2]=raw[1::2];r[1::2]=raw[0::2];return bytes(r)
d=(0,)*16
for frame in range(20000):
    core.retro_run()
    if frame%20==0:
        d=struct.unpack('>16I',native(sy['_gfx_time_diag'],64))
        if d[0]==0x47543637 and d[1]>=2:break
core.retro_unload_game();core.retro_deinit()
result=dict(state={1:'running',2:'done',3:'failed'}.get(d[1],d[1]),failure=d[2],scope='Saturn libretro core; observation only. Emulator evidence, not console; the core does not model memory access times exactly.')
for slot,name in enumerate(['deflate 2 KiB','deflate 4 KiB','simple LZ 4 KiB']):
    blocks,blanks,size=d[3+slot*3:6+slot*3]
    if blocks:result[name]=dict(blocks=blocks,vertical_blanks=blanks,ms_per_block=round(blanks*1000/59.94/blocks,2),ms_per_128_byte_tile=round(blanks*1000/59.94/blocks/(size/128),3))
(out/'result.json').write_text(json.dumps(result,indent=1));print(json.dumps(result,indent=1))
