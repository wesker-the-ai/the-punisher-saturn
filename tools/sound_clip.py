"""How a clip of the disc is made from the output of our sound board (tools/host/sound_board.c): shared by tools/sound_regen.py
and tools/sound_refit.py. What is decided here once, with floating point (decide), goes into recipe.json; what makes the samples
from that uses whole numbers only (exec_clip, numpy int64) and is what the web patcher repeats (tools/web/sound_make.js).

Board output: 16-bit stereo at 60 MHz / 2496 = 312500/13 Hz, from the moment the packet is sent, 2 s after reset.
"""
import math,os,subprocess
import numpy as np
SRC_N,SRC_D=312500,13                     # the board's sample rate, as a fraction
SRC=SRC_N/SRC_D;BOOT='2';PAN=0x10
PH,TAPS,QB=64,48,14                       # filter: phases, taps, bits of its coefficients
LOOPS={0x0062:(30112,0),0x006c:(59489,0),0x007b:(106568,0),0x0050:(192000,1),0x0096:(192000,1)}   # as tools/sound_pack.py: samples at 48 kHz, blend
LOOP_AT=int(round(20*SRC))                # where a loop is taken from: 20 s after the send
def setup(args,raws):
    """args: --board, --program, --samples, --dsp and --gain; raws: folders where the board's output is kept, the first for the new ones."""
    global a,raw_dirs
    a=args;raw_dirs=raws;raws[0].mkdir(parents=True,exist_ok=True)
now_packet=[]
def packet(code):return now_packet
def render(code,seconds):
    name=f'{code:04x}-{seconds}-'+''.join(f'{b:02x}' for b in packet(code))+'.raw';f=next((d/name for d in raw_dirs if (d/name).exists()),raw_dirs[0]/name)
    if not f.exists():
        part=f.with_name(f'{f.name}.{os.getpid()}')      # whole or not there at all: several runs may share the folder
        subprocess.run([str(a.board),'--program',str(a.program),'--samples',str(a.samples),'--dsp',str(a.dsp),'--code',f'{code:04x}','--seconds',str(seconds),'--boot',BOOT,
                        '--bytes',' '.join(f'{b:x}' for b in packet(code)),'--raw',str(part)],check=True,stdout=subprocess.DEVNULL);os.replace(part,f)
    return np.fromfile(f,dtype='<i2').reshape(-1,2).astype(np.int64)
def real_rate(word):
    octave=(word>>11)&15;octave-=16 if octave>7 else 0;return octave,word&1023
def step(word):                            # board samples per clip sample, as a fraction
    octave,fns=real_rate(word);num=SRC_N*1024;den=SRC_D*44100*(1024+fns)
    if octave<0:num<<=-octave
    else:den<<=octave
    g=math.gcd(num,den);return num//g,den//g
filters={}
def table(word):
    """PH x TAPS coefficients for this rate: a windowed sinc cut at 0.45 of the new rate; every row adds up to 1."""
    if word not in filters:
        num,den=step(word);cut=min(0.45*den/num,0.5);rows=[]
        for ph in range(PH):
            t=np.arange(TAPS)-(TAPS//2-1)-ph/PH;h=2*cut*np.sinc(2*cut*t)*np.kaiser(2*TAPS+1,8.0)[np.clip(np.round((t/(TAPS//2)+1)*TAPS).astype(int),0,2*TAPS)]
            q=np.round(h/h.sum()*(1<<QB)).astype(np.int64);q[np.argmax(q)]+=(1<<QB)-q.sum();rows.append(q)
        filters[word]=np.array(rows)
    return filters[word]
def flat_table(word):
    """The table of tools/sound_rates.py: cut at 0.49 of the new rate, and up to there it gives back what the SCSP takes away when it
    plays the clip (it draws straight lines between the samples: the square of sin(x)/x, 4 dB less at 0.35 of the rate and 7.5 at
    0.49). The response asked for, by its Fourier sum, under a Kaiser window; every row adds up to 1."""
    if word not in filters:
        num,den=step(word);new=den/num;cut=min(0.49*new,0.5);f=(np.arange(2000)+0.5)/2000*cut;want=1/np.sinc(np.minimum(f/new,0.5))**2;rows=[]
        for ph in range(PH):
            t=np.arange(TAPS)-(TAPS//2-1)-ph/PH;x=np.clip(t/(TAPS/2),-1,1);h=2*cut*(np.cos(2*np.pi*np.outer(t,f))@want)/2000*np.i0(4*np.sqrt(1-x*x))/np.i0(4)
            q=np.round(h/h.sum()*(1<<QB)).astype(np.int64);q[np.argmax(q)]+=(1<<QB)-q.sum();rows.append(q)
        filters[word]=np.array(rows)
    return filters[word]

def shape(word):return table(word)            # which of the two: a tool that wants the other says sound_clip.shape=sound_clip.flat_table

# ---- what the patcher repeats: whole numbers only (// is the floor) ----
def exec_mono(s,mode):return s[:,0]+s[:,1] if mode==0 else s[:,1 if mode==2 else 0].copy()     # both channels, left, right
def exec_resample(m,word,count,num,den,circular):
    h=shape(word);k=np.arange(count,dtype=np.int64);pos=k*num;i0=pos//den;ph=(pos-i0*den)*PH//den;acc=np.zeros(count,dtype=np.int64);n=len(m)
    for j in range(TAPS):
        i=i0-(TAPS//2-1)+j
        if circular:x=m[i%n]
        else:x=np.where((i>=0)&(i<n),m[np.clip(i,0,n-1)],0)
        acc+=x*h[ph,j]
    return acc//(1<<QB)
def exec_clip(s,op):
    """s: the board's output for op['code'] (stereo). Returns the clip's bytes (signed 8 bit)."""
    n=op['length'];b=op['begin'];m=exec_mono(s[b:b+n],op['mode'])
    if len(m)<n:m=np.concatenate([m,np.zeros(n-len(m),dtype=np.int64)])
    f=op['fade']
    if op['loop']==2:                      # steady noise: its end fades into what came before its start
        w=exec_mono(s[b-f:b],op['mode']);i=np.arange(f,dtype=np.int64);m[n-f:]=(m[n-f:]*(f-1-i)+w*i)//(f-1)
    elif not op['loop'] and f>1:
        i=np.arange(f,dtype=np.int64);m[n-f:]=m[n-f:]*(f-1-i)//(f-1)
    if op['loop']:r=exec_resample(m,op['word'],op['count'],n,op['count'],True)
    else:r=exec_resample(m,op['word'],op['count'],op['num'],op['den'],False)
    y=np.clip((r*op['mul']+(1<<15))//(1<<16),-128,127)
    if op['count']&1:y=np.append(y,y[0] if op['loop'] else 0)
    return y.astype(np.int8).tobytes()

# ---- the decisions (floating point, once) ----
def decide(code,word,count,loop):
    op=dict(code=f'{code:04x}',packet=list(packet(code)),word=word,count=count,loop=0,fade=0)
    num,den=step(word)
    if loop:
        period48,blend=LOOPS[code];n=int(round(period48*SRC/48000));s=render(code,26);b=LOOP_AT
        if not blend:                      # the exact period, to the sample, on our own output
            ref=(s[b:b+8000,0]+s[b:b+8000,1]).astype(np.float64);best=None
            for d in range(n-12,n+13):
                v=(s[b+d:b+d+8000,0]+s[b+d:b+d+8000,1]).astype(np.float64);r=float((ref*v).sum()/math.sqrt((ref*ref).sum()*(v*v).sum()+1e-9))
                if best is None or r>best[0]:best=(r,d)
            n=best[1];op['alike']=round(best[0],5)
        op.update(loop=2 if blend else 1,begin=b,length=n,fade=1200 if blend else 0,seconds=26);seg=s[b-op['fade']:b+n].astype(np.float64)
    else:
        s=render(code,9);level=np.abs(s).max(1);peak=level.max();quiet=max(24,peak/200);loud=np.nonzero(level>quiet)[0]
        b=max(0,int(loud[0])-24);n=(count*num+den-1)//den
        op.update(begin=b,length=n,fade=min(120,n),num=num,den=den,seconds=9);seg=s[b:b+n].astype(np.float64)
        op['tail_left']=round(float(np.abs(s[b+n:b+n+2400]).max())/max(1.0,float(peak)),3) if b+n<len(s) else 0
    l,r=seg[:,0],seg[:,1];power=math.sqrt(((l*l).mean()+(r*r).mean())/2);corr=float((l*r).sum()/math.sqrt((l*l).sum()*(r*r).sum()+1e-9))
    op['mode']=0 if corr>0.3 else 1;m=(l+r) if op['mode']==0 else l;now=math.sqrt((m*m).mean());scale=a.gain*(power/now if now else 1)
    op['mul']=1<<16;plain=exec_clip(s,dict(op,mul=1<<24,count=count&~1 or count))   # for the peak only
    probe=dict(op);probe['mul']=1<<16
    # peak of the resampled clip before its 8 bits
    mm=exec_mono(s[op['begin']:op['begin']+op['length']],op['mode'])
    rr=exec_resample(mm,word,count,op['length'] if op['loop'] else num,count if op['loop'] else den,bool(op['loop']))
    peak=float(np.abs(rr).max())*scale;tl=int(math.floor(20*math.log10(32512/peak)/0.375)) if 0<peak<32512 else 0;tl=max(0,min(tl,120))
    op['tl']=tl;op['mul']=int(round(scale*10**(tl*0.375/20)/256*65536))
    return op,s
