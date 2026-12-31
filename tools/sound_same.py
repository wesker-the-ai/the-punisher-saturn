"""Which sound codes are one and the same sound: the game gives many of its effects two or more numbers, so that two of them can
sound at once, and the disc needs the samples of each only once ("same" of the plans of tools/sound_refit.py).

  python tools/sound_same.py --pack DIR [--pack DIR ...] [--extra 0087,0130] --board sound_board.exe --program ps_q.5k
                             --samples qsound.samples.bin --dsp dl-1425.bin [--raw DIR ...]

DIR: folders of tools/sound_regen.py; every code is played by our board with the packet recipe.json has for it (the plain one for
those of --extra) and compared with the others of about its length, at every shift. Prints the groups with 0.9999 or more, and what
each code sounds louder than the first of its group.
"""
import argparse,json
from pathlib import Path
import numpy as np
import sound_clip as sc
p=argparse.ArgumentParser();p.add_argument('--pack',type=Path,action='append',required=True);p.add_argument('--extra',default='');p.add_argument('--raw',type=Path,action='append',required=True)
for n in ('board','program','samples','dsp'):p.add_argument('--'+n,required=True,type=Path)
p.add_argument('--gain',type=float,default=3.0);p.add_argument('--least',type=float,default=0.9999);a=p.parse_args();sc.setup(a,[d.resolve() for d in a.raw])
packet={k:[0,0,0,sc.PAN,0,0,0,0,0] for k in a.extra.split(',') if k};loops=set()
for d in a.pack:
    for op in json.loads((d/'recipe.json').read_text())['clips'].values():
        packet[op['code']]=op['packet']
        if op['loop']:loops.add(op['code'])
sound={}
for k in sorted(set(packet)-loops):
    sc.now_packet[:]=packet[k];s=sc.render(int(k,16),9);level=np.abs(s).max(1);loud=np.nonzero(level>max(24,level.max()/200))[0];sound[k]=(s[loud[0]:loud[-1]+1,0]+s[loud[0]:loud[-1]+1,1]).astype(np.float64)
first={};found={};near=[]
for i,k in enumerate(sorted(sound)):
    y=sound[k]
    for o in sorted(found):
        x=sound[o]
        if abs(len(x)-len(y))>0.02*max(len(x),len(y))+60:continue
        N=1
        while N<len(x)+len(y):N*=2
        c=float(np.fft.irfft(np.fft.rfft(x,N)*np.conj(np.fft.rfft(y,N)),N).max()/np.sqrt((x*x).sum()*(y*y).sum()))
        if c>=a.least:found[o].append((k,round(20*float(np.log10(np.sqrt((y*y).mean()/(x*x).mean()))),2)));break
        if c>0.97:near.append((k,o,round(c,4)))
    else:found[k]=[]
print(len(sound),'codes,',sum(1 for v in found.values() if v),'groups; nearly the same, and not joined:',near)
print(json.dumps([[o]+[k for k,_ in v] for o,v in found.items() if v]));print('louder than the first (dB):',{k:d for v in found.values() for k,d in v if abs(d)>=0.1})
