"""Run the boot test with picture (tools/build_boot.py --video ... --define
PUNISHER_SNAP=N) in a Saturn libretro core and compare what the emulator
shows with the PC arcade reference of the same interrupt
(punisher_host --free N --picture-graphics GFX --picture-dir DIR
--picture-snap N, built with NOPOISON; itself identical to MAME on the
recorded runs, avance 70).

The program holds the picture of every Nth interrupt still and announces it
in boot_diag[12..13]; the next emulator frame is captured. Pictures are
compared in 15-bit colour, reference cropped to columns 16..367. The
per-interrupt memory hashes are compared with the PC free run as well.
Nothing is written to the emulated machine. Emulator evidence, not console.

  python tools/run_video_emulator.py --core CORE.dll --system BIOS_DIR --cue X.cue
      --symbols build/symbols.json --reference free-hashes.txt --pictures DIR --out OUT [--irqs 6812]
"""
import argparse,ctypes as C,json,struct,time
from pathlib import Path
from PIL import Image,ImageChops
p=argparse.ArgumentParser()
for n in ['core','system','cue','symbols','reference','pictures','out']:p.add_argument('--'+n,required=True,type=Path)
p.add_argument('--irqs',type=int,default=6812,help='Interrupts to run')
p.add_argument('--hashes',type=int,default=8192,help='HASHES of the build: the hashes it keeps')
p.add_argument('--frames',type=int,default=200000,help='Emulator frame limit')
p.add_argument('--keep',type=int,default=12,help='Save one capture in this many as PNG (all the different ones are saved)')
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True);sy=json.loads(a.symbols.read_text())
reference={}
for line in a.reference.read_text().split('\n'):
    if line.strip():k,h=line.split();reference[int(k)]=int(h,16)
class Variable(C.Structure):_fields_=[('key',C.c_char_p),('value',C.c_char_p)]
class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t);POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
buffers={};options={};pixel_format=0;wanted=None;grabbed=None
def string_ptr(data,key,value):
    if key not in buffers:buffers[key]=C.create_string_buffer(str(value).encode())
    C.cast(data,C.POINTER(C.c_void_p))[0]=C.cast(buffers[key],C.c_void_p)
def environment(cmd,data):
    global pixel_format
    if cmd in [9,30,31]:string_ptr(data,str(cmd),a.system.resolve() if cmd==9 else a.out.resolve());return True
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
    global grabbed
    if wanted is None or grabbed is not None or not data or data==C.c_void_p(-1).value:return
    raw=C.string_at(data,pitch*h)
    if pixel_format==1:grabbed=Image.frombytes('RGB',(w,h),raw,'raw','BGRX',pitch,1)
    else:grabbed=Image.frombytes('RGB',(w,h),raw,'raw','BGR;16' if pixel_format==2 else 'BGR;15',pitch,1)
callbacks=[ENV(environment),VIDEO(video),AUDIO(lambda l,r:None),BATCH(lambda data,n:n),POLL(lambda:None),INPUT(lambda port,device,index,ident:0)]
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
def diag():return struct.unpack('>20I',native(sy['_boot_diag'],80))
def coarse(image):return image.point(lambda v:v&0xf8)
def different(one,two):
    r,g,b=ImageChops.difference(one,two).split()
    return 352*224-ImageChops.lighter(ImageChops.lighter(r,g),b).histogram()[0]
def arcade(irq):
    f=a.pictures/f'irq-{irq:05d}.rgb'
    return coarse(Image.frombytes('RGB',(384,224),f.read_bytes()).crop((16,0,368,224))) if f.exists() else None
started=time.time();d=(0,)*20;frame=0;first_running=None;held=0;origin=None;rows=[];geometry=None
for frame in range(a.frames):
    core.retro_run()
    if grabbed is not None:
        irq,rc=wanted;wanted=None;image=grabbed;grabbed=None;geometry=image.size;want=arcade(irq)
        row=dict(irq=irq,plan_error=rc,emulator_frame=frame)
        if want is None:row['reference']='missing'
        elif rc:row['reference']='plan refused the picture'
        else:
            if origin is None:
                # Where the 352x224 picture sits in the core's output: best match of this capture.
                best=None
                for dy in range(0,image.height-224+1):
                    for dx in range(0,image.width-352+1):
                        n=different(coarse(image.crop((dx,dy,dx+352,dy+224))),want)
                        if best is None or n<best[0]:best=(n,dx,dy)
                    if best and best[0]==0:break
                if best and best[0]==0:origin=best[1:]
                row['origin_search_best']=best
            if origin is not None or True:
                dx,dy=origin if origin is not None else row['origin_search_best'][1:]
                got=coarse(image.crop((dx,dy,dx+352,dy+224)));n=different(got,want);row['different_pixels']=n
                if n or len(rows)%a.keep==0:
                    image.save(a.out/f'saturn-{irq:05d}.png')
                    if n:want.save(a.out/f'arcade-{irq:05d}.png')
        rows.append(row)
    d=diag()
    if d[0]!=0x50423635:continue
    if d[1]==2 and first_running is None:first_running=frame
    if d[13]!=held:held=d[13];wanted=(d[12],struct.unpack('>i',struct.pack('>I',d[15]))[0] if d[14] else 0)
    if d[1]==3 or (d[2]>=a.irqs and wanted is None):break
d=diag();count=min(d[2],a.irqs,a.hashes)
hashes=struct.unpack(f'>{count}I',native(sy['_boot_hash'],4*count)) if count and '_boot_hash' in sy else ()
mismatch=next((k for k,h in enumerate(hashes) if reference.get(k)!=h),None)
stop=None
if d[1]==3:
    text=native(d[3]&~1,64) if 0x06000000<=d[3]<0x06100000 else b''
    stop=dict(text=text.split(b'\0')[0].decode('ascii','replace'),value=f'{d[4]:x}')
core.retro_unload_game();core.retro_deinit()
compared=[r for r in rows if 'different_pixels' in r]
result=dict(state={1:'loading',2:'running',3:'stopped'}.get(d[1],d[1]),interrupts=d[2],hashes_compared=count,first_hash_mismatch=mismatch,stop=stop,
    pictures_held=len(rows),pictures_compared=len(compared),pictures_different=sum(1 for r in compared if r['different_pixels']),
    pixels_compared=len(compared)*352*224,pixels_different=sum(r['different_pixels'] for r in compared),
    pictures_refused_by_plan=d[14],graphics_blocks_decoded=d[16],core_output=geometry,picture_origin=origin,pixel_format=pixel_format,
    load_stage=f'{d[5]:x}',least_free_task_stack=d[6],unknown_board_reads=d[8],unknown_board_writes=d[9],
    emulator_frames=frame+1,first_running_frame=first_running,host_seconds=round(time.time()-started,1),rows=rows,
    scope='Saturn libretro core, CD boot, 4 MiB cartridge; observation only. Emulator evidence, not console.')
(a.out/'result.json').write_text(json.dumps(result,indent=1))
print(json.dumps({k:v for k,v in result.items() if k!='rows'},indent=1))
print('not compared or different:',[r for r in rows if r.get('different_pixels',1)][:40])
