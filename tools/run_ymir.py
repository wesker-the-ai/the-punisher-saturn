"""Run an ISO in the headless Ymir runner (work/ymir84/yrun.exe: Ymir with the
console-timing patch of the Captain Commando / Strider projects).

  python tools/run_ymir.py --yrun YRUN.EXE --bios BIOS --cue X.cue --out DIR --frames N
        [--script pad.json] [--shift N] [--shots 300,600 | --shot-every N]
        [--calibrated] [--symbols symbols.json] [--peek NAME[+OFF],...] [--env K=V ...]

--script: the pad scripts of run_paced_emulator.py ([[from,to,"a 2start"],...],
emulator frames); --shift adds frames to every time (Ymir and Beetle do not take
the same time to boot). --calibrated sets the values measured on the console in
those projects (cache line fill 7/58/204 cycles for high RAM / low RAM /
cartridge, bus wait states, VDP1 speed, bus contention). --peek prints the
32-bit words at those symbols whenever one changes. Pictures are written as PNG.
Emulator evidence: calibrated with another game on the user's console, not
checked against this game on the console.
"""
import argparse,json,os,subprocess
from pathlib import Path
CAL=dict(YSLOW='15',YFILLR='7,58,204',YBUS='6000000,7FFFFFF,8,1,8,1,8,1;200000,2FFFFF,8,6,8,6,15,11;2000000,4FFFFFF,53,38,53,38,52,38',YV1PIX='250',YCONT='200')
KEYS=dict(up='U',down='D',left='L',right='R',start='S',a='A',b='B',c='C',x='X',y='Y',z='Z')
p=argparse.ArgumentParser()
p.add_argument('--yrun',required=True,type=Path);p.add_argument('--bios',required=True,type=Path);p.add_argument('--cue',required=True,type=Path);p.add_argument('--out',required=True,type=Path)
p.add_argument('--frames',type=int,required=True);p.add_argument('--script',type=Path);p.add_argument('--shift',type=int,default=0)
p.add_argument('--fit',action='store_true',help='With --calibrated: cache line fill from the cartridge 80 cycles instead of 204, the value that matches the console video of the user of ISO 84 (TIME counter, 28 game steps a second in the stage 1 fight)');p.add_argument('--shots',default='');p.add_argument('--shot-every',type=int,default=0);p.add_argument('--calibrated',action='store_true')
p.add_argument('--symbols',type=Path);p.add_argument('--peek',default='');p.add_argument('--env',action='append',default=[])
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
lines=[]
for start,end,keys in (json.loads(a.script.read_text()) if a.script else []):
    per={'1':'','2':''}
    for k in keys.split():
        port,name=('2',k[1:]) if k[0]=='2' else ('1',k);per[port]+=KEYS[name]
    for port,letters in per.items():
        if letters:lines.append(f'{start+a.shift} {end+a.shift} {port}{letters}')
pad=a.out/'pad.txt';pad.write_text('\n'.join(lines)+'\n')
shots=[int(s) for s in a.shots.split(',') if s]+(list(range(a.shot_every,a.frames+1,a.shot_every)) if a.shot_every else [])
env=dict(os.environ)
if a.calibrated:env.update(CAL)
if a.fit:env['YFILLR']='7,58,80'
sym=None
if a.symbols:
    # Times count from the field where the game starts running (boot_diag[1]==2), as in run_paced_emulator.py
    sym=json.loads(a.symbols.read_text());sym=sym.get('symbols',sym);env['YSTART']=f'{sym["_boot_diag"]+4:x}:2';env['YSHOTG']='1'
    env['YSAMPLE']=f'60;{sym["_slot_ticks"]:x}:40;{sym["_slot_entries"]:x}:40;{sym["_boot_diag"]:x}:d0;{sym["_punisher_sound_diag"]:x}:30'
if a.peek:
    out=[]
    for item in a.peek.split(','):
        name,_,off=item.partition('+');out.append(f'{sym["_"+name]+int(off or 0,0):x}')
    env['YPEEK']=','.join(out)
for kv in a.env:
    k,_,v=kv.partition('=');env[k]=v
for old in a.out.glob('y_*.ppm'):old.unlink()
log=a.out/'log.txt'
with log.open('w') as f:
    code=subprocess.run([str(a.yrun),str(a.bios),str(a.cue),str(a.frames),','.join(map(str,shots)) or '-1',str(pad),str(a.out)],env=env,stdout=f,stderr=subprocess.STDOUT).returncode
from PIL import Image
for ppm in sorted(a.out.glob('y_*.ppm')):
    Image.open(ppm).save(a.out/f'frame-{int(ppm.stem[2:]):06d}.png');ppm.unlink()
    (a.out/f'v_{ppm.stem[2:]}.bin').unlink(missing_ok=True)
result=dict(exit=code,frames=a.frames,calibrated=a.calibrated,pictures=len(shots),log=str(log))
if sym and (a.out/'samples.bin').exists():
    import struct
    raw=(a.out/'samples.bin').read_bytes();size=4+64+64+208+48;rows=[]
    for i in range(0,len(raw)-size+1,size):
        t=struct.unpack_from('<i',raw,i)[0];ticks=struct.unpack_from('>16I',raw,i+4);entries=struct.unpack_from('>16I',raw,i+68);rows.append((t,ticks,entries,struct.unpack_from('>52I',raw,i+132),struct.unpack_from('>12I',raw,i+340)))
    if len(rows)>1:
        main=max(range(16),key=lambda k:rows[-1][1][k])     # the task that takes most time: one entry per game step
        result['main_task_pace']=[[rows[i][0],rows[i][2][main]-rows[i-1][2][main],round((rows[i][1][main]-rows[i-1][1][main])/224/max(1,rows[i][2][main]-rows[i-1][2][main]),2)] for i in range(1,len(rows))]
        result['interrupts_per_second']=[rows[i][3][2]-rows[i-1][3][2] for i in range(1,len(rows))]
        d=rows[-1][3];s=rows[-1][4];result['boot_diag_state']=d[1];result['sound']=dict(effects_started=s[1],codes_without_sound=s[3],musics_started=s[6],musics_asked_again=s[8],sets_loaded=s[11])
print(json.dumps(result))
