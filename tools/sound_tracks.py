"""The music tracks of the disc made from our own sound board (tools/host/sound_board.c), with integer arithmetic
only, so that the web patcher can make the same bytes from the user's ROMs.

  python tools/sound_tracks.py --out PACK_DIR --list music44/list.txt [--list ...] --old OLD_PACK_DIR --board sound_board.exe
        --resample sound_resample.exe --filter filter-44100.bin --program ps_q.5k --samples qsound.samples.bin --dsp dl-1425.bin [--raw CACHE]

A track: the music from the moment its packet is sent (2 s after the board's reset), at 44100 Hz (the board's
312500/13 Hz through tools/host/sound_resample.c), times 3, 16 bit stereo, in whole sectors. A music that repeats
holds its introduction and LOOPS periods (one if the period is 90 s or longer; otherwise two or more, until they
make 90 s), then three more seconds fading out: the drive plays the track again from its start. A music that
plays once is as long as it sounds. Periods and introductions: the table of tools/sound_pack.py (measured on MAME
recordings). PACK_DIR/tracks.json is the recipe: per track the packet, the frames and the fade; sound.json is
updated. --old: the tracks made from MAME recordings, to compare the first seconds with."""
import argparse,json,math,subprocess,zlib
from pathlib import Path
import numpy as np
p=argparse.ArgumentParser()
p.add_argument('--out',required=True,type=Path);p.add_argument('--list',required=True,type=Path,action='append');p.add_argument('--old',type=Path)
p.add_argument('--board',required=True,type=Path);p.add_argument('--resample',required=True,type=Path);p.add_argument('--filter',required=True,type=Path)
p.add_argument('--program',required=True,type=Path);p.add_argument('--samples',required=True,type=Path);p.add_argument('--dsp',required=True,type=Path)
p.add_argument('--raw',type=Path);p.add_argument('--least',type=float,default=90.0,help='Seconds of periods a repeating track holds at least');p.add_argument('--fade',type=float,default=3.0)
a=p.parse_args();out=a.out.resolve();raw_dir=(a.raw or out/'raw').resolve();raw_dir.mkdir(parents=True,exist_ok=True)
GAIN=3;RATE=44100;BOOT='2'
# code -> (period in seconds, seconds of introduction, plays once): tools/sound_pack.py
MUSIC={0x0000:(2502912/48000,0,0),0x0001:(11796480/48000,0,0),0x0008:(7995648/48000,0,0),0x000d:(4078848/48000,0,0),0x0004:(7677696/48000,6.6,0),
       0x0010:(0,0,1),0x0014:(0,0,1),0x0002:(8860416/48000,2.6,0),0x0003:(4423680/48000,0,0),0x0005:(9550848/48000,4.2,0),0x0006:(2843904/48000,9.1,0),0x0009:(3210240/48000,0,0),
       0x000a:(3690240/48000,0,0),0x000b:(811776/48000,7.4,0),0x000c:(372480/48000,0,0),0x000e:(3690240/48000,3.4,0),0x000f:(6635520/48000,0,0),
       0x0011:(0,0,1),0x0012:(1383936/48000,0,0),0x0013:(0,0,1),0x0018:(3097344/48000,0,0),0x001a:(8567040/48000,0.7,0),0x001b:(9967872/48000,8.12,0),0x00a1:(2584320/48000,0,0),0x00a2:(9292032/48000,0,0),
       0x00a0:(3964416/48000,7.2,0),0x00a4:(8157695/48000,1.7,0)}
ONCE={0x0010:5.337,0x0014:3.02,0x0011:7.267,0x0013:5.243}     # seconds they sound (MAME recordings); half a second is added
packets={}
for f in a.list:
    for line in f.read_text().split('\n'):
        w=line.split()
        if len(w)>=11:packets[int(w[0],16)]=[int(x,16) for x in w[2:11]]
summary=json.loads((out/'sound.json').read_text());recipe=dict(rate=RATE,gain=GAIN,boot_seconds=float(BOOT),tracks=[]);total=0
for n,code in enumerate(sorted(MUSIC)):
    period,intro,once=MUSIC[code];track=n+2;b=packets[code]
    if once:loops=0;seconds=ONCE[code]+0.5;fade=0
    else:loops=1 if period>=a.least else max(2,math.ceil(a.least/period));seconds=intro+loops*period+a.fade;fade=int(round(a.fade*RATE))
    frames=int(round(seconds*RATE));board=math.ceil(seconds)+2
    raw=raw_dir/f'm{code:04x}-{board}.raw';res=raw_dir/f'm{code:04x}-{board}-44.raw'
    if not res.exists():
        subprocess.run([str(a.board),'--program',str(a.program),'--samples',str(a.samples),'--dsp',str(a.dsp),'--code',f'{code:04x}','--seconds',str(board),'--boot',BOOT,
                        '--bytes',' '.join(f'{x:x}' for x in b),'--raw',str(raw)],check=True,stdout=subprocess.DEVNULL)
        subprocess.run([str(a.resample),str(a.filter),str(raw),str(res)],check=True,stdout=subprocess.DEVNULL);raw.unlink()
    x=np.fromfile(res,dtype='<i2',count=frames*2).reshape(-1,2).astype(np.int64);assert len(x)==frames,(hex(code),len(x),frames)
    # ---- whole numbers only from here (what the patcher repeats) ----
    y=x*GAIN
    if fade:
        i=np.arange(fade,dtype=np.int64)[:,None];y[frames-fade:]=y[frames-fade:]*(fade-1-i)//(fade-1)
    clipped=int((np.abs(y)>32767).sum());y=np.clip(y,-32768,32767).astype('<i2');data=y.tobytes();data+=bytes(-len(data)%2352)
    (out/f'track{track:02d}.bin').write_bytes(data)
    check=None
    if a.old and (a.old/f'track{track:02d}.bin').exists():
        k=min(frames,RATE*20);o=np.fromfile(a.old/f'track{track:02d}.bin',dtype='<i2',count=k*2).reshape(-1,2).astype(np.float64);u=y[:k].astype(np.float64);k=min(len(o),len(u));best=(0,0)
        for sh in range(-800,801,4):
            p_=o[max(0,sh):k+min(0,sh),0];q=u[max(0,-sh):k-max(0,sh),0];r=float((p_*q).sum()/math.sqrt((p_*p_).sum()*(q*q).sum()+1e-9))
            if r>best[0]:best=(r,sh)
        check=dict(alike=round(best[0],3),shift=best[1],level=round(float(np.sqrt((u*u).mean())/np.sqrt((o*o).mean()+1e-9)),3))
    recipe['tracks'].append(dict(track=track,code=f'{code:04x}',packet=b,board_seconds=board,frames=frames,fade=fade,size=len(data),crc32=f'{zlib.crc32(data)&0xffffffff:08x}'))
    t=summary['tracks'][f'{code:04x}'];assert t['track']==track
    t.update(seconds=round(frames/RATE,3),sectors=len(data)//2352,clipped_samples=clipped,peak=int(np.abs(y).max()),introduction_seconds=intro,loops=loops,fade_seconds=a.fade if fade else 0)
    total+=frames/RATE;print(f'{code:04x} track {track} loops {loops} seconds {frames/RATE:.1f} clipped {clipped} peak {int(np.abs(y).max())} {check}')
summary['tracks_made_by']='tools/sound_tracks.py';(out/'sound.json').write_text(json.dumps(summary,indent=1));(out/'tracks.json').write_text(json.dumps(recipe,separators=(',',':')))
print('tracks',len(MUSIC),'seconds',round(total),'=',round(total/60,1),'min')
