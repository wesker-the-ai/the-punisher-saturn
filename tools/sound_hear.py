"""How much of an effect gets lost between the arcade's sound board and the SCSP, as the ear tells it: used by tools/sound_rates.py.

Both are cut in 23 ms pieces and those in the 22 bands of the ear (Bark, 100 Hz to 12 kHz), weighted with curve A; the loudness of
a band goes with the fourth root of its power, less what is lost under the music (FLOOR). The loss is the difference of the two,
band by band and piece by piece, over the loudness of the board's: 0 is the same, 1 is silence.
"""
import math
import numpy as np
import sound_clip as sc
RATES=[5512,6300,7350,8820,9800,11025,12600,14700,16000,17640,19600,22050]
BARK=np.array([100,200,300,400,510,630,770,920,1080,1270,1480,1720,2000,2320,2700,3150,3700,4400,5300,6400,7700,9500,12000.])
FLOOR=20.0                                 # RMS in one band, in the board's scale (effects have 300 to 1000 in all)
WIDTH,HOP=0.02322,0.01161
def rate_word(hz):                         # octave and fraction of the SCSP for a rate, as tools/sound_pack.py
    base=44100;h=hz;octave=0
    while h>=2*base and octave<7:base*=2;octave+=1
    while h<base and octave>-8:h*=2;octave-=1
    fns=(h*1024+base//2)//base-1024
    if fns>1023:fns=0;octave+=1
    return ((octave&15)<<11)|fns
def hz_of(word):o,f=sc.real_rate(word);return 44100*2.0**o*(1+f/1024)
def curve_a(f):
    f2=f*f;r=12194**2*f2*f2/((f2+20.6**2)*np.sqrt((f2+107.7**2)*(f2+737.9**2))*(f2+12194**2));return r*r*10**0.2
def bands(x,hz):                           # x: samples x channels -> pieces x bands, mean power of the channels
    n=int(round(hz*WIDTH));hop=hz*HOP;k=max(1,int((len(x)-n)/hop)+1);w=np.hanning(n);f=np.fft.rfftfreq(4*n,1/hz);g=curve_a(f)*2/(4*n)/(w*w).sum()/x.shape[1]
    at=[np.nonzero((f>=a)&(f<b))[0] for a,b in zip(BARK,BARK[1:])];out=np.zeros((k,len(at)))
    for i in range(k):
        y=x[int(i*hop):int(i*hop)+n]
        if len(y)<n:y=np.concatenate([y,np.zeros((n-len(y),x.shape[1]))])
        p=(np.abs(np.fft.rfft(y*w[:,None],4*n,axis=0))**2).sum(1)*g;out[i]=[p[j].sum() for j in at]
    return out
def loudness(e):return (e+FLOOR**2)**0.25-FLOOR**0.5
def scsp(data,tl,hz,count,loop,seconds,gain):   # the clip as the SCSP plays it (straight lines between samples) at 44.1 kHz, in the board's scale
    y=np.frombuffer(data,dtype=np.int8).astype(np.float64)*256*10**(-tl*0.375/20)/gain;p=np.arange(int(seconds*44100))*(hz/44100)
    if loop:return np.interp(p%count,np.arange(count+1),np.append(y[:count],y[0]))
    return np.interp(p,np.arange(len(y)),y,right=0)
def loss(s,op,data,gain):                  # s: the board's output (stereo); op, data: the clip made from it
    b,n=op['begin'],op['length'];seconds=min(n/sc.SRC,4.0);a=loudness(bands(s[b:b+int(seconds*sc.SRC)].astype(np.float64),sc.SRC))
    o=loudness(bands(scsp(data,op['tl'],hz_of(op['word']),op['count'],op['loop'],seconds,gain)[:,None],44100));k=min(len(a),len(o))
    return float(np.abs(a[:k]-o[:k]).sum()/max(1e-9,a[:k].sum()))
def end_of(s,begin,length,part):           # where the clip can end: all but this part of its loudness has gone by (samples from its beginning)
    a=loudness(bands(s[begin:begin+length].astype(np.float64),sc.SRC)).sum(1);t=np.cumsum(a)
    if not t[-1]:return length
    return min(length,int(math.ceil((int(np.searchsorted(t,t[-1]*(1-part)))*HOP+WIDTH)*sc.SRC)))
