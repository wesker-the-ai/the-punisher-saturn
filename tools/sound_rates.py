"""The clips of the effect images (SNDn.BIN) made again, each at the rate that makes the most of the memory as it is heard.

  python tools/sound_rates.py --pack DIR --out NEW_DIR --plan configs/punisher.sound_add.json --use configs/punisher.sound_use.json
                              --board sound_board.exe --program ps_q.5k --samples qsound.samples.bin --dsp dl-1425.bin
                              [--raw DIR ...] [--japanese] [--banks]

DIR: a folder of tools/sound_refit.py. From it come which codes each image has, which of them share their samples and with what
level between them, and which stretch of the board's output each clip is. What changes:
  - the filter: sound_clip.flat_table gives back the treble that the SCSP takes away when it plays a clip;
  - the channel: the board's two are not alike even in the middle, and their sum, which is what the clips were, has a hole of 15 dB
    between 5 and 8 kHz that nobody hears on the arcade. Each clip takes what comes closest to both: the left one (most), the
    right one or the sum;
  - the end: where all but 1/200 of the loudness has gone by;
  - the loops: "loops" of the plan gives the exact period of each, in samples of the board's output, and they begin in step with it;
  - the rates: tools/sound_hear.py tells what each effect loses at each rate. The bytes of an image go, step by step, where they
    take away most of (loss squared) x (weight). The weight is the square root of the seconds per minute the effect is heard, plus
    a little for all of them (--least): --use has how often each is asked for with each image in, from whole games.
--japanese: the voices 00B0..00BE of the plan and of --use stand for 0022..0030.
--banks: DIR holds the banks of the sound test, where every effect counts the same.
"""
import argparse,json,math,os,shutil,struct,sys,zlib
from multiprocessing import Pool
from pathlib import Path
import numpy as np
import sound_clip as sc
import sound_hear as hear
PART,FADE=0.005,480                        # what is left out at the end, and how long it takes to fade there (20 ms)
def options():
    p=argparse.ArgumentParser()
    for n in ('pack','out','plan','use','board','program','samples','dsp'):p.add_argument('--'+n,required=True,type=Path)
    p.add_argument('--raw',type=Path,action='append',default=[],help='folders with the output of the board already made (the first also takes the new ones)')
    p.add_argument('--gain',type=float,default=3.0);p.add_argument('--budget',type=int,default=524288);p.add_argument('--japanese',action='store_true');p.add_argument('--banks',action='store_true')
    p.add_argument('--least',type=float,default=0.3);p.add_argument('--jobs',type=int,default=10);p.add_argument('--tables',type=Path,help='write here what every effect loses at every rate');return p.parse_args()
def start(args):                           # in every process
    global a
    a=args;sc.setup(a,[d.resolve() for d in a.raw] or [(a.out/'raw').resolve()]);sc.shape=sc.flat_table
def make(old,hz):                          # the clip of a recipe's entry at another rate: (op, samples, the board's output)
    word=hear.rate_word(hz);sc.now_packet[:]=old['packet'];s=sc.render(int(old['code'],16),old['seconds']);b,n,loop=old['begin'],old['length'],old['loop'];num,den=sc.step(word)
    count=int(round(n/sc.SRC*hear.hz_of(word))) if loop else int(n/sc.SRC*hear.hz_of(word))
    op=dict(code=old['code'],packet=old['packet'],word=word,count=count,loop=loop,fade=old['fade'],begin=b,length=n,seconds=old['seconds'],mode=old['mode'])
    if not loop:op.update(num=num,den=den)
    part=s[b:b+n].astype(np.float64);mono=sc.exec_mono(s[b:b+n],old['mode']);scale=a.gain*math.sqrt((part**2).mean()/(mono.astype(np.float64)**2).mean())
    peak=float(np.abs(sc.exec_resample(mono,word,count,n if loop else num,count if loop else den,bool(loop))).max())*scale
    op['tl']=max(0,min(120,int(math.floor(20*math.log10(32512/peak)/0.375)))) if 0<peak<32512 else 0;op['mul']=int(round(scale*10**(op['tl']*0.375/20)/256*65536))
    return op,sc.exec_clip(s,op),s
def study(old):                            # the channel, and what this effect loses at each rate with the bytes it takes
    out={};best=[]
    for mode in (1,0,2):op,data,s=make(dict(old,mode=mode),hear.RATES[-1]);best.append((hear.loss(s,op,data,a.gain),len(best),mode))
    old=dict(old,mode=min(best)[2])
    for hz in hear.RATES:op,data,s=make(old,hz);out[hz]=(hear.loss(s,op,data,a.gain),len(data))
    return old['mode'],out
def rows_of(image):
    magic,version,count,musics,_=struct.unpack('>4sHHHH',image[0x20:0x2c]);assert (magic,version)==(b'PSND',1)
    return {f'{r[0]:04x}':r for r in (struct.unpack('>HBBHHIHH',image[0x30+16*i:0x40+16*i]) for i in range(count))},image[0x30+16*count:0x30+16*count+4*musics]
def climb(table,weight):                   # the rates worth taking, each with its bytes and what is lost: every step gives less per byte than the one before
    points=sorted((size,weight*lost**2,hz) for hz,(lost,size) in table.items());up=[points[0]]
    while True:
        more=[((up[-1][1]-q[1])/(q[0]-up[-1][0]),q) for q in points if q[0]>up[-1][0] and q[1]<up[-1][1]]
        if not more:return up
        up.append(max(more)[1])
def main():
    args=options();args.out.mkdir(parents=True,exist_ok=True);start(args);plan=json.loads(a.plan.read_text());use=json.loads(a.use.read_text());loops=plan.get('loops',{})
    voice=lambda k:f'{int(k,16)-0x8e:04x}' if a.japanese and 0xb0<=int(k,16)<=0xbe else k
    plays={int(n):{voice(k):v for k,v in d.items()} for n,d in use['plays'].items()};held=use['loops']
    recipe=json.loads((a.pack/'recipe.json').read_text());summary=json.loads((a.pack/'sound.json').read_text());images={int(f.stem[3:]):f.read_bytes() for f in sorted(a.pack.glob('SND*.BIN'))};old={}
    for key in sorted({c['clip'] for im in recipe['images'].values() for c in im['clips']}):
        op=dict(recipe['clips'][key]);was=old.setdefault(op['code'],op);assert (was['packet'],was['begin'])==(op['packet'],op['begin']),key
    for k,op in old.items():               # the stretch of the board's output, once for all rates
        if k in loops:                     # a whole number of turns after its beginning: it goes through its ups and downs with the arcade's
            sc.now_packet[:]=op['packet'];s=sc.render(int(k,16),26);level=np.abs(s).max(1);first=int(np.nonzero(level>max(24,level.max()/200))[0][0]);op.update(loop=1,fade=0,begin=first+loops[k]*-(-(sc.LOOP_AT-first)//loops[k]),length=loops[k],seconds=26)
        elif not op['loop']:
            sc.now_packet[:]=op['packet'];s=sc.render(int(k,16),op['seconds']);n=hear.end_of(s,op['begin'],len(s)-op['begin'],PART);op.update(length=n,fade=min(FADE,n//4))
    with Pool(a.jobs,start,(args,)) as pool:found=dict(zip(old,pool.map(study,old.values(),chunksize=2)))
    tables={k:v[1] for k,v in found.items()}
    for k,v in found.items():old[k]['mode']=v[0]
    clips={};words=set()
    for n,image in images.items():
        name=f'SND{n}.BIN';rows,music=rows_of(image);clip_at={c['dst']:recipe['clips'][c['clip']] for c in recipe['images'][name]['clips']};share={}
        for k,r in rows.items():share.setdefault(clip_at[r[5]]['code'],[]).append(k)
        first=(0x30+16*len(rows)+len(music)+15)&~15;hill={};taken={}
        for k,codes in share.items():
            row=rows[k];seconds=held.get(k,0) if row[2]&1 else row[6]/60 if row[2]&2 else old[k]['length']/sc.SRC
            heard=1.0 if a.banks else sum(plays.get(n,{}).get(x,0) for x in codes)*seconds
            hill[k]=climb(tables[k],math.sqrt(heard+a.least));taken[k]=0
        total=first+sum(h[0][0] for h in hill.values());assert total<=a.budget,f'{name}: {total-a.budget} bytes too many at the lowest rates'
        for _,k,i in sorted((((h[i][1]-h[i+1][1])/(h[i+1][0]-h[i][0]),k,i) for k,h in hill.items() for i in range(len(h)-1)),key=lambda x:(-x[0],x[1],x[2])):
            more=hill[k][i+1][0]-hill[k][i][0]
            if taken[k]==i and total+more<=a.budget:taken[k]=i+1;total+=more
        at=first;data=bytearray();entry={};list_=[];effects={};lost={}
        for k in sorted(share):
            hz=hill[k][taken[k]][2];op,b,_=make(old[k],hz);key=f"{k}-{op['word']:04x}-{op['count']}"+('t' if rows[k][2]&2 else '');assert clips.setdefault(key,op)==op;lost[k]=tables[k][hz][0]
            time=rows[k][6] if op['loop'] else min(0xffff,int(math.ceil(op['count']/hear.hz_of(op['word'])*60+2)))
            for x in share[k]:
                tl=op['tl']+rows[x][1]-rows[k][1];assert 0<=tl<=255,(name,x,tl);entry[x]=(tl,rows[k][2],op['word'],op['count'],at,time)
                effects[x]=dict(rate=hz,samples=op['count'],bytes=len(b) if x==k else 0,tl=tl,loop=rows[k][2],same_as=None if x==k else k,seconds=round(time/60 if rows[k][2]&2 else op['length']/sc.SRC,3),loss=round(lost[k],3))
            list_.append(dict(dst=at,bytes=len(b),clip=key));data+=b;at+=len(b)
        assert at==total<=a.budget;new=bytearray(image[:0x30])
        for k in sorted(rows):new+=struct.pack('>HBBHHIHH',int(k,16),*entry[k],0)
        new+=music;new+=bytes(first-len(new));new+=data;new+=bytes(-len(new)%2048);new=bytes(new);(a.out/name).write_bytes(new)
        recipe['images'][name]=dict(size=len(new),crc32=f'{zlib.crc32(new)&0xffffffff:08x}',clips=list_);per={}
        for x in effects.values():
            if not x['same_as']:per[str(x['rate'])]=per.get(str(x['rate']),0)+1
        s=summary['sets'][str(n)]=dict(clips=len(rows),own_clips=len(share),sample_bytes=at-first,image_bytes=at,effect_seconds=round(sum(x['seconds'] for x in effects.values() if not x['same_as']),1),loss=round(float(np.mean(list(lost.values()))),3),
                                       clips_per_rate=dict(sorted(per.items(),key=lambda x:int(x[0]))),effects=dict(sorted(effects.items())))
        print(f"{name}: {len(rows)} effects, {len(share)} clips, {at} bytes ({a.budget-at} free); loss {s['loss']:.3f}, most in",' '.join(f'{k} {lost[k]:.2f}' for k in sorted(lost,key=lambda k:-lost[k])[:4]),'; clips per rate',s['clips_per_rate'])
    recipe['clips']=clips;order=sorted({hear.rate_word(hz) for hz in hear.RATES});recipe['filters']=[f'{w:04x}' for w in order];(a.out/'filters.bin').write_bytes(b''.join(sc.flat_table(w).astype('>i2').tobytes() for w in order))
    summary['made_by']='tools/sound_rates.py';(a.out/'recipe.json').write_text(json.dumps(recipe,separators=(',',':')));(a.out/'sound.json').write_text(json.dumps(summary,indent=1))
    for f in a.pack.iterdir():
        t=a.out/f.name
        if not f.is_file() or f.name in ('recipe.json','sound.json','filters.bin') or f.name.startswith('SND'):continue
        if t.exists():t.unlink()
        if f.name.startswith('track'):os.link(f,t)
        else:shutil.copyfile(f,t)
    print('clips',len(clips),'filters',len(order),'channel: left %d, right %d, sum %d'%tuple(sum(op['mode']==m for op in old.values()) for m in (1,2,0)))
    if a.tables:a.tables.write_text(json.dumps({k:dict(mode=old[k]['mode'],seconds=round(old[k]['length']/sc.SRC,3),loss={h:round(v[0],3) for h,v in tables[k].items()}) for k in sorted(old)},indent=0))
if __name__=='__main__':main()
