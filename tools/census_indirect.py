"""Census of indirect jump/call targets in MAME, to close the static code map.

The static map (learn_cfg68k.py) cannot follow jumps through registers. This
runs the arcade in MAME with a breakpoint on every unresolved site listed in
cfg.json and records where each one actually goes, under coin/start and a
seeded pseudo-random pad route (real input ports only; no memory writes).

The result is a lower bound: only targets reached on the routes played.
Output: targets.json (site -> sorted targets) and roots_census.txt.
"""
import argparse,collections,json,random,re,subprocess
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path)
p.add_argument('--cfg',required=True,type=Path,help='cfg.json with unresolved_sites')
p.add_argument('--out',required=True,type=Path)
p.add_argument('--seconds',type=int,default=180,help='Emulated seconds')
p.add_argument('--seed',type=int,default=1)
p.add_argument('--players',type=int,default=1,choices=[1,2])
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=False)
sites=json.loads(a.cfg.read_text())['unresolved_sites']
def target_expression(operands):
    m=re.fullmatch(r'\((a\d)\)',operands.strip())
    if m:return m[1]
    m=re.fullmatch(r'\((a\d),\s*([ad]\d)\.w\)',operands.strip())
    if m:return f'({m[1]}+(({m[2]}&7fff)-({m[2]}&8000)))&ffffff'
    m=re.fullmatch(r'\$([0-9a-f]+)\((a\d)\)',operands.strip())
    if m:return f'({m[2]}+{m[1]})&ffffff'
    return None
commands=[];skipped=[]
for number,site in enumerate(sites,1):
    expression=target_expression(site['operands'])
    if expression is None:skipped.append(site);continue
    commands.append(f'bpset {site["address"]:x},1,{{printf "IND,%X,%X\\n",curpc,{expression};go}}')
commands.append('go')
(out/'census.cmd').write_text('\n'.join(commands)+'\n')
# Input route: coin and start early, then a seeded fuzz of directions and
# buttons held for random spans. Coins and starts repeat to continue.
rng=random.Random(a.seed);frames=a.seconds*60;route={}
fields=[(':IN0','Coin 1'),(':IN0','1 Player Start'),(':IN1','P1 Right'),(':IN1','P1 Left'),(':IN1','P1 Down'),(':IN1','P1 Up'),(':IN1','P1 Button 1'),(':IN1','P1 Button 2')]
if a.players==2:fields+=[(':IN0','Coin 2'),(':IN0','2 Players Start'),(':IN1','P2 Right'),(':IN1','P2 Left'),(':IN1','P2 Down'),(':IN1','P2 Up'),(':IN1','P2 Button 1'),(':IN1','P2 Button 2')]
def pad(shift):
    word=0;direction=rng.choice([0,0,1,1,1,2,2,4,8,5,9,6,10])
    word|=direction<<2
    if rng.random()<0.55:word|=1<<6
    if rng.random()<0.25:word|=1<<7
    return word<<shift
frame=1
while frame<frames:
    word=pad(0)|(pad(8) if a.players==2 else 0)
    cycle=frame%600
    if cycle<4:word|=1|(1<<8 if a.players==2 else 0)          # coin
    elif 60<=cycle<64:word|=2|(1<<9 if a.players==2 else 0)   # start
    route[frame]=word;frame+=rng.choice([1,1,2,3,4,6,8,12,20,30])
# Make the coin/start windows exact regardless of the fuzz sampling.
for base in range(0,frames,600):
    for k in range(0,4):route[base+k+1]=route.get(base+k+1,0)|1|(1<<8 if a.players==2 else 0)
    route[base+5]=route.get(base+5,0)&~(1|(1<<8))
    for k in range(60,64):route[base+k+1]=route.get(base+k+1,0)|2|(1<<9 if a.players==2 else 0)
    route[base+65]=route.get(base+65,0)&~(2|(1<<9))
(out/'route.txt').write_text(''.join(f'{f} {w}\n' for f,w in sorted(route.items())))
lua='local d=assert(manager.machine.debugger,"debugger unavailable")\nlocal fields={}\n'
for tag,name in fields:lua+='fields[#fields+1]=assert(manager.machine.ioport.ports['+json.dumps(tag)+'].fields['+json.dumps(name)+'])\n'
lua+='local steps={}\nfor line in io.lines('+json.dumps((out/'route.txt').as_posix())+') do local x,y=line:match("^(%d+) (%d+)");if x then steps[tonumber(x)]=tonumber(y) end end\n'
lua+='local frame=0\npunisher_route=emu.add_machine_frame_notifier(function() frame=frame+1;local w=steps[frame];if w then for i,f in ipairs(fields) do if w & (1 << (i-1)) ~=0 then f:set_value(1) else f:clear_value() end end end end)\n'
lua+='for line in io.lines('+json.dumps((out/'census.cmd').as_posix())+') do d:command(line) end\n'
(out/'census.lua').write_text(lua)
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-skip_gameinfo','-video','none','-sound','none','-nothrottle','-seconds_to_run',str(a.seconds),'-debug','-debugger','none','-autoboot_script',str(out/'census.lua'),'-autoboot_delay','0','-debuglog','-keyboardprovider','none','-mouseprovider','none','-joystickprovider','none']
for name in ('nvram','cfg','snapshot','state','input'):cmd.extend(['-'+name+'_directory',str(out/name)])
with (out/'stdout.txt').open('w') as log:
    result=subprocess.run(cmd,cwd=out,stdout=log,stderr=subprocess.STDOUT,timeout=max(600,a.seconds*40))
targets=collections.defaultdict(set);hits=collections.Counter()
with (out/'debug.log').open(errors='replace') as log:
    for line in log:
        m=re.match(r'IND,([0-9A-F]+),([0-9A-F]+)',line)
        if m:targets[int(m[1],16)].add(int(m[2],16));hits[int(m[1],16)]+=1
rom=[t for s in targets.values() for t in s if t<0x180000 and not t&1]
report=dict(mame_exit=result.returncode,seconds=a.seconds,seed=a.seed,players=a.players,sites=len(sites),sites_hit=len(targets),skipped_sites=skipped,
    hits={f'{k:x}':v for k,v in sorted(hits.items())},targets={f'{k:x}':[f'{t:x}' for t in sorted(v)] for k,v in sorted(targets.items())},
    scope='MAME debugger breakpoints on statically unresolved indirect sites; input ports only. Lower bound: targets seen on this route.')
(out/'targets.json').write_text(json.dumps(report,indent=1))
(out/'roots_census.txt').write_text(' '.join(f'{t:x}' for t in sorted(set(rom))))
print(json.dumps(dict(mame_exit=result.returncode,sites=len(sites),sites_hit=len(targets),distinct_targets=len(set(rom)),total_hits=sum(hits.values()),skipped=len(skipped))))
