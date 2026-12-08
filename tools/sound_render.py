"""Record sound codes one at a time from MAME (tools/mame/sound_render.lua).

  python tools/sound_render.py --mame MAME --rompath ROMS --codes codes.json --out DIR [--frames 480] [--only 0041,00b1] [--long CODE=FRAMES ...]

codes.json comes from tools/sound_codes.py (the packet bytes the game sent with
each code). Writes DIR/all.wav (the whole session), DIR/clips/CODE.wav (one per
code, stereo, 48 kHz, from the frame the packet was written) and DIR/clips.json:
per code, length until it stays silent, peak, level, whether it was still
sounding at the end of its window (music, loops) and how different the two
channels are. Private material: it is the game's audio.
"""
import argparse,json,os,subprocess,wave
from array import array
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path)
p.add_argument('--codes',type=Path);p.add_argument('--out',required=True,type=Path)
p.add_argument('--frames',type=int,default=480,help='Window per code, in frames');p.add_argument('--only',default='')
p.add_argument('--long',action='append',default=[],help='CODE=FRAMES: a longer window for one code (repeatable)')
p.add_argument('--rate',type=int,default=48000,help='Sample rate of the recording');p.add_argument('--start',type=int,default=700);p.add_argument('--gap',type=int,default=40)
p.add_argument('--list',type=Path,help='Use these list lines as they are (see sound_render.lua; +code: no stop before it) instead of --codes')
p.add_argument('--pan',default='10',help='Byte 7 of the packet (hex): 10 is the centre')
a=p.parse_args();out=a.out.resolve();(out/'clips').mkdir(parents=True,exist_ok=True)
codes=json.loads(a.codes.read_text()) if a.codes else {};only={x.lower() for x in a.only.split(',') if x}
longer={k.lower():int(v) for k,v in (x.split('=') for x in a.long)}
lines=[]
for code,info in codes.items():
    if code.startswith('ff') or (only and code not in only):continue
    r=info['rest']                           # bytes 3,4,6,8,9,10,11,12,15 as the game sent them most often
    b=[r[0],r[1],r[2],int(a.pan,16),r[3],r[4],r[5],r[6],r[7]]
    lines.append(f"{code} {longer.get(code,a.frames)} "+' '.join(f'{(x or 0):02x}' for x in b))
if a.list:lines=[x for x in a.list.read_text().splitlines() if x.strip()]
(out/'list.txt').write_text('\n'.join(lines)+'\n')
script=Path(__file__).resolve().parent/'mame'/'sound_render.lua'
env=dict(os.environ,SND_LIST=(out/'list.txt').as_posix(),SND_MARKS=(out/'marks.txt').as_posix(),SND_START=str(a.start),SND_GAP=str(a.gap))
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-video','none','-sound','none','-nothrottle','-skip_gameinfo','-autoboot_delay','0',
    '-keyboardprovider','none','-mouseprovider','none','-joystickprovider','none','-lightgunprovider','none','-samplerate',str(a.rate),
    '-nvram_directory',str(out/'nvram'),'-cfg_directory',str(out/'cfg'),'-wavwrite',str(out/'all.wav'),'-autoboot_script',str(script)]
with (out/'stdout.txt').open('w') as log:subprocess.run(cmd,cwd=out,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=7200)
w=wave.open(str(out/'all.wav'));rate=w.getframerate();ch=w.getnchannels();assert w.getsampwidth()==2 and ch==2,(w.getsampwidth(),ch)
data=array('h');data.frombytes(w.readframes(w.getnframes()));w.close()
report={};seen={}
for line in (out/'marks.txt').read_text().splitlines():
    code,t0,t1,taken=line.replace(',','.').split();seen[code]=seen.get(code,0)+1;code+=f'_{seen[code]}' if seen[code]>1 else '';i0=int(float(t0)*rate);i1=min(int(float(t1)*rate),len(data)//2)
    clip=data[i0*2:i1*2];n=len(clip)//2
    c=wave.open(str(out/'clips'/f'{code}.wav'),'wb');c.setnchannels(2);c.setsampwidth(2);c.setframerate(rate);c.writeframes(clip.tobytes());c.close()
    peak=max((abs(x) for x in clip),default=0);quiet=max(32,peak//100)
    last=max((k for k in range(0,n,16) if abs(clip[2*k])>quiet or abs(clip[2*k+1])>quiet),default=-1)
    first=next((k for k in range(n) if abs(clip[2*k])>quiet or abs(clip[2*k+1])>quiet),-1)
    energy=sum(x*x for x in clip[::8]);side=sum((clip[k]-clip[k+1])**2 for k in range(0,len(clip)-1,16))
    report[code]=dict(taken_frames=int(taken),window_seconds=round(n/rate,3),first_sound_ms=round(first*1000/rate,1) if first>=0 else None,
        sounding_seconds=round((last+16)/rate,3) if last>=0 else 0,peak=peak,rms=round((energy/max(1,len(clip[::8])))**0.5,1),
        still_sounding_at_end=last>=n-rate//4,side_share=round(side/max(1,energy/2*1.0),3) if energy else 0)
(out/'clips.json').write_text(json.dumps(dict(rate=rate,clips=report),indent=1))
silent=[c for c,r in report.items() if not r['peak']];going=[c for c,r in report.items() if r['still_sounding_at_end']]
print(json.dumps(dict(codes=len(report),silent=silent,still_sounding_at_end=going,not_taken=[c for c,r in report.items() if r['taken_frames']<0])))
