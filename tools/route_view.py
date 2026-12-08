"""Replay an input route in MAME with snapshots and RAM samples (tools/mame/route_view.lua).

Shows what a golden's route.txt actually plays: snapshot N is frame (N+1)*--snap, and IRQ = frame - 82 in
the goldens (the boot keeps the first 82 interrupts masked). Use a new --out folder per run (fresh nvram).
"""
import argparse,os,subprocess,sys
from pathlib import Path
here=Path(__file__).resolve().parent
p=argparse.ArgumentParser()
p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path)
p.add_argument('--kit',required=True,type=Path);p.add_argument('--config',type=Path,default=here.parent/'configs/punisher.capture.yaml')
p.add_argument('--out',required=True,type=Path);p.add_argument('--frames',type=int,default=3000)
p.add_argument('--route',required=True,type=Path)
p.add_argument('--snap',type=int,default=0);p.add_argument('--peek',default='',help='addr:bytes;addr:bytes (hex addresses)')
p.add_argument('--peek-every',type=int,default=60)
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=False)
sys.path.insert(0,str(a.kit/'tools'));import cfg
c=cfg.load(str(a.config))
env=dict(os.environ,PUNVIEW_BITS=';'.join(f'{t}|{f}' for t,f in cfg.get(c,'inputs.route_bits')),PUNVIEW_LAST=str(a.frames),
    PUNVIEW_LOG=(out/'peek.txt').as_posix(),PUNVIEW_SNAP=str(a.snap),PUNVIEW_PEEK=a.peek,PUNVIEW_PEEK_EVERY=str(a.peek_every),
    PUNVIEW_ROUTE=a.route.resolve().as_posix())
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-video','none','-sound','none','-nothrottle','-skip_gameinfo','-autoboot_delay','0',
    '-keyboardprovider','none','-mouseprovider','none','-joystickprovider','none','-lightgunprovider','none',
    '-nvram_directory',str(out/'nvram'),'-cfg_directory',str(out/'cfg'),'-state_directory',str(out/'sta'),'-snapshot_directory',str(out/'snap'),
    '-autoboot_script',str((here/'mame/route_view.lua').resolve())]
with (out/'stdout.txt').open('w') as log:r=subprocess.run(cmd,cwd=out,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=max(900,a.frames))
print('mame exit',r.returncode)
