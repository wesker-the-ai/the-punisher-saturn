"""Check SND.BIN (tools/sound_pack.py) against the MAME recordings it came from.

  python tools/sound_pack_check.py --pack DIR --effects PASS_DIR --loops PASS_DIR [--image SNDn.BIN] [--out report.json]   (folders may repeat)

Each clip is rebuilt as the SCSP will play it (8-bit samples, its level, its
rate), brought back to 48 kHz and compared with the recording (mono, same
gain): correlation at the best alignment and difference of level in dB.
Also checks the tables: sorted codes, clips inside the image, sizes.
"""
import argparse,json,struct,wave
from pathlib import Path
import numpy as np
p=argparse.ArgumentParser()
p.add_argument('--pack',required=True,type=Path);p.add_argument('--effects',required=True,type=Path,action='append');p.add_argument('--loops',required=True,type=Path,action='append');p.add_argument('--out',type=Path);p.add_argument('--image',default='SND.BIN',help='SND.BIN, or SNDn.BIN of a pack of sets')
def find(folders,code):return next(d for d in folders if (d/'clips'/f'{code:04x}.wav').exists())/'clips'/f'{code:04x}.wav'
a=p.parse_args();image=(a.pack/a.image).read_bytes();info=json.loads((a.pack/'sound.json').read_text());gain=info['gain']
assert image[0x20:0x24]==b'PSND' and struct.unpack_from('>IIH',image,0)==(0x0007fffc,0x10,0) and image[0x10:0x12]==b'\x60\xfe'
version,clips,musics=struct.unpack_from('>HHH',image,0x24);assert version==1
def read(path):
    w=wave.open(str(path));x=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').reshape(-1,2).astype(np.float64);w.close();return x
def mono(x):
    l,r=x[:,0],x[:,1];power=np.sqrt(((l*l).mean()+(r*r).mean())/2);corr=(l*r).sum()/np.sqrt((l*l).sum()*(r*r).sum()+1e-9)
    m=(l+r)/2 if corr>0.3 else l.copy();now=np.sqrt((m*m).mean());return m*(power/now if now else 1)
rows=[];last=-1;worst=dict(correlation=1,level_db=0)
for n in range(clips):
    code,tl,loop,word,samples,start,frames,_=struct.unpack_from('>HBBHHIHH',image,0x30+16*n)
    assert code>last and start>=0x30+16*clips+4*musics and start+samples<=len(image) and not start&1,hex(code);last=code
    octave=(word>>11)&15;octave-=16 if octave>7 else 0;hz=44100*2.0**octave*(1+(word&1023)/1024)
    y=np.frombuffer(image[start:start+samples],dtype=np.int8).astype(np.float64)*256*10**(-tl*0.375/20)
    back=np.interp(np.arange(int(samples*48000/hz))*hz/48000,np.arange(samples),y)
    if loop:x=read(find(a.loops,code));ref=mono(x[48000*20:48000*24])*gain;back=np.tile(back,8)[:len(ref)]
    else:
        x=read(find(a.effects,code));ref=mono(x)*gain
    if len(ref)<len(back):ref=np.append(ref,np.zeros(len(back)-len(ref)))
    size=1<<int(np.ceil(np.log2(len(ref)+len(back))));c=np.fft.irfft(np.fft.rfft(ref,size)*np.conj(np.fft.rfft(back,size)),size)[:len(ref)-len(back)+1]
    k=int(np.argmax(c));seg=ref[k:k+len(back)];other=back
    corr=float((seg*other).sum()/np.sqrt((seg*seg).sum()*(other*other).sum()+1e-9));level=float(20*np.log10(np.sqrt((other*other).mean())/np.sqrt((seg*seg).mean())))
    rows.append(dict(code=f'{code:04x}',rate=round(hz),samples=samples,tl=tl,loop=loop,frames=frames,correlation=round(corr,4),level_db=round(level,2)))
    if corr<worst['correlation']:worst['correlation']=round(corr,4);worst['code']=f'{code:04x}'
    if abs(level)>abs(worst['level_db']):worst['level_db']=round(level,2);worst['level_code']=f'{code:04x}'
last=-1
for n in range(musics):
    code,track,once=struct.unpack_from('>HBB',image,0x30+16*clips+4*n);assert code>last and track==n+2;last=code
result=dict(clips=clips,musics=musics,image_bytes=len(image),worst=worst,below_0_95=[r['code'] for r in rows if r['correlation']<0.95],level_off_1_db=[r['code'] for r in rows if abs(r['level_db'])>1],rows=rows)
if a.out:a.out.write_text(json.dumps(result,indent=1))
print(json.dumps({k:v for k,v in result.items() if k!='rows'},indent=1))
for r in sorted(rows,key=lambda r:r['correlation'])[:8]:print(r)
