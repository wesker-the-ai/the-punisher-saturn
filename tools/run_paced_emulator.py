"""Drive the paced build (tools/build_boot.py --video ... --define PUNISHER_PACED)
in a Saturn libretro core with pad input only, and measure its pace: game
interrupts served against Saturn vertical blanks. Saves stills.

Nothing is written to the emulated machine. Emulator evidence, not console;
emulator timing is only a guide to console speed.

Script file: JSON list of [first_frame, last_frame, "buttons"], frames counted
from the moment the game starts running; buttons are space-separated names
from: left right up down a b c start (or idN, a raw RetroPad id).

  python tools/run_paced_emulator.py --core CORE.dll --system BIOS_DIR --cue X.cue
      --symbols build/symbols.json --out OUT [--script pad.json] [--run 6000] [--still-every 300]
"""
import argparse,ctypes as C,json,os,struct,time
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser()
for n in ['core','system','cue','symbols','out']:p.add_argument('--'+n,required=True,type=Path)
p.add_argument('--script',type=Path,help='Pad schedule (JSON); default: no input')
p.add_argument('--run',type=int,default=6000,help='Emulator frames to run once the game is running')
p.add_argument('--still-every',type=int,default=300)
p.add_argument('--audio',type=Path,help='Write the sound of the run (from the first running frame) to this WAV file')
p.add_argument('--backup',type=Path,help='Console backup memory: loaded from this file if it exists, written to it at the end')
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True);sy=json.loads(a.symbols.read_text())
schedule=json.loads(a.script.read_text()) if a.script else []
# RetroPad ids as Beetle Saturn maps them to the Saturn pad.
IDS=dict(a=0,start=3,up=4,down=5,left=6,right=7,b=8,c=11)   # checked against the input words the program latched
class Variable(C.Structure):_fields_=[('key',C.c_char_p),('value',C.c_char_p)]
class Game(C.Structure):_fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VIDEO=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t);POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
buffers={};options={};pixel_format=0;last_frame=None;held=set();sound=bytearray();listening=False
def batch(data,n):
    if listening and a.audio:sound.extend(C.string_at(data,n*4))
    return n
def one(l,r):
    if listening and a.audio:sound.extend(struct.pack('<hh',l,r))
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
            if 'lang' in key and os.environ.get('PUNISHER_CORE_LANG'):value=next((v for v in values if v.lower()==os.environ['PUNISHER_CORE_LANG'].lower()),value);print('core option',key,values,'->',value)   # the console's language (test of LANGUAGE)
            if 'cart' in key:value=next((v for v in values if '4' in v and ('ram' in v.lower() or 'mib' in v.lower())),value)
            if 'cart' in key and os.environ.get('PUNISHER_CORE_CART'):value=next((v for v in values if os.environ['PUNISHER_CORE_CART'].lower() in v.lower()),value);print('core option',key,values,'->',value)   # another cartridge, or none (test of the warning screen)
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
callbacks=[ENV(environment),VIDEO(video),AUDIO(one),BATCH(batch),POLL(lambda:None),INPUT(lambda port,device,index,ident:int(port<2 and ident+100*port in held))]
core=C.CDLL(str(a.core.resolve()))
for name,cb in zip(['environment','video_refresh','audio_sample','audio_sample_batch','input_poll','input_state'],callbacks):
    f=getattr(core,'retro_set_'+name);f.argtypes=[type(cb)];f(cb)
core.retro_load_game.argtypes=[C.POINTER(Game)];core.retro_load_game.restype=C.c_bool
core.retro_get_memory_data.argtypes=[C.c_uint];core.retro_get_memory_data.restype=C.c_void_p
core.retro_init();game=Game(str(a.cue.resolve()).encode(),None,0,None)
if not core.retro_load_game(C.byref(game)):raise RuntimeError('Core rejected image')
core.retro_get_memory_size.argtypes=[C.c_uint];core.retro_get_memory_size.restype=C.c_size_t
if a.backup and a.backup.exists():
    kept=a.backup.read_bytes();C.memmove(core.retro_get_memory_data(0),kept,min(len(kept),core.retro_get_memory_size(0)))
core.retro_set_controller_port_device(0,1);core.retro_set_controller_port_device(1,1)
def native(address,bytes_):
    base=core.retro_get_memory_data(2);at=address-0x06000000+0x100000 if address>=0x06000000 else address-0x00200000
    raw=C.string_at(base+at,bytes_);result=bytearray(bytes_);result[0::2]=raw[1::2];result[1::2]=raw[0::2];return bytes(result)
def diag():return struct.unpack('>52I',native(sy['_boot_diag'],208))
still_range=[int(x) for x in os.environ['PUNISHER_STILL_RANGE'].split(':')] if os.environ.get('PUNISHER_STILL_RANGE') else None   # every frame from one to another, besides --still-every
started=time.time();musics_seen=0;music_frames=[];d=(0,)*52;first=None;samples=[];slot_samples=[];frame=0;inputs_seen={}
for frame in range(200000):
    core.retro_run();d=diag()
    if os.environ.get('PUNISHER_BOOT_FRAMES') and first is None and frame>=int(os.environ['PUNISHER_BOOT_FRAMES']):still('boot.png');break   # a program that never gets to run the game (the warning without the cartridge): its picture after that many frames
    if d[0]!=0x50423635:continue
    if d[1]==2 and first is None:first=frame;listening=True
    if first is None:
        if d[1]==3:break
        continue
    t=frame-first;names=set()
    for lo,hi,text in schedule:
        if lo<=t<=hi:names.update(text.split())
    held={IDS[n] if n in IDS else 100+IDS[n[1:]] if n[0]=='2' else int(n[2:]) for n in names}   # '2right': second pad;inputs_seen.setdefault((d[18],d[19]),t)   # "idN": a raw RetroPad id
    if '_punisher_sound_diag' in sy:
        now=struct.unpack('>8I',native(sy['_punisher_sound_diag'],32))
        if now[6]!=musics_seen:musics_seen=now[6];music_frames.append((t,f'{now[7]:04x}'))
    if t%60==0:
        samples.append((t,d[2],d[11],d[22],d[20],d[36]))
        if '_slot_entries' in sy:slot_samples.append(struct.unpack('>32I',native(sy['_slot_ticks'],64)+native(sy['_slot_entries'],64)))
    if a.still_every and t and t%a.still_every==0:still(f'frame-{t:06d}.png')
    if still_range and still_range[0]<=t<=still_range[1]:still(f'frame-{t:06d}.png')
    if d[1]==3 or t>=a.run:break
for _ in range(4):core.retro_run()   # a stop report needs a few frames to reach the screen
still('last.png')
stop=None
if d[1]==3:
    text=native(d[3]&~1,64) if 0x06000000<=d[3]<0x06100000 else b''
    stop=dict(text=text.split(b'\0')[0].decode('ascii','replace'),value=f'{d[4]:x}')
kernel=None
if d[1]==3:
    # State of the task kernel at the stop, for diagnosis.
    words=lambda name,n:list(struct.unpack(f'>{n}I',native(sy[name],4*n))) if name in sy else None
    cpu=words('_cpu_state',16);(a.out/'stop-ram.bin').write_bytes(native(sy['_RAMB'],65536))
    if '_task_stack' in sy and sy['_task_co']>sy['_task_stack']:(a.out/'stop-stacks.bin').write_bytes(native(sy['_task_stack'],min(sy['_task_co']-sy['_task_stack'],0x40000)))
    kernel=dict(cur_slot=struct.unpack('>i',native(sy['_cur_slot'],4))[0] if '_cur_slot' in sy else None,
        k_start=[f'{x:x}' for x in words('_k_start',16) or []],k_pc=[f'{x:x}' for x in words('_k_pc',16) or []],
        k_usp=[f'{x:x}' for x in words('_k_usp',16) or []],k_live=native(sy['_k_live'],16).hex() if '_k_live' in sy else None,
        cpu=[f'{x:x}' for x in cpu or []],
        # Bytes never written at the low end of each task's native stack (0xa5 fill).
        native_stack_free=[next((i for i,v in enumerate(native(sy['_task_stack']+slot*size,size)) if v!=0xa5),size) for size in [sy['_task_co']-sy['_task_stack']>>4 if sy['_task_co']>sy['_task_stack'] and (sy['_task_co']-sy['_task_stack'])%16==0 and sy['_task_co']-sy['_task_stack']<=0x40000 else 4096] for slot in range(16)],
return_pc=f"{words('_punisher_lift_return_pc',1)[0]:x}")
slots=None;main_pace=None
if slot_samples:
    # The task that takes most time is the game's main loop: one entry per game step.
    main=max(range(16),key=lambda i:slot_samples[-1][i])
    main_pace=[(samples[i][0],slot_samples[i][16+main]-slot_samples[i-1][16+main],round((slot_samples[i][main]-slot_samples[i-1][main])/224/max(1,slot_samples[i][16+main]-slot_samples[i-1][16+main]),2)) for i in range(1,len(slot_samples))]   # frame, entries in that second, ms per entry
if '_slot_ticks' in sy:
    w=lambda name:struct.unpack('>16I',native(sy[name],64))
    ticks,entries,longest,start=w('_slot_ticks'),w('_slot_entries'),w('_slot_longest'),w('_k_start')
    slots=[dict(slot=i,routine_now=f'{start[i]:x}',entries=entries[i],ms_total=round(ticks[i]/224,1),ms_per_entry=round(ticks[i]/224/entries[i],3),ms_longest=round(longest[i]/224,2)) for i in range(16) if entries[i]]
sound_diag=list(struct.unpack('>12I',native(sy['_punisher_sound_diag'],48))) if '_punisher_sound_diag' in sy else None
if a.audio:
    import wave
    class Timing(C.Structure):_fields_=[('fps',C.c_double),('rate',C.c_double)]
    class Info(C.Structure):_fields_=[('geometry',C.c_uint*4),('aspect',C.c_float),('timing',Timing)]
    info=Info();core.retro_get_system_av_info(C.byref(info))
    w=wave.open(str(a.audio),'wb');w.setnchannels(2);w.setsampwidth(2);w.setframerate(int(round(info.timing.rate)) or 44100);w.writeframes(bytes(sound));w.close()
if a.backup:a.backup.write_bytes(C.string_at(core.retro_get_memory_data(0),core.retro_get_memory_size(0)))
core.retro_unload_game();core.retro_deinit()
# Pace per second of Saturn time: interrupts served in each 60 vertical blanks.
pace=[(samples[i][0],samples[i][1]-samples[i-1][1],samples[i][2]-samples[i-1][2],samples[i][3]-samples[i-1][3],round((samples[i][4]-samples[i-1][4])/224/max(1,samples[i][1]-samples[i-1][1]),2),round((samples[i][5]-samples[i-1][5])/224/max(1,samples[i][1]-samples[i-1][1]),2)) for i in range(1,len(samples))]   # frame, interrupts, vertical blanks, interrupts served late, mean ms preparing a picture, mean ms of game logic
slow=[x for x in pace if x[1]<x[2]-1]
result=dict(state={1:'loading',2:'running',3:'stopped'}.get(d[1],d[1]),stop=stop,kernel=kernel,first_running_frame=first,frames_run=frame-(first or 0),
    interrupts=d[2],saturn_vblanks=d[11],interrupts_per_vblank=round(d[2]/d[11],4) if d[11] else None,
    most_vblanks_between_interrupts=d[17],seconds_below_full_pace=len(slow),seconds_measured=len(pace),slowest_seconds=sorted(slow,key=lambda x:x[1]/max(x[2],1))[:12],
    picture_ms_mean=round(d[20]/224/d[2],2) if d[2] else None,picture_ms_longest=round(d[21]/224,2),plan_ms_mean=round(d[24]/224/d[2],2) if d[2] else None,pads_ms_mean=round(d[25]/224/d[2],2) if d[2] else None,plan_parts_ms_mean=dict(zip(['lines','scroll1','scroll2','scroll3','colours','objects'],[round(x/224/d[2],2) for x in d[26:32]])) if d[2] else None,logic_ms_mean=round(d[36]/224/d[2],2) if d[2] else None,logic_ms_longest=round(d[37]/224,2),interrupts_by_logic_ms_under_4_8_12_16_more=list(d[38:43]),work_over_a_frame=d[43],pictures_skipped_slave_busy=d[50],pictures_made_by_slave=d[51],task_entries_per_interrupt=round(d[45]/d[2],1) if d[2] else None,scans_per_interrupt=round(d[49]/d[2],1) if d[2] else None,first_scan_ms_mean=round(d[46]/224/d[2],2) if d[2] else None,until_idle_scan_ms_mean=round(d[47]/224/d[48],2) if d[48] else None,interrupts_reaching_an_idle_scan=d[48],interrupt_service_ms_mean=round(d[44]/224/d[2],2) if d[2] else None,idle_ms_mean=round(d[32]/224/d[2],2) if d[2] else None,vblanks_lost_after_decoding=d[33],vblanks_lost_otherwise=d[34],pictures_that_decoded=d[35],interrupts_served_late=d[22],vblanks_with_interrupt_unserved=d[23],
    pictures_refused_by_plan=d[14],last_plan_error=struct.unpack('>i',struct.pack('>I',d[15]))[0],graphics_blocks_decoded=d[16],
    sound=dict(zip(['packets','effects_started','voices_taken','codes_without_sound','queue_overflows','cd_commands','musics_started','last_code','musics_asked_again','drive_report','free','sets_loaded'],sound_diag)) if sound_diag else None,audio_seconds=round(len(sound)/4/44100,1) if a.audio else None,musics_started_at_frame=music_frames,
    least_free_task_stack=d[6],unknown_board_reads=d[8],unknown_board_writes=d[9],
    input_words_first_frame={f'{x:04x}/{y:04x}':t for (x,y),t in inputs_seen.items()},host_seconds=round(time.time()-started,1),diagnostic_words=list(d),task_slots=slots,main_task_pace=main_pace,pace=pace,
    scope='Saturn libretro core, CD boot, 4 MiB cartridge; pad input only. Emulator evidence, not console.')
(a.out/'result.json').write_text(json.dumps(result,indent=1));print(json.dumps({k:v for k,v in result.items() if k!='pace'},indent=1))
