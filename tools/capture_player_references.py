"""Independent MAME entry/return fixtures for the real player-update call."""
import argparse,concurrent.futures,json,subprocess,sys
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args();root=Path(__file__).resolve().parent.parent
cases=[('idle',960,0),('right',1020,0x0101),('right_late',1120,0x0101),('left',1320,0x0202),('down',1470,0x0404),('up',1570,0x0808),('diagonal',1670,0x0505),('attack_start',1802,0x1010),('attack_active',1815,None),('jump_start',2002,0x2020),('jump_air',2025,None)]
def capture(case):
 name,frame,buttons=case;condition=f'(sr&2000)==0 && d@usp==16dd2 && temp9>={frame:x} && w@ff5ace==8'
 if buttons is not None:condition+=f' && w@ff5bb2=={buttons:x}'
 command=[sys.executable,str(root/'tools/capture_decimal_reference.py'),'--mame',str(a.mame),'--rompath',str(a.rompath),'--out',str(a.out/name),'--entry','17216','--exit','16dd2','--video','--route',str(root/'routes/player_probe_full.txt'),'--trace','--condition',condition,'--seconds','45']
 r=subprocess.run(command,capture_output=True,text=True);return dict(name=name,passed=r.returncode==0,message=(r.stdout+r.stderr)[-1000:])
with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:results=list(pool.map(capture,cases))
for item in results:print(json.dumps(item))
if not all(x['passed'] for x in results):raise SystemExit(1)
