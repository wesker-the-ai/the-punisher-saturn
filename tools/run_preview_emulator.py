"""Headless libretro Saturn run, using an existing user BIOS. No GUI or audio output."""
import argparse,ctypes as C,json,os,struct
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('--core',required=True,type=Path);p.add_argument('--system',required=True,type=Path);p.add_argument('--cue',required=True,type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--frames',type=int,default=1800);p.add_argument('--diagnostics',type=lambda x:int(x,0));p.add_argument('--live',action='store_true');p.add_argument('--scenes',action='store_true');p.add_argument('--symbols',type=Path);a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
class Variable(C.Structure):_fields_=[('key',C.c_char_p),('value',C.c_char_p)]
class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t);POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
buffers={};options={};pixel_format=0;current=0;captures=[];diagnostics=[];observed=set();errors=[];last_submitted=0
checkpoints=(180,360,600,900,1200,1500,1700)
scene_shot=None;scene_pending=None;scene_captured=set()
def string_ptr(data,key,value):
 if key not in buffers:buffers[key]=C.create_string_buffer(str(value).encode())
 C.cast(data,C.POINTER(C.c_void_p))[0]=C.cast(buffers[key],C.c_void_p)
def environment(cmd,data):
 global pixel_format
 if cmd in (9,31,30):string_ptr(data,str(cmd),a.system if cmd==9 else a.out);return True
 if cmd==10:pixel_format=C.cast(data,C.POINTER(C.c_int))[0];return pixel_format in (0,1,2)
 if cmd==16:
  table=C.cast(data,C.POINTER(Variable));i=0
  while table[i].key:
   key=table[i].key.decode();desc=table[i].value.decode();values=desc.split(';',1)[1].strip().split('|');value=values[0]
   if 'region' in key:
    value=next((v for v in values if 'North America' in v or v=='USA'),value)
   options[key]=C.create_string_buffer(value.encode());i+=1
  print('Core options:',{k:v.value.decode() for k,v in options.items()},flush=True);return True
 if cmd==15:
  v=C.cast(data,C.POINTER(Variable))[0];key=v.key.decode()
  if key not in options:return False
  v.value=C.cast(options[key],C.c_char_p);return True
 if cmd in (2,3,17,49):C.cast(data,C.POINTER(C.c_bool))[0]=(cmd==3);return True
 if cmd in (39,52):C.cast(data,C.POINTER(C.c_uint))[0]=0;return True
 return cmd in (6,8,11,18,32,35,42,51)
def video(data,w,h,pitch):
 global scene_shot
 if not data or data==C.c_void_p(-1).value or (current not in checkpoints and scene_shot is None):return
 raw=C.string_at(data,pitch*h);rgb=bytearray(w*h*3)
 for y in range(h):
  for x in range(w):
   if pixel_format==1:
    b,g,r,_=raw[y*pitch+x*4:y*pitch+x*4+4]
   else:
    n=struct.unpack_from('<H',raw,y*pitch+x*2)[0]
    r=((n>>(11 if pixel_format==2 else 10))&31)*255//31;g=((n>>5)&(63 if pixel_format==2 else 31))*255//(63 if pixel_format==2 else 31);b=(n&31)*255//31
   at=(y*w+x)*3;rgb[at:at+3]=bytes((r,g,b))
 im=Image.frombytes('RGB',(w,h),bytes(rgb));name=f'scene-{scene_shot}.png' if scene_shot is not None else f'frame-{current:04}.png';scene_shot=None;im.save(a.out/name)
 captures.append({'frame':current,'width':w,'height':h,'file':name,'nonblack_pixels':sum(1 for i in range(0,len(rgb),3) if any(rgb[i:i+3]))})
callbacks=[ENV(environment),VIDEO(video),AUDIO(lambda l,r:None),BATCH(lambda data,n:n),POLL(lambda:None),INPUT(lambda p,d,i,k:0)]
core=C.CDLL(str(a.core.resolve()))
for name,cb in zip(['environment','video_refresh','audio_sample','audio_sample_batch','input_poll','input_state'],callbacks):
 f=getattr(core,'retro_set_'+name);f.argtypes=[type(cb)];f(cb)
core.retro_load_game.argtypes=[C.POINTER(Game)];core.retro_load_game.restype=C.c_bool
core.retro_get_memory_data.argtypes=[C.c_uint];core.retro_get_memory_data.restype=C.c_void_p
core.retro_get_memory_size.argtypes=[C.c_uint];core.retro_get_memory_size.restype=C.c_size_t
core.retro_init();path=str(a.cue.resolve()).encode();game=Game(path,None,0,None)
if not core.retro_load_game(C.byref(game)):raise RuntimeError('Core rejected image; inspect log/BIOS settings')
core.retro_set_controller_port_device(0,1)
for current in range(a.frames):
 core.retro_run()
 if a.diagnostics:
  size=core.retro_get_memory_size(2);address=core.retro_get_memory_data(2);at=a.diagnostics-0x06000000+0x100000
  if address and at+20<=size:
   raw=C.string_at(address+at,20);raw=b''.join(raw[i:i+2][::-1] for i in range(0,20,2))
   magic,stage,index,error,submitted=struct.unpack('>5I',raw)
   if magic==0x50523339 and stage>=1:
    if error:errors.append({'emulator_frame':current,'error':error,'submitted':submitted})
    if submitted and stage==1:
     observed.add(index)
     if index!=(submitted-1)%(5 if a.scenes else 420) or submitted<last_submitted or submitted-last_submitted>1:errors.append({'emulator_frame':current,'index':index,'error':error,'submitted':submitted,'previous':last_submitted})
     last_submitted=submitted
     if a.scenes and index not in scene_captured:
      if scene_pending is None or scene_pending[0]!=index:scene_pending=(index,current+5)
      elif current>=scene_pending[1]:scene_shot=index;scene_captured.add(index);scene_pending=None
 if current in checkpoints:
  size=core.retro_get_memory_size(2);address=core.retro_get_memory_data(2)
  ram=C.string_at(address,size) if address and size else b''
  found=[]
  for marker in (b'PR39',b'RP93',b'93RP'):
   start=ram.find(marker)
   if start>=0:found.append({'offset':hex(start),'raw':ram[start:start+20].hex()})
  diagnostics.append({'frame':current,'ram_bytes':size,'markers':found});print('Progress',current,diagnostics[-1],flush=True)
runtime={}
if a.live and a.symbols:
 sy=json.loads(a.symbols.read_text());base=core.retro_get_memory_data(2)
 for name in ['live_cycles','live_graphics','live_waits','live_fault']:
  addr=sy['_'+name];offset=addr-0x06000000+0x100000 if addr>=0x06000000 else addr-0x00200000
  raw=C.string_at(base+offset,4);runtime[name]=struct.unpack('>I',raw[0:2][::-1]+raw[2:4][::-1])[0]
core.retro_unload_game();core.retro_deinit()
result={'scope':'Headless Saturn core with real libyaul, CPU resource writes and command transfers; no physical console test. Precomputed game outputs, not live game logic.',
 'frames':a.frames,'captures':captures,'diagnostics':diagnostics,'source_frames_seen':len(observed),'submissions':last_submitted,'errors':errors,
 'passed':bool(a.diagnostics and len(observed)==420 and last_submitted>=840 and not errors)}
if a.live:
 result['scope']='Live translated A4E4 in Saturn with real libyaul from one controlled entry seed; 420 frame hashes checked on target. Other tasks, full IRQ, backgrounds and live player controls incomplete. No physical console test of this build.'
 result['runtime']=runtime;result['passed']=bool(result['passed'] and runtime.get('live_cycles',0)>=2 and runtime.get('live_fault',1)==0)
if a.scenes:
 result['scope']='Five frozen first-level scene fixtures; real CD loading and VDP1/VDP2 composition in a Saturn core. No gameplay or physical-console test.'
 result['passed']=bool(len(observed)==5 and last_submitted>=10 and len(scene_captured)==5 and not errors)
(a.out/'result.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2),flush=True)
if a.diagnostics and not result['passed']:raise SystemExit(1)
