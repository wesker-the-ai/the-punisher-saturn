"""Sound for the Saturn build, from the MAME recordings of tools/sound_render.py.

  python tools/sound_pack.py --effects PASS_DIR --loops PASS_DIR --music PASS_DIR_44100 --out DIR   (each folder option may repeat)
                             [--gain 3] [--budget 524288]

Effects (every code that is not in MUSIC below) become mono 8-bit clips in one image of the
SCSP's 512 KB RAM (DIR/SND.BIN, loaded as it is: the parked 68000's vectors,
the tables saturn/punisher_sound.c reads, the samples). Each clip gets the
lowest sample rate that keeps its spectrum (the share of energy allowed above
the new band is lowered until everything fits the budget), is stored at full
8-bit scale and carries the level (TL) that puts it back. Clips that sound the
same share their samples. A looping effect is stored as one period.

Musics become CD audio tracks DIR/trackNN.bin (44.1 kHz,
16 bit, stereo, little endian, whole sectors): one period of each (measured
from long recordings, table MUSIC below), played with repeat.

DIR/sound.json describes everything. Private material: it is the game's audio.
"""
import argparse,json,struct,wave
from pathlib import Path
import numpy as np
p=argparse.ArgumentParser()
p.add_argument('--effects',required=True,type=Path,action='append',help='sound_render.py folder with every effect (48 kHz)')
p.add_argument('--loops',required=True,type=Path,action='append',help='sound_render.py folder with long recordings of the looping effects (48 kHz)')
p.add_argument('--music',type=Path,action='append',help='sound_render.py folder with the musics at 44100 Hz; without it no tracks are written')
p.add_argument('--out',required=True,type=Path)
p.add_argument('--gain',type=float,default=3.0,help='Level over the MAME recording, clips and tracks alike')
p.add_argument('--budget',type=int,default=0x80000,help='Bytes of SCSP RAM')
p.add_argument('--fit-last',default='',help='SET:CODE,... (code in hex): codes of that set that do not count when the rates of a set are chosen: they take the room left, at the best rate that fits (a code added to a set without changing the rest of it)')
p.add_argument('--sets',type=Path,help='tools/sound_sets.py file: one image SNDn.BIN per set, each with its own codes, instead of one SND.BIN with all')
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)

# Musics: code -> (period in seconds, seconds of introduction before the period, plays once).
# Periods measured on 400 s recordings (sample-exact repeat of the envelope); see analysis/avance_81.md.
MUSIC={0x0000:(2502912/48000,0,0),0x0001:(11796480/48000,0,0),0x0008:(7995648/48000,0,0),0x000d:(4078848/48000,0,0),
       0x0004:(7677696/48000,6.6,0),   # 0004 measured on a 335 s recording (analysis/avance_101.md); it was 40 s, a guess from a 45 s one
       0x0010:(0,0,1),0x0014:(0,0,1),
       # measured with tools/sound_period.py (analysis/avance_83.md)
       0x0002:(8860416/48000,2.6,0),0x0003:(4423680/48000,0,0),0x0005:(9550848/48000,4.2,0),0x0006:(2843904/48000,9.1,0),0x0009:(3210240/48000,0,0),
       0x000a:(3690240/48000,0,0),0x000b:(811776/48000,7.4,0),0x000c:(372480/48000,0,0),0x000e:(3690240/48000,3.4,0),0x000f:(6635520/48000,0,0),
       0x0011:(0,0,1),0x0012:(1383936/48000,0,0),0x0013:(0,0,1),0x0018:(3097344/48000,0,0),0x001a:(8567040/48000,0.7,0),0x001b:(9967872/48000,8.12,0),0x00a1:(2584320/48000,0,0),0x00a2:(9292032/48000,0,0),
       # musics too (another music replaces them, ff05 stops them: MAME, analysis/avance_94.md); they were looping clips until then
       0x00a0:(3964416/48000,7.2,0),0x00a4:(8157695/48000,1.7,0)}
# Looping effects: (samples at 48 kHz, blend). blend 0: an exact period. blend 1: steady noise without a
# usable period (or one too long for a slot): that stretch, its end faded into what came before its start.
LOOPS={0x0062:(30112,0),0x006c:(59489,0),0x007b:(106568,0),0x0050:(192000,1),0x0096:(192000,1)}
RATES=[5512,6615,8000,9600,11025,13230,16000,19200,22050]

def read(path):
    w=wave.open(str(path));assert w.getsampwidth()==2 and w.getnchannels()==2
    x=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').reshape(-1,2).astype(np.float64);rate=w.getframerate();w.close();return x,rate
def rate_word(hz):                         # as sat_scsp_rate_word() of the cps2saturn kit: OCT in bits 14..11, FNS in bits 9..0
    base=44100;h=hz;octave=0
    while h>=2*base and octave<7:base*=2;octave+=1
    while h<base and octave>-8:h*=2;octave-=1
    fns=(h*1024+base//2)//base-1024
    if fns>1023:fns=0;octave+=1
    return ((octave&15)<<11)|fns
def real_rate(word):
    octave=(word>>11)&15;octave-=16 if octave>7 else 0;return 44100*2.0**octave*(1+(word&1023)/1024)
def mono(x):
    l,r=x[:,0],x[:,1];power=np.sqrt(((l*l).mean()+(r*r).mean())/2);corr=(l*r).sum()/np.sqrt((l*l).sum()*(r*r).sum()+1e-9)
    m=(l+r)/2 if corr>0.3 else l.copy();now=np.sqrt((m*m).mean())
    return m*(power/now if now else 1)     # the same total power when it plays centred
def lowpass(m,rate,cut,circular=False):
    taps=511;n=np.arange(taps)-taps//2;h=np.sinc(2*cut/rate*n)*2*cut/rate*np.hamming(taps)
    if circular:
        reps=int(np.ceil(taps/len(m)))+1;return np.convolve(np.tile(m,2*reps+1),h,'same')[reps*len(m):(reps+1)*len(m)]
    return np.convolve(m,h,'same')
def resample(m,rate,new,count=None,circular=False):
    y=lowpass(m,rate,0.45*new,circular) if new<rate*0.9 else m
    count=count or int(len(m)*new/rate);at=np.arange(count)*(len(m)/count if circular else rate/new)
    i=np.floor(at).astype(int);f=at-i
    j=(i+1)%len(y) if circular else np.minimum(i+1,len(y)-1);i=np.minimum(i,len(y)-1)
    return y[i]*(1-f)+y[j]*f
def above(m,rate):                         # share of the energy above each candidate band
    s=np.abs(np.fft.rfft(m))**2;f=np.fft.rfftfreq(len(m),1/rate);total=s.sum()+1e-9
    return [float(s[f>0.45*r].sum()/total) for r in RATES]

clips={}
marks={k:d for d in a.effects for k in json.loads((d/'clips.json').read_text())['clips']}
for code_text,folder in marks.items():
    code=int(code_text.split('_')[0],16)
    if code in MUSIC or code>=0xff00 or code in LOOPS or '_' in code_text:continue
    x,rate=read(folder/'clips'/f'{code_text}.wav');assert rate==48000
    level=np.abs(x).max(1);peak=level.max();quiet=max(24,peak/200)
    loud=np.nonzero(level>quiet)[0]
    if not len(loud):continue
    begin=max(0,loud[0]-48);end=min(len(x),loud[-1]+480);m=mono(x[begin:end])*a.gain
    fade=min(240,len(m));m[-fade:]*=np.linspace(1,0,fade)
    clips[code]=dict(m=m,loop=0,latency_ms=round(begin/48,1),above=above(m,48000))
for code,(period,blend) in LOOPS.items():
    x,rate=read(next(d for d in a.loops if (d/'clips'/f'{code:04x}.wav').exists())/'clips'/f'{code:04x}.wav');assert rate==48000
    start=48000*20;whole=mono(x)*a.gain;m=whole[start:start+period].copy();assert len(m)==period,hex(code)
    if blend:fade=2400;t=np.linspace(0,1,fade);m[-fade:]=m[-fade:]*(1-t)+whole[start-fade:start]*t
    clips[code]=dict(m=m,loop=1,latency_ms=0,above=above(m,48000),period=period)

limits=[0.0005,0.001,0.002,0.003,0.004,0.005,0.006,0.0075,0.009,0.01,0.0125,0.015,0.0175,0.02,0.0225,0.025,0.03,0.04,0.06,0.08,0.12,0.16,0.2,0.25,0.3]
music=sorted(MUSIC)
def pack(codes,name=''):
    """One image of SCSP RAM with these codes (None: all). Returns the bytes and its report."""
    if codes is not None:
        missing=[f'{c:04x}' for c in sorted(codes) if c not in clips and c not in MUSIC];assert not missing,('not recorded',missing)
    order=sorted(c for c in clips if codes is None or c in codes);same={}
    # The same sound under two codes: one copy.
    for i,c in enumerate(order):
        for d in order[:i]:
            if d in same or clips[c]['loop']!=clips[d]['loop'] or abs(len(clips[c]['m'])-len(clips[d]['m']))>480:continue
            n=min(len(clips[c]['m']),len(clips[d]['m']));u=clips[c]['m'][:n];v=clips[d]['m'][:n]
            best=max(float((u[max(0,s):n+min(0,s)]*v[max(0,-s):n-max(0,s)]).sum()) for s in range(-48,49,4))/np.sqrt((u*u).sum()*(v*v).sum()+1e-9)
            if best>0.985 and abs(np.sqrt((u*u).mean())/np.sqrt((v*v).mean())-1)<0.05:same[c]=d;break
    own=[c for c in order if c not in same]
    last={int(x.split(':')[1],16) for x in a.fit_last.split(',') if x and x.split(':')[0]==name}
    def build(limit,drop=0):
        made={};total=0
        for c in own:
            k=clips[c];pick=next((i for i,share in enumerate(k['above']) if share<=limit),len(RATES)-1)
            if c in last and drop>0:pick=max(0,pick-drop)
            while pick and len(k['m'])*RATES[pick]/48000>0xffff:pick-=1      # a slot plays 65535 samples at most
            word=rate_word(RATES[pick]);hz=real_rate(word)
            if k['loop']:count=int(round(k['period']*hz/48000));y=resample(k['m'],48000,hz,count,True)
            else:y=resample(k['m'],48000,hz)
            assert len(y)<=0xffff,(hex(c),len(y))
            peak=np.abs(y).max();tl=int(np.floor(20*np.log10(32512/peak)/0.375)) if peak<32512 else 0;tl=max(0,min(tl,120))
            data=np.clip(np.round(y*10**(tl*0.375/20)/256),-128,127).astype(np.int8)
            if len(data)&1:data=np.append(data,np.int8(0) if not k['loop'] else data[0])
            made[c]=dict(word=word,hz=hz,tl=tl,data=data,samples=len(y),rate=RATES[pick]);total+=0 if c in last and drop<0 else len(data)
        return made,total
    table_bytes=0x30+16*len(order)+4*len(MUSIC);room=a.budget-((table_bytes+15)&~15)
    for limit in limits:
        made,total=build(limit,-1)
        if total<=room:break
    else:raise SystemExit(f'The effects do not fit: {total} bytes for {room}')
    if last&set(own):       # the rates of the others are settled without them; now theirs, lower until all fits
        for drop in range(len(RATES)):
            made,total=build(limit,drop)
            if total<=room:break
        else:raise SystemExit('no room left for the --fit-last codes')
    image=bytearray(a.budget);struct.pack_into('>IIH',image,0,0x0007fffc,0x00000010,0);struct.pack_into('>H',image,0x10,0x60fe)
    struct.pack_into('>4sHHHH',image,0x20,b'PSND',1,len(order),len(music),0)
    at=(table_bytes+15)&~15;where={}
    for c in own:
        where[c]=at;image[at:at+len(made[c]['data'])]=made[c]['data'].tobytes();at+=len(made[c]['data'])
    used=at;row=0x30;report={}
    for c in order:
        s=same.get(c,c);k=made[s];frames=int(np.ceil(k['samples']/k['hz']*60))+2
        struct.pack_into('>HBBHHIHH',image,row,c,k['tl'],clips[c]['loop'],k['word'],k['samples'],where[s],min(frames,0xffff),0);row+=16
        report[f'{c:04x}']=dict(rate=k['rate'],samples=k['samples'],bytes=0 if c in same else len(k['data']),tl=k['tl'],loop=clips[c]['loop'],same_as=f'{same[c]:04x}' if c in same else None,seconds=round(k['samples']/k['hz'],3),cut_before_ms=clips[c]['latency_ms'])
    for n,c in enumerate(music):struct.pack_into('>HBB',image,row,c,n+2,MUSIC[c][2]);row+=4
    rates={}
    for r in report.values():
        if not r['same_as']:rates[r['rate']]=rates.get(r['rate'],0)+1
    return bytes(image[:(used+2047)&~2047]),dict(share_allowed_above_band=limit,clips=len(order),own_clips=len(own),sample_bytes=used-((table_bytes+15)&~15),image_bytes=used,
        effect_seconds=round(sum(r['seconds'] for r in report.values() if not r['same_as']),1),clips_per_rate=dict(sorted(rates.items())),effects=report)
tracks={f'{c:04x}':dict(track=n+2,once=MUSIC[c][2]) for n,c in enumerate(music)}
summary=dict(gain=a.gain,budget=a.budget,tracks=tracks)
if a.sets:
    summary['sets']={}
    for name,codes in json.loads(a.sets.read_text()).items():
        image,report=pack({int(c,16) for c in codes},name);(out/f'SND{name}.BIN').write_bytes(image);summary['sets'][name]=report
        print('set',name,{k:v for k,v in report.items() if k!='effects'})
else:
    image,report=pack(None);(out/'SND.BIN').write_bytes(image);summary.update(report)
    print({k:v for k,v in report.items() if k!='effects'})

if a.music:
    info={k:v for d in a.music for k,v in json.loads((d/'clips.json').read_text())['clips'].items()}
    for c in music:
        x,rate=read(next(d for d in a.music if (d/'clips'/f'{c:04x}.wav').exists())/'clips'/f'{c:04x}.wav');assert rate==44100
        period,intro,once=MUSIC[c];n=int(round((period+intro)*rate)) if not once else int((info[f'{c:04x}']['sounding_seconds']+0.5)*rate)
        assert n<=len(x),(hex(c),n,len(x));y=np.clip(np.round(x[:n]*a.gain),-32768,32767).astype('<i2')
        clipped=int((np.abs(x[:n]*a.gain)>32767).sum());raw=y.tobytes();raw+=bytes(-len(raw)%2352)
        t=tracks[f'{c:04x}'];(out/f"track{t['track']:02d}.bin").write_bytes(raw)
        t.update(seconds=round(n/rate,3),sectors=len(raw)//2352,clipped_samples=clipped,peak=int(np.abs(y).max()),introduction_seconds=intro)
    print('tracks',len(music),'seconds',round(sum(t['seconds'] for t in tracks.values())),'clipped',sum(t['clipped_samples'] for t in tracks.values()))
(out/'sound.json').write_text(json.dumps(summary,indent=1))