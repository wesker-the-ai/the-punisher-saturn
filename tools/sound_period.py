"""Period of looping musics and effects, from long MAME recordings (tools/sound_render.py).

  python tools/sound_period.py DIR/clips/CODE.wav ... [--least 0.3]

Per recording (48 kHz stereo): the repeat period in samples (the lag at which
the loudness envelope repeats, refined to the sample on the waveform), the
seconds of introduction before the repeating part begins, and how alike two
consecutive periods are (1 = identical). The shortest period that repeats as
well as its multiples is taken.
"""
import argparse,wave
from pathlib import Path
import numpy as np
p=argparse.ArgumentParser();p.add_argument('files',nargs='+',type=Path);p.add_argument('--least',type=float,default=0.3,help='Shortest period looked for, seconds')
a=p.parse_args()
for path in a.files:
    w=wave.open(str(path));rate=w.getframerate();x=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').reshape(-1,2).astype(np.float64);w.close()
    m=x.mean(1);n=len(m);hop=rate//100;e=np.sqrt((m[:n//hop*hop].reshape(-1,hop)**2).mean(1));count=len(e)
    half=count//2;tail=e[half:]-e[half:].mean()          # the second half is surely inside the loop
    def alike(lag):                                       # envelope of the tail against itself `lag` earlier
        u=e[half-lag:count-lag]-e[half-lag:count-lag].mean();return float((tail*u).sum()/np.sqrt((tail*tail).sum()*(u*u).sum()+1e-9))
    lags=np.arange(int(a.least*100),half-1);score=np.array([alike(int(l)) for l in lags]);best=score.max()
    lag=int(lags[np.nonzero(score>=best-0.02)[0][0]])     # the first lag about as good as the best one
    # to the sample
    at=n*3//4;span=min(rate*4,n-at-1);ref=m[at:at+span];top=None
    for d in range(lag*hop-2*hop,lag*hop+2*hop+1):
        seg=m[at-d:at-d+span];r=float((ref*seg).sum()/np.sqrt((ref*ref).sum()*(seg*seg).sum()+1e-9))
        if top is None or r>top[1]:top=(d,r)
    period=top[0];pl=period//hop
    # introduction: the first moment from which the envelope equals itself one period later
    diff=np.abs(e[:count-pl]-e[pl:]);scale=e.mean()+1e-9;win=200;intro=0
    for start in range(0,len(diff)-win,10):
        if diff[start:start+win].mean()<0.15*scale and np.abs(e[start:start+win]).mean()>0.05*scale:intro=start;break
    print(f'{path.stem} seconds {n/rate:.1f} period {period} ({period/rate:.3f} s) envelope {best:.3f} wave {top[1]:.3f} introduction {intro/100:.2f} s')
