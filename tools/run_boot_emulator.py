"""Run the logic-only boot test (tools/build_boot.py) in a Saturn libretro core
and compare its per-interrupt memory hashes with the PC free run
(punisher_host --free N --hash-out FILE, built with NOPOISON).

Nothing is written to the emulated machine: the run is only observed.
Emulator evidence, not console.

  python tools/run_boot_emulator.py --core CORE.dll --system BIOS_DIR --cue X.cue
      --symbols build/symbols.json --reference free-hashes.txt --out OUT [--irqs 3000]
"""
import argparse,ctypes as C,json,struct,time
from pathlib import Path
p=argparse.ArgumentParser()
for n in ['core','system','cue','symbols','reference','out']:p.add_argument('--'+n,required=True,type=Path)
p.add_argument('--irqs',type=int,default=3000,help='Interrupts to compare')
p.add_argument('--frames',type=int,default=60000,help='Emulator frame limit')
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True);sy=json.loads(a.symbols.read_text())
reference={}
for line in a.reference.read_text().split('\n'):
    if line.strip():k,h=line.split();reference[int(k)]=int(h,16)
class Variable(C.Structure):_fields_=[('key',C.c_char_p),('value',C.c_char_p)]
class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t);POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
buffers={};options={}
def string_ptr(data,key,value):
    if key not in buffers:buffers[key]=C.create_string_buffer(str(value).encode())
    C.cast(data,C.POINTER(C.c_void_p))[0]=C.cast(buffers[key],C.c_void_p)
def environment(cmd,data):
    if cmd in [9,30,31]:string_ptr(data,str(cmd),a.system.resolve() if cmd==9 else a.out.resolve());return True
    if cmd==10:return C.cast(data,C.POINTER(C.c_int))[0] in [0,1,2]
    if cmd==16:
        table=C.cast(data,C.POINTER(Variable));i=0
        while table[i].key:
            key=table[i].key.decode();values=table[i].value.decode().split(';',1)[1].strip().split('|');value=values[0]
            if 'region' in key:value=next((v for v in values if 'North America' in v or v=='USA'),value)
            if 'cart' in key:value=next((v for v in values if '4' in v and ('ram' in v.lower() or 'mib' in v.lower())),value)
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
core.retro_init();game=Game(str(a.cue.resolve()).encode(),None,0,None)
if not core.retro_load_game(C.byref(game)):raise RuntimeError('Core rejected image')
core.retro_set_controller_port_device(0,1)
def native(address,bytes_):
    base=core.retro_get_memory_data(2);at=address-0x06000000+0x100000 if address>=0x06000000 else address-0x00200000
    raw=C.string_at(base+at,bytes_);result=bytearray(bytes_);result[0::2]=raw[1::2];result[1::2]=raw[0::2];return bytes(result)
def diag():return struct.unpack('>12I',native(sy['_boot_diag'],48))
started=time.time();d=(0,)*12;frame=0;first_running=None;samples=[]
for frame in range(a.frames):
    core.retro_run()
    if frame%20:continue
    d=diag()
    if d[0]!=0x50423635:continue
    if d[1]==2 and first_running is None:first_running=frame
    if d[1]==2 and (not samples or d[2]-samples[-1][0]>=500):samples.append((d[2],d[11]))
    if d[1]==3 or d[2]>=a.irqs:break
d=diag();count=min(d[2],a.irqs,8192)
hashes=struct.unpack(f'>{count}I',native(sy['_boot_hash'],4*count)) if count else ()
mismatch=next((k for k,h in enumerate(hashes) if reference.get(k)!=h),None)
stop=None
if d[1]==3:
    text=native(d[3]&~1,64) if 0x06000000<=d[3]<0x06100000 else b''
    stop=dict(text=text.split(b'\0')[0].decode('ascii','replace'),value=f'{d[4]:x}')
core.retro_unload_game();core.retro_deinit()
result=dict(state={1:'loading',2:'running',3:'stopped'}.get(d[1],d[1]),interrupts=d[2],compared=count,first_mismatch=mismatch,
    reference_at_mismatch=None if mismatch is None else f'{reference.get(mismatch,0):08x}',saturn_at_mismatch=None if mismatch is None else f'{hashes[mismatch]:08x}',
    stop=stop,load_stage=f'{d[5]:x}',least_free_task_stack=d[6],tasks_created=d[7],unknown_board_reads=d[8],unknown_board_writes=d[9],last_unknown=f'{d[10]:x}',
    saturn_vblanks_while_running=d[11],samples_interrupts_vblanks=samples,emulator_frames=frame+1,first_running_frame=first_running,host_seconds=round(time.time()-started,1),
    scope='Saturn libretro core, CD boot, 4 MiB cartridge; observation only. Emulator evidence, not console.')
(a.out/'result.json').write_text(json.dumps(result,indent=1));print(json.dumps(result,indent=1))
