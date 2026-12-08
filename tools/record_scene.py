"""Record real input ports, golden state and raw screenshots of an arcade route."""
from pathlib import Path
import argparse
import json
import os
import subprocess
import sys


def main():
    p=argparse.ArgumentParser()
    for name in ('mame','kit','rompath','config','route','out'):
        p.add_argument('--'+name,required=True,type=Path)
    p.add_argument('--last',type=int,default=2400)
    p.add_argument('--frames',default='600,1200,1800,2399')
    p.add_argument('--video',action='store_true',help='Also capture maps/registers for the kit video comparison')
    a=p.parse_args()
    sys.path.insert(0,str(a.kit/'tools'))
    import cfg
    import mame_golden_run
    c=cfg.load(a.config)
    c['paths']={'mame_exe':str(a.mame.resolve()),'rompath':str(a.rompath.resolve())}
    root=a.out.resolve()
    cmd,env,out=mame_golden_run.build(c,'scene',root,str(a.route),str(a.last),None,True,30000)
    if out.exists(): raise SystemExit(f'Refusing to overwrite {out}')
    out.mkdir(parents=True)
    mame_golden_run.seed(c,out)
    original=cmd[cmd.index('-autoboot_script')+1]
    cmd[cmd.index('-autoboot_script')+1]=str(Path(__file__).with_suffix('.lua').resolve())
    cmd+=['-noreadconfig','-seconds_to_run',str(int(a.last/59.637405)+10)]
    env.update(PUNISHER_GOLDEN_LUA=original,PUNISHER_SCENE_OUT=out.as_posix(),PUNISHER_SCENE_FRAMES=a.frames)
    if a.video:
        frame_dir=out/'frames'
        frame_dir.mkdir()
        (out/'manifest.json').write_text(json.dumps(dict(set=c['game']['set'],
            frames=[int(f) for f in a.frames.split(',')],last=a.last,off='',delta=True),indent=2))
        cmd[cmd.index('-autoboot_script')+1]=str(a.kit/'tools/mame/video_frames.lua')
        env.update(CPS2SAT_GOLDEN_LUA=original,CPS2SAT_FRAMES=a.frames,
            CPS2SAT_FRAMES_DIR=frame_dir.as_posix(),CPS2SAT_GFX_RAM='0x900000,0x30000',
            CPS2SAT_GFX_OUT=(out/'gfx.bin').as_posix(),CPS2SAT_GFX_REGION=':gfx')
    with (out/'stdout.txt').open('w') as log:
        r=subprocess.run(cmd,env=dict(os.environ,**env),stdout=log,stderr=subprocess.STDOUT,timeout=120)
    print('MAME exit',r.returncode)
    print((out/'stdout.txt').read_text())
    if r.returncode: raise SystemExit(r.returncode)
    from PIL import Image
    # The MAME build used here is little endian: screen:pixels() returns BGRA.
    for raw in (out/'frames' if a.video else out).glob('f*.rgb'):
        b=raw.read_bytes()
        if len(b)!=384*224*4: raise ValueError(f'Unexpected image size: {raw}')
        Image.frombytes('RGBA',(384,224),b,'raw','BGRA').convert('RGB').save(raw.with_suffix('.png'))


if __name__=='__main__': main()
