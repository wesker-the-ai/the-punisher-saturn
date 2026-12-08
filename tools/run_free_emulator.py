"""Drive a PUNISHER_FREE_RUN image in a Saturn libretro core with pad input only.

No game RAM, CPU or video state is written: the only stimulus is the
emulated control pad, scheduled by the game's own step counter. The run
records per-step player X, the latched CPS input word, the task mask and
any fault report, plus stills.

Script file: JSON list of [first_step, last_step, "buttons"], buttons being
space-separated names from: left right up down a b c x y z l r start.
"""
import argparse,ctypes as C,json,struct
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser()
for n in ['core','system','cue','symbols','out']:p.add_argument('--'+n,required=True,type=Path)
p.add_argument('--script',type=Path,help='Pad schedule (JSON); default: no input')
p.add_argument('--steps',type=int,default=600,help='Stop after this many game steps')
p.add_argument('--frames',type=int,default=12000,help='Emulator frame limit')
p.add_argument('--still-every',type=int,default=0,help='Save a still every N steps')
p.add_argument('--restart-after-halt',type=int,default=0,help='After a halt, press Start and require this many new steps')
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=False);sy=json.loads(a.symbols.read_text())
schedule=json.loads(a.script.read_text()) if a.script else []
# RetroPad ids as Beetle Saturn maps them to the Saturn pad.
IDS=dict(a=0,c=1,start=3,up=4,down=5,left=6,right=7,b=8,y=9,x=10,l=12,r=13,z=11)  # a, b checked against the latched CPS word; c, x, y, z, l, r unchecked
class Variable(C.Structure):_fields_=[('key',C.c_char_p),('value',C.c_char_p)]
class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t);POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
buffers={};options={};pixel_format=0;last_frame=None;held=set()
def string_ptr(data,key,value):
    if key not in buffers:buffers[key]=C.create_string_buffer(str(value).encode())
    C.cast(data,C.POINTER(C.c_void_p))[0]=C.cast(buffers[key],C.c_void_p)
def environment(cmd,data):
    global pixel_format
    if cmd in [9,30,31]:string_ptr(data,str(cmd),a.system if cmd==9 else a.out);return True
    if cmd==10:pixel_format=C.cast(data,C.POINTER(C.c_int))[0];return pixel_format in [0,1,2]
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
def video(data,w,h,pitch):
    global last_frame
    if data and data!=C.c_void_p(-1).value:last_frame=(C.string_at(data,pitch*h),w,h,pitch)
def still(name):
    if last_frame is None:return
    raw,w,h,pitch=last_frame
    if pixel_format==1:im=Image.frombytes('RGB',(w,h),raw,'raw','BGRX',pitch,1)
    else:im=Image.frombytes('RGB',(w,h),raw,'raw','BGR;16' if pixel_format==2 else 'BGR;15',pitch,1)
    im.save(a.out/name)
def input_state(port,device,index,ident):
    return int(port==0 and ident in held)
callbacks=[ENV(environment),VIDEO(video),AUDIO(lambda l,r:None),BATCH(lambda data,n:n),POLL(lambda:None),INPUT(input_state)]
core=C.CDLL(str(a.core.resolve()))
for name,cb in zip(['environment','video_refresh','audio_sample','audio_sample_batch','input_poll','input_state'],callbacks):
    f=getattr(core,'retro_set_'+name);f.argtypes=[type(cb)];f(cb)
core.retro_load_game.argtypes=[C.POINTER(Game)];core.retro_load_game.restype=C.c_bool
core.retro_get_memory_data.argtypes=[C.c_uint];core.retro_get_memory_data.restype=C.c_void_p
core.retro_get_memory_size.argtypes=[C.c_uint];core.retro_get_memory_size.restype=C.c_size_t
core.retro_init();path=str(a.cue.resolve()).encode();game=Game(path,None,0,None)
if not core.retro_load_game(C.byref(game)):raise RuntimeError('Core rejected image')
core.retro_set_controller_port_device(0,1)
def native(address,bytes_):
    base=core.retro_get_memory_data(2);at=address-0x06000000+0x100000 if address>=0x06000000 else address-0x00200000
    raw=C.string_at(base+at,bytes_);result=bytearray(bytes_);result[0::2]=raw[1::2];result[1::2]=raw[0::2];return bytes(result)
def buttons_for(step):
    names=set()
    for first,last,text in schedule:
        if first<=step<=last:names.update(text.split())
    return names
log=[];halts=[];seen=-1;started=False;step=0;restart=None;frame=0;state=0
for frame in range(a.frames):
    core.retro_run();diag=struct.unpack('>5I',native(sy['_preview_diagnostics'],20))
    if diag[0]!=0x50523339:continue
    free=struct.unpack('>6I',native(sy['_game_free_diagnostics'],24));details=struct.unpack('>20I',native(sy['_game_diagnostics'],80))
    state=diag[1];step=free[2]
    if state==3:halts.append(dict(frame=frame,fatal=True,error=diag[3],game=list(details)));still('fatal.png');break
    if state==4:
        if restart is None:
            # Let the report reach the screen before the still.
            if not halts or halts[-1].get('loop')!=details[5]:
                halts.append(dict(frame=frame,loop=details[5],step=step,error=free[4],fault=details[0],dispatch=details[1],pc=details[2],players=free[0]));wait=30
            wait-=1
            if wait==0:
                still(f'halt-{len(halts):02d}.png')
                if not a.restart_after_halt:break
                restart=dict(loop=details[5],hold=10)
        elif restart['hold']>0:held={IDS['start']};restart['hold']-=1
        else:held=set()
        continue
    if restart and details[5]>restart['loop'] and step>=a.restart_after_halt:
        still('restart.png');halts[-1]['restarted_steps']=step;break
    if restart:held=set();
    else:held={IDS[n] for n in buttons_for(step)}
    if diag[4]!=seen:
        seen=diag[4];started=True
        log.append(dict(step=step,frame=frame,x=details[4],players=free[0],system=free[1],mask=free[3]))
        if step==1:still('first.png')
        if a.still_every and step%a.still_every==0:still(f'step-{step:05d}.png')
        if not restart and step>=a.steps:still('last.png');break
core.retro_unload_game();core.retro_deinit()
result=dict(steps=step,emulator_frames=frame+1,started=started,halts=halts,final_state=state,schedule=schedule,log=log,
    scope='Saturn libretro core, CD boot, 4 MiB cartridge. Emulated pad input only; no memory, CPU or video writes. Emulator evidence, not console.')
(a.out/'result.json').write_text(json.dumps(result,indent=1))
print(json.dumps(dict(steps=step,emulator_frames=frame+1,halts=halts,final_state=state,first=log[:1],last=log[-1:])))
