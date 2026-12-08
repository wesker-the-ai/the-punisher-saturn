"""Run seeded runtime in an actual Saturn core, recording stable target RAM.
Only the presentation hold counter is adjusted for observation; no game
RAM, logical CPU, reference frame or graphics state is injected.
"""
import argparse,ctypes as C,json,struct
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser()
for n in ['core','system','cue','symbols','out']:p.add_argument('--'+n,required=True,type=Path)
p.add_argument('--frames',type=int,default=4800);p.add_argument('--hold',type=int,default=4)
p.add_argument('--stable',type=int,default=2)
p.add_argument('--smoke',action='store_true',help='Check repeated progress at native pacing; does not require every tick capture.')
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=False);sy=json.loads(a.symbols.read_text())
class Variable(C.Structure):_fields_=[('key',C.c_char_p),('value',C.c_char_p)]
class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t);POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
buffers={};options={};pixel_format=0;pending=None;current=0;captures=[]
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
  print('Options',{k:v.value.decode() for k,v in options.items()},flush=True);return True
 if cmd==15:
  v=C.cast(data,C.POINTER(Variable))[0];key=v.key.decode()
  if key not in options:return False
  v.value=C.cast(options[key],C.c_char_p);return True
 if cmd in [2,3,17,49]:C.cast(data,C.POINTER(C.c_bool))[0]=(cmd==3);return True
 if cmd in [39,52]:C.cast(data,C.POINTER(C.c_uint))[0]=0;return True
 return cmd in [6,8,11,18,32,35,42,51]
def video(data,w,h,pitch):
 global pending
 if not data or data==C.c_void_p(-1).value or pending is None:return
 raw=C.string_at(data,pitch*h);tick=pending;pending=None
 if pixel_format==1:im=Image.frombytes('RGB',(w,h),raw,'raw','BGRX',pitch,1)
 else:
  rgb=bytearray(w*h*3)
  for y in range(h):
   for x in range(w):
    n=struct.unpack_from('<H',raw,y*pitch+x*2)[0];r=((n>>(11 if pixel_format==2 else 10))&31)*255//31;g=((n>>5)&(63 if pixel_format==2 else 31))*255//(63 if pixel_format==2 else 31);b=(n&31)*255//31;rgb[(y*w+x)*3:(y*w+x)*3+3]=bytes([r,g,b])
  im=Image.frombytes('RGB',(w,h),bytes(rgb))
 im.save(a.out/f'tick-{tick:02d}.png');captures.append(dict(tick=tick,width=w,height=h,emulator_frame=current))
callbacks=[ENV(environment),VIDEO(video),AUDIO(lambda l,r:None),BATCH(lambda data,n:n),POLL(lambda:None),INPUT(lambda p,d,i,k:0)]
core=C.CDLL(str(a.core.resolve()))
for name,cb in zip(['environment','video_refresh','audio_sample','audio_sample_batch','input_poll','input_state'],callbacks):
 f=getattr(core,'retro_set_'+name);f.argtypes=[type(cb)];f(cb)
core.retro_load_game.argtypes=[C.POINTER(Game)];core.retro_load_game.restype=C.c_bool
core.retro_get_memory_data.argtypes=[C.c_uint];core.retro_get_memory_data.restype=C.c_void_p
core.retro_get_memory_size.argtypes=[C.c_uint];core.retro_get_memory_size.restype=C.c_size_t
core.retro_init();path=str(a.cue.resolve()).encode();game=Game(path,None,0,None)
if not core.retro_load_game(C.byref(game)):raise RuntimeError('Core rejected image')
core.retro_set_controller_port_device(0,1)
def offset(address):return address-0x06000000+0x100000 if address>=0x06000000 else address-0x00200000
def native(address,bytes_):
 base=core.retro_get_memory_data(2);at=offset(address);size=core.retro_get_memory_size(2)
 assert 0<=at and at+bytes_<=size
 raw=C.string_at(base+at,bytes_);result=bytearray(bytes_);result[0::2]=raw[1::2];result[1::2]=raw[0::2];return bytes(result)
def put32(address,value):
 data=struct.pack('>I',value);data=data[1::-1]+data[3:1:-1];C.memmove(core.retro_get_memory_data(2)+offset(address),data,4)
records=[];seen=set();last=0;stable=0;hold_set=False;failure=None
presentation_times=[];observed_submission=0;stage_frames={}
for current in range(a.frames):
 core.retro_run();diag=struct.unpack('>5I',native(sy['_preview_diagnostics'],20))
 if diag[0]!=0x50523339:continue
 details=struct.unpack('>20I',native(sy['_game_diagnostics'],80))
 # Wait until C startup has cleared BSS; writing a zero-initialized variable
 # earlier can be undone by crt0 while the CD binary is still starting.
 if not hold_set and details[8]==0x5c:put32(sy['_game_hold_frames'],a.hold);hold_set=True
 if details[5]==1:
  phase=str(details[11]);stage_frames[phase]=stage_frames.get(phase,0)+1
 if diag[4]!=observed_submission:
  presentation_times.append(dict(frame=current,submission=diag[4],tick=diag[2],loop=details[5]))
  observed_submission=diag[4]
 if diag[3]:failure=dict(emulator_frame=current,diagnostics=diag,game=details);print('TARGET ERROR',failure,flush=True);break
 if current%300==0:print('Progress',current,diag,details[:12],flush=True)
 if diag[1]==1 and diag[4]:
  stable=stable+1 if diag[4]==last else 1;last=diag[4]
  if stable==a.stable and details[5]==1 and diag[2] not in seen:
   tick=diag[2];seen.add(tick);folder=a.out/f'{tick:04d}';folder.mkdir()
   for name,address,size in [('ram',details[17],65536),('video',details[16],196608),('cpu',details[15],84),('regs',details[12],128),('palette',details[13],6144),('objects',details[14],2048)]:
    (folder/(name+'.bin')).write_bytes(native(address,size))
   records.append(dict(tick=tick,emulator_frame=current,submitted=diag[4],game=list(details[:12])));pending=tick
   print('Recorded native tick',tick,'x',details[4],flush=True)
 if len(seen)==32 and last>=64 and pending is None:break
 if a.smoke and diag[4]>=64 and pending is None:break
core.retro_unload_game();core.retro_deinit()
result=dict(passed=failure is None and (len(seen)==32 or a.smoke) and diag[4]>=64,emulator_frames=current+1,recorded_ticks=len(seen),submissions=diag[4],records=records,captures=captures,failure=failure,hold_frames=a.hold,smoke_only=a.smoke,final_game=list(details),options={k:v.value.decode() for k,v in options.items()},scope='Actual Saturn core executes CD boot and compiled native game/runtime/renderers with 4 MiB cartridge. Bounded automatic 32-step seed loop. Only presentation hold is changed for observation; no game-state injection. Smoke mode checks repeated progress only; complete state/pixel validation needs all 32 captures. Physical console and full level not tested.')
result.update(presentation_times=presentation_times,first_loop_stage_frames=stage_frames)
(a.out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps({k:result[k] for k in ['passed','emulator_frames','recorded_ticks','submissions','failure']}),flush=True)
if not result['passed']:raise SystemExit(1)
