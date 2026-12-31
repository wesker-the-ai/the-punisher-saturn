"""Record a MAME golden for the host check with the kit's golden.lua.

Per vblank IRQ: interrupted PC, D0-D7/A0-A6, work RAM and the whole 192 KiB
graphics RAM (delta-coded), plus the ordered log of every I/O read. Inputs
come only from a route file (real ports). A fresh nvram/cfg folder is used
per run so no earlier settings leak in.

Routes: --route FILE ("frame word" lines, kit format) or --fuzz SEED to
generate coin/start plus a seeded pseudo-random pad route.
"""
import argparse,json,os,random,subprocess,sys
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path)
p.add_argument('--kit',required=True,type=Path,help='cps2saturn-main')
p.add_argument('--config',type=Path,default=Path(__file__).resolve().parents[1]/'configs/punisher.capture.yaml')
p.add_argument('--out',required=True,type=Path)
p.add_argument('--frames',type=int,default=3000)
p.add_argument('--route',type=Path);p.add_argument('--fuzz',type=int,help='Seed for a generated play route')
p.add_argument('--players',type=int,default=1,choices=[1,2])
p.add_argument('--poke',default='',help='irq:address:hexbytes[,...]: writes to work RAM on entry to those interrupts (tools/mame/golden_poke.lua); replay with PUNISHER_GOLD_POKE set to the same')
p.add_argument('--snap',type=int,default=0,help='with --poke: a snapshot every N frames, for tools/picture_compare.py')
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=False)
sys.path.insert(0,str(a.kit/'tools'));import cfg
c=cfg.load(str(a.config))
route=out/'route.txt'
if a.route:route.write_text(a.route.read_text())
elif a.fuzz is not None:
    rng=random.Random(a.fuzz);steps={}
    def pad(shift):
        word=rng.choice([0,0,1,1,1,2,2,4,8,5,9,6,10])<<2
        if rng.random()<0.55:word|=1<<6
        if rng.random()<0.25:word|=1<<7
        return word<<shift
    frame=700
    while frame<a.frames:
        steps[frame]=pad(0)|(pad(8) if a.players==2 else 0);frame+=rng.choice([1,1,2,3,4,6,8,12,20,30])
    both=a.players==2
    # Coin and start are exact, and repeat so a continue screen is answered.
    for base in range(600,a.frames,900):
        for k in range(4):steps[base+k]=steps.get(base+k,0)|1|(0x100 if both else 0)
        steps[base+4]=steps.get(base+4,0)&~0x101
        for k in range(60,64):steps[base+k]=steps.get(base+k,0)|2|(0x200 if both else 0)
        steps[base+64]=steps.get(base+64,0)&~0x202
    route.write_text(''.join(f'{f} {w}\n' for f,w in sorted(steps.items())))
else:route.write_text('')
tap=cfg.get(c,'cpu.irq_tap')
env=dict(os.environ,CPS2SAT_OUT=(out/'golden.bin').as_posix(),CPS2SAT_IRQ_TAP=f'{tap[0]:#x},{tap[1]:#x}',
    CPS2SAT_IRQ_VECTOR=f"{cfg.get(c,'cpu.irq_vector_pc'):#x}",
    CPS2SAT_WORK=f"{cfg.get(c,'ram.work_base'):#x},{cfg.get(c,'ram.work_size'):#x}",
    CPS2SAT_OBJ='0x900000,0x30000',CPS2SAT_DELTA='1',CPS2SAT_MAXIRQ=str(a.frames+10),
    CPS2SAT_IO=';'.join(f'{lo:#x}-{hi:#x}' for lo,hi in cfg.get(c,'ram.io_ranges')),
    CPS2SAT_ROUTE=route.as_posix(),CPS2SAT_ROUTE_BITS=';'.join(f'{t}|{f}' for t,f in cfg.get(c,'inputs.route_bits')),
    CPS2SAT_LAST=str(a.frames),CPS2SAT_POKE=a.poke,CPS2SAT_SNAP=str(a.snap),CPS2SAT_KIT_GOLDEN=(a.kit/'tools/mame/golden.lua').resolve().as_posix())
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-video','none','-sound','none','-nothrottle','-skip_gameinfo','-autoboot_delay','0',
    '-keyboardprovider','none','-mouseprovider','none','-joystickprovider','none','-lightgunprovider','none',
    '-nvram_directory',str(out/'nvram'),'-cfg_directory',str(out/'cfg'),'-state_directory',str(out/'sta'),'-snapshot_directory',str(out/'snap'),
    '-autoboot_script',str((Path(__file__).resolve().parent/'mame/golden_poke.lua') if a.poke or a.snap else (a.kit/'tools/mame/golden.lua').resolve())]
with (out/'stdout.txt').open('w') as log:result=subprocess.run(cmd,cwd=out,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=max(600,a.frames))
io=(out/'golden.bin.io.txt')
info=dict(mame_exit=result.returncode,frames=a.frames,golden_bytes=(out/'golden.bin').stat().st_size,irqs=io.read_text().count('V\n'),io_bytes=io.stat().st_size,players=a.players,fuzz=a.fuzz)
(out/'capture.json').write_text(json.dumps(info,indent=1));print(json.dumps(info))
