"""The effect images of the disc (SNDn.BIN) made again from our own sound board (tools/host/sound_board.c) with
integer arithmetic only, so that the web patcher can make the same bytes from the user's ROMs.

  python tools/sound_regen.py --pack OLD_DIR --out NEW_DIR --codes codes.json [--codes more.json] --board sound_board.exe
                              --program ps_q.5k --samples qsound.samples.bin --dsp dl-1425.bin [--raw CACHE_DIR]

OLD_DIR: a folder of tools/sound_pack.py (SNDn.BIN made from MAME recordings, and sound.json). The layout of each
image stays as it is (which codes, the rate and the number of samples of each clip, where it is, which share
samples); only the samples and their level (TL) are made again. What is decided here once, with floating point, goes
into NEW_DIR/recipe.json (where each clip begins in the board's output, how its channels are mixed, its gain); what
makes the samples from that uses whole numbers only (exec_clip below, numpy int64) and is what the patcher repeats.
NEW_DIR/filters.bin: the resampling tables (ours; they travel in the patch).

Board output: 16-bit stereo at 60 MHz / 2496 = 312500/13 Hz, from the moment the packet is sent, 2 s after reset.
"""
import argparse,json,math,struct,subprocess,zlib
from pathlib import Path
import numpy as np
p=argparse.ArgumentParser()
p.add_argument('--pack',required=True,type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--codes',required=True,type=Path,action='append')
p.add_argument('--board',required=True,type=Path);p.add_argument('--program',required=True,type=Path);p.add_argument('--samples',required=True,type=Path);p.add_argument('--dsp',required=True,type=Path)
p.add_argument('--list',type=Path,action='append',default=[]);p.add_argument('--raw',type=Path);p.add_argument('--gain',type=float,default=3.0);p.add_argument('--prefix',default='SND')
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True);raw_dir=(a.raw or out/'raw').resolve();raw_dir.mkdir(parents=True,exist_ok=True)
SRC_N,SRC_D=312500,13                     # the board's sample rate, as a fraction
SRC=SRC_N/SRC_D;BOOT='2';PAN=0x10
PH,TAPS,QB=64,48,14                       # filter: phases, taps, bits of its coefficients
LOOPS={0x0062:(30112,0),0x006c:(59489,0),0x007b:(106568,0),0x0050:(192000,1),0x0096:(192000,1)}   # as tools/sound_pack.py: samples at 48 kHz, blend
LOOP_AT=int(round(20*SRC))                # where a loop is taken from: 20 s after the send
codes={}                                   # code -> the packets it was seen with (the bytes the game sent most often with it, per list)
for f in a.codes:
    for k,v in json.loads(f.read_text()).items():
        r=v['rest'];b=[r[0],r[1],r[2],PAN,r[3],r[4],r[5],r[6],r[7]]
        if b not in codes.setdefault(k,[]):codes[k].append(b)
for f in a.list:                         # lines of tools/sound_render.py: code, frames, bytes 3 4 6 7 8 9 10 11 12 (hex)
    for line in f.read_text().split('\n'):
        w=line.split()
        if len(w)>=11:
            b=[int(x,16) for x in w[2:11]];k=w[0].lstrip('+').lower()
            if b not in codes.setdefault(k,[]):codes[k].append(b)
now_packet=[]
def packet(code):return now_packet
def render(code,seconds):
    f=raw_dir/(f'{code:04x}-{seconds}-'+''.join(f'{b:02x}' for b in packet(code))+'.raw')
    if not f.exists():
        subprocess.run([str(a.board),'--program',str(a.program),'--samples',str(a.samples),'--dsp',str(a.dsp),'--code',f'{code:04x}','--seconds',str(seconds),'--boot',BOOT,
                        '--bytes',' '.join(f'{b:x}' for b in packet(code)),'--raw',str(f)],check=True,stdout=subprocess.DEVNULL)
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

# ---- what the patcher repeats: whole numbers only (// is the floor) ----
def exec_mono(s,mode):return s[:,0]+s[:,1] if mode==0 else s[:,0].copy()
def exec_resample(m,word,count,num,den,circular):
    h=table(word);k=np.arange(count,dtype=np.int64);pos=k*num;i0=pos//den;ph=(pos-i0*den)*PH//den;acc=np.zeros(count,dtype=np.int64);n=len(m)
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

summary=json.loads((a.pack/'sound.json').read_text());recipe=dict(source_rate=[SRC_N,SRC_D],boot_seconds=float(BOOT),phases=PH,taps=TAPS,bits=QB,images={})
made={}                                    # (code, word, count, loop) -> (op, bytes): the same clip in several images is made once
worst=[]
for path in sorted(a.pack.glob(a.prefix+'*.BIN')):
    old=path.read_bytes();image=bytearray(old);magic,version,count,musics,_=struct.unpack('>4sHHHH',old[0x20:0x2c]);assert magic==b'PSND'
    rows=[struct.unpack('>HBBHHIHH',old[0x30+16*i:0x40+16*i]) for i in range(count)];ops=[];owner={}
    for i,(code,tl,loop,word,samples,where,frames,_) in enumerate(rows):
        if where not in owner:owner[where]=i
    for where,i in sorted(owner.items()):
        code,tl,loop,word,samples,_,frames,_=rows[i];key=(code,word,samples,loop)
        if key not in made:
            # The packet: of those the code was seen with, the one that gives the clip of the disc that was tested.
            tried=[]
            for cand in codes[f'{code:04x}']:
                now_packet[:]=cand;op,s=decide(code,word,samples,loop);data=exec_clip(s,op)
                was=np.frombuffer(old[where:where+len(data)],dtype=np.int8).astype(np.float64)*10**(-tl*0.375/20);now=np.frombuffer(data,dtype=np.int8).astype(np.float64)*10**(-op['tl']*0.375/20);best=(0,0)
                if not loop:
                    for sh in range(-200,201,1):
                        u=was[max(0,sh):len(was)+min(0,sh)];v=now[max(0,-sh):len(now)-max(0,sh)];k=min(len(u),len(v))
                        if k<8:continue
                        r=float((u[:k]*v[:k]).sum()/math.sqrt((u[:k]**2).sum()*(v[:k]**2).sum()+1e-9))
                        if r>best[0]:best=(r,sh)
                lvl=math.sqrt((now**2).mean()+1e-9)/math.sqrt((was**2).mean()+1e-9)
                op['check']=dict(alike=round(best[0],4),shift=best[1],level=round(lvl,3),old_tl=tl,packets_tried=len(codes[f'{code:04x}']))
                tried.append((best[0]-abs(math.log(lvl)),op,data,best,lvl))
            tried.sort(key=lambda x:-x[0]);_,op,data,best,lvl=tried[0];made[key]=(op,data)
            worst.append((best[0] if not loop else 2,f'{code:04x}',best[1],round(lvl,3),tl,op['tl'],len(tried)))
        op,data=made[key];assert where+len(data)<=len(image);image[where:where+len(data)]=data
        ops.append(dict(dst=where,bytes=len(data),clip=f'{code:04x}-{word:04x}-{samples}'))
        for j,row in enumerate(rows):
            if row[5]==where:struct.pack_into('>B',image,0x30+16*j+2,op['tl'])
    (out/path.name).write_bytes(image);recipe['images'][path.name]=dict(size=len(image),crc32=f'{zlib.crc32(bytes(image))&0xffffffff:08x}',clips=ops)
    print(path.name,'clips',len(ops),'bytes',sum(o['bytes'] for o in ops))
recipe['clips']={f"{k[0]:04x}-{k[1]:04x}-{k[2]}":v[0] for k,v in made.items()}
order=sorted(filters);recipe['filters']=[f'{w:04x}' for w in order]
(out/'filters.bin').write_bytes(b''.join(filters[w].astype('>i2').tobytes() for w in order))
(out/'recipe.json').write_text(json.dumps(recipe,separators=(',',':')))
for f in a.pack.iterdir():
    if f.is_file() and not f.name.startswith(a.prefix) and not f.name.startswith('track') and f.name!='sound.json':(out/f.name).write_bytes(f.read_bytes())
for name,rep in summary.get('sets',{}).items():
    for c,e in rep['effects'].items():
        for k,v in made.items():
            if f'{k[0]:04x}'==c and not e['same_as']:e['tl']=v[0]['tl']
summary['made_by']='tools/sound_regen.py';(out/'sound.json').write_text(json.dumps(summary,indent=1))
worst.sort();print('clips made',len(made),'filters',len(order));print('least alike to the old ones:',worst[:12])
lv=[w[3] for w in worst];print('level new/old: min %.3f median %.3f max %.3f'%(min(lv),sorted(lv)[len(lv)//2],max(lv)))
