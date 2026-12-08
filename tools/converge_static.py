"""Iterate static code map <-> MAME indirect-target census until no new targets.

Each round: rebuild the static map (learn_cfg68k.py, pointer following on,
raw scan off) with the base roots plus every target seen so far; then run
census_indirect.py on the sites still unresolved, over several seeded
routes. Stops when a round adds no target. All paths are parameters.
"""
import argparse,json,os,shutil,subprocess,sys
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path)
p.add_argument('--program',required=True,type=Path,help='world.program.bin')
p.add_argument('--adapter',required=True,type=Path,help='Folder with learn_cfg68k.py and base roots.txt')
p.add_argument('--deps',required=True,type=Path,help='Folder with capstone')
p.add_argument('--out',required=True,type=Path)
p.add_argument('--seconds',type=int,default=300);p.add_argument('--seeds',type=int,default=2)
p.add_argument('--rounds',type=int,default=8)
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
tools=Path(__file__).resolve().parent
work=out/'adapter';work.mkdir(exist_ok=True)
for f in a.adapter.glob('*.py'):shutil.copyfile(f,work/f.name)
base=(a.adapter/'roots.txt').read_text().split()
known=set();state=out/'targets_all.json';site_targets={}
if state.exists():
    site_targets=json.loads(state.read_text());known={t for v in site_targets.values() for t in v}
history=[]
for round_number in range(1,a.rounds+1):
    (work/'roots.txt').write_text(' '.join(base+sorted(known,key=lambda x:int(x,16))))
    cfg=out/f'round{round_number:02d}';cfg.mkdir(exist_ok=True)
    env=dict(os.environ,PYTHONPATH=str(a.deps.resolve()),PUNISHER_PROGRAM=str(a.program.resolve()),LEARN_OUT=str(cfg),PUNISHER_SCAN='0',PUNISHER_FOLLOW_POINTERS='1')
    text=subprocess.run([sys.executable,'-u',str(work/'learn_cfg68k.py'),'build'],env=env,capture_output=True,text=True,check=True).stdout
    summary=[line for line in text.splitlines() if line.startswith(('reachable','unresolved'))][-2:]
    data=json.loads((cfg/'cfg.json').read_text());added=0
    for seed in range(1,a.seeds+1):
        for players in (1,2):
            run=cfg/f'census-s{seed}-p{players}'
            if not run.exists():
                subprocess.run([sys.executable,str(tools/'census_indirect.py'),'--mame',str(a.mame),'--rompath',str(a.rompath),'--cfg',str(cfg/'cfg.json'),'--out',str(run),'--seconds',str(a.seconds),'--seed',str(seed*100+round_number),'--players',str(players)],check=True,capture_output=True)
            report=json.loads((run/'targets.json').read_text())
            (run/'debug.log').unlink(missing_ok=True)   # tens of MB per run; targets.json keeps the result
            for site,targets in report['targets'].items():
                for t in targets:
                    if int(t,16)<len(a.program.read_bytes()) and not int(t,16)&1:
                        site_targets.setdefault(site,[])
                        if t not in site_targets[site]:site_targets[site].append(t)
                        if t not in known:known.add(t);added+=1
    state.write_text(json.dumps(site_targets,indent=1))
    history.append(dict(round=round_number,map=summary,instructions=len(data['seen']),bytes=sum(data['seen'].values()),functions=len(data['funcs']),unresolved_sites=len(data['unresolved_sites']),new_targets=added,known_targets=len(known)))
    print(json.dumps(history[-1]),flush=True)
    (out/'history.json').write_text(json.dumps(history,indent=1))
    if not added:break
