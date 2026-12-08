"""Capture independent per-call MAME references, not a whole-roll trace."""
import argparse,concurrent.futures,subprocess,sys,json
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path);p.add_argument('--out',required=True,type=Path)
a=p.parse_args();root=Path(__file__).resolve().parent
cases=[('wait_first',4,'1'),('wait_last',4,'w@ff7af6==1'),
       ('scroll_first',6,'1'),('scroll_last',6,'b@ff7af0==49 && (w@ff72ba&f)==0'),
       ('tail_first',8,'1'),('tail_last',8,'w@ff7af6==2'),
       ('finish_first',10,'1'),('finish_last',10,'w@ff7af6==1')]
def capture(item):
    name,state,condition=item;folder=a.out/name
    command=[sys.executable,str(root/'capture_decimal_reference.py'),'--mame',str(a.mame),'--rompath',str(a.rompath),'--out',str(folder),'--entry','12676','--exit','a2d4','--video','--condition',f'(sr&2000)==0 && d@usp==a2d4 && w@ff729e=={state:x} && ({condition})']
    result=subprocess.run(command,capture_output=True,text=True,timeout=120)
    return dict(name=name,state=state,passed=result.returncode==0,message=(result.stdout+result.stderr)[-1500:])
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:results=list(pool.map(capture,cases))
for result in results:print(json.dumps(result))
if not all(result['passed'] for result in results):raise SystemExit(1)
