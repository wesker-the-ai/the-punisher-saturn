"""Filter table for the integer resampler (tools/host/sound_resample.c, tools/web/sound_resample.js).

  python tools/sound_filter.py --deps work/python-deps --out TABLE.bin --rate 44100 [--phases 64] [--taps 32]

The sound board gives 60000000/2496 = 24038.46 Hz. The table is a windowed sinc, cut at 0.45 of the lower of
the two rates, in PHASES+1 rows of TAPS coefficients (Q14, each row adds to 16384). Taps grow with the ratio
when going down. It is computed here once, with floats, and travels with the patch: the resampler itself only
uses integers, so every machine gives the same samples.

File: "PRSF", u16 phases, u16 taps, u32 L, u32 M (output/input = L/M, lowest terms), then the rows, s16 little endian.
"""
import argparse,math,struct,sys
from fractions import Fraction
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--deps',type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--rate',type=int,required=True)
p.add_argument('--phases',type=int,default=64);p.add_argument('--taps',type=int,default=32)
a=p.parse_args()
if a.deps:sys.path.insert(0,str(a.deps))
import numpy as np
ratio=Fraction(a.rate*2496,60000000);L,M=ratio.numerator,ratio.denominator
down=max(1.0,M/L);taps=int(math.ceil(a.taps*down/2)*2);cut=0.45*min(1.0,L/M)*2      # in cycles per input sample, times 2 (sinc argument)
rows=[]
for ph in range(a.phases+1):
    frac=ph/a.phases;k=np.arange(taps)-(taps//2-1)-frac      # distance from the wanted point, in input samples
    u=np.clip(1-(k/(taps/2))**2,0,None);h=cut*np.sinc(cut*k)*np.i0(8.0*np.sqrt(u))/np.i0(8.0)*(np.abs(k)<taps/2)   # Kaiser window, beta 8
    h=h/h.sum();q=np.round(h*16384).astype(int);q[np.argmax(np.abs(q))]+=16384-q.sum();rows.append(q)
data=b'PRSF'+struct.pack('<HHII',a.phases,taps,L,M)+b''.join(struct.pack('<%dh'%taps,*r) for r in rows)
a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_bytes(data)
print(dict(rate=a.rate,L=L,M=M,phases=a.phases,taps=taps,bytes=len(data)))
