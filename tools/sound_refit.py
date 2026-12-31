"""Put more effects into the effect images of the disc (SNDn.BIN), making room where it is not heard.

  python tools/sound_refit.py --pack DIR --out NEW_DIR --plan configs/punisher.sound_add.json --board sound_board.exe
                              --program ps_q.5k --samples qsound.samples.bin --dsp dl-1425.bin [--codes codes.json ...]
                              [--raw DIR ...] [--japanese] [--banks PACK]

DIR: a folder of tools/sound_regen.py (SNDn.BIN, recipe.json, filters.bin, sound.json) and tools/sound_tracks.py. The plan:
  "sets"   which images get which codes: {"1-6": ["00b0", ...], "3": [...]}
  "same"   codes that are one sound under several numbers (the game alternates them, or goes by the player; measured with
           tools/sound_same.py): [["0060", "0114"], ...]. An image keeps the samples of a group once, each code with its own
           level, and has all of the codes as soon as it has one
  "tones"  steady tones, kept as a short loop that is stopped after its time: {"0087": {"begin": .., "length": .., "seconds": ..,
           "rate": ..}} (begin and length in samples of the board's output: a stretch that closes on itself)
  "fill"   images where the bytes that are left at the end go back to the sounds that went down, the one that loses most first: [0]
A sound that is there keeps its samples, of the several copies of one the best. A new one takes the lowest rate that loses no more
than a limit of what 22050 Hz keeps of its energy. If all that does not fit, those whose rate is above what the limit asks for go
down to that, one after another, the one that gives most bytes for what it loses first, until it does. The limit is the smallest
with which the image fits, one for each image.
--japanese: the voices 00B0..00BE of the plan stand for 0022..0030.
--banks PACK: DIR holds the banks of the sound test, each a stretch of the codes: instead of "sets", they get the codes that the
images of PACK have and they do not (and no other of a group).
"""
import argparse,json,os,shutil,struct,zlib
from pathlib import Path
import numpy as np
import sound_clip as sc
p=argparse.ArgumentParser()
for n in ('pack','out','plan','board','program','samples','dsp'):p.add_argument('--'+n,required=True,type=Path)
p.add_argument('--raw',type=Path,action='append',default=[],help='folders with the output of the board already made (the first also takes the new ones)')
p.add_argument('--codes',type=Path,action='append',default=[],help='tools/sound_codes.py --out: the bytes the game sends with each code, for those that are in no image yet')
p.add_argument('--gain',type=float,default=3.0);p.add_argument('--budget',type=int,default=524288);p.add_argument('--japanese',action='store_true');p.add_argument('--banks',type=Path)
p.add_argument('--most',type=float,default=0.05,help='largest limit accepted')
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True);sc.setup(a,[d.resolve() for d in a.raw] or [(a.out/'raw').resolve()])
RATES=[5512,6615,8000,9600,11025,13230,16000,19200,22050]
def rate_word(hz):                         # as tools/sound_pack.py
    base=44100;h=hz;octave=0
    while h>=2*base and octave<7:base*=2;octave+=1
    while h<base and octave>-8:h*=2;octave-=1
    fns=(h*1024+base//2)//base-1024
    if fns>1023:fns=0;octave+=1
    return ((octave&15)<<11)|fns
WORD={hz:rate_word(hz) for hz in RATES}
def real_rate(word):o,f=sc.real_rate(word);return 44100*2.0**o*(1+f/1024)
assert all(abs(real_rate(w)/hz-1)<0.001 for hz,w in WORD.items())
even=lambda n:(n+1)&~1
def table_of(image):
    magic,version,count,musics,_=struct.unpack('>4sHHHH',image[0x20:0x2c]);assert (magic,version)==(b'PSND',1)
    rows={f'{r[0]:04x}':r for r in (struct.unpack('>HBBHHIHH',image[0x30+16*i:0x40+16*i]) for i in range(count))}
    return rows,image[0x30+16*count:0x30+16*count+4*musics]
plan=json.loads(a.plan.read_text());voice=lambda k:f'{int(k,16)-0x8e:04x}' if a.japanese and 0xb0<=int(k,16)<=0xbe else k
tones={voice(k):v for k,v in plan.get('tones',{}).items()};group={}
for g in plan['same']:
    for k in g:group[voice(k)]=sorted(voice(x) for x in g)
recipe=json.loads((a.pack/'recipe.json').read_text());summary=json.loads((a.pack/'sound.json').read_text());known={}
for key,op in recipe['clips'].items():known.setdefault(op['code'],op)
images={int(f.stem[3:]):f.read_bytes() for f in sorted(a.pack.glob('SND*.BIN'))};wanted={n:set() for n in images}
if a.banks:
    place=lambda k:int(k,16)+(0x8e if a.japanese and 0x22<=int(k,16)<=0x30 else 0)     # the Japanese voices are where the others are in the other banks
    first_of={n:min(map(place,table_of(b)[0])) for n,b in images.items()};have=set().union(*(table_of(b)[0] for b in images.values()))
    for f in a.banks.glob('SND*.BIN'):
        for k in set(table_of(f.read_bytes())[0])-have:wanted[max((n for n in images if first_of[n]<=place(k)),default=min(images))].add(k)
else:
    for n,codes in plan['sets'].items():
        lo,hi=(n.split('-')*2)[:2]
        for s in range(int(lo),int(hi)+1):wanted[s].update(voice(c) for c in codes)
seen={}
for f in a.codes:
    for k,v in json.loads(f.read_text()).items():b=v['rest'];seen.setdefault(k,[b[0],b[1],b[2],sc.PAN,*b[3:8]])
def packet_of(code):return known[code]['packet'] if code in known else seen.get(code,[0,0,0,sc.PAN,0,0,0,0,0])   # never seen: the plain one its routine sends
kept={}
def source(code):                          # (the board's output, where the clip begins, its length)
    if code not in kept:
        sc.now_packet[:]=packet_of(code);op=known.get(code);s=sc.render(int(code,16),op['seconds'] if op and code not in tones else 9)
        if code in tones:b,n=tones[code]['begin'],tones[code]['length']
        elif op:b,n=op['begin'],op['length']
        else:
            level=np.abs(s).max(1);loud=np.nonzero(level>max(24,level.max()/200))[0];b=max(0,int(loud[0])-24);n=int(loud[-1])-b
        kept[code]=s,b,n
    return kept[code]
def seconds(code):return source(code)[2]/sc.SRC
def power(code):s,b,n=source(code);return float(np.sqrt((s[b:b+n].astype(np.float64)**2).mean()))
def level_steps(code,of):                  # what the level register of a code adds to that of another whose samples it plays, 0.375 dB each
    return int(round(20*np.log10(power(of)/power(code))/0.375)) if code!=of else 0
heard={}
def loss(code):                            # what each rate loses of the energy 22050 Hz keeps
    if code not in heard:
        s,b,n=source(code);m=(s[b:b+n,0]+s[b:b+n,1]).astype(np.float64);f=np.abs(np.fft.rfft(m*np.hanning(n)))**2;w=np.fft.rfftfreq(n,1/sc.SRC);top=f[w<=0.45*22050].sum()
        heard[code]={hz:float(f[(w>0.45*hz)&(w<=0.45*22050)].sum()/top) for hz in RATES}
    return heard[code]
def rate_for(code,limit):return tones[code]['rate'] if code in tones else next(hz for hz in RATES if loss(code)[hz]<=limit)
def bytes_at(code,hz):return even(int(round(seconds(code)*real_rate(WORD[hz]))) if code in tones else int(seconds(code)*real_rate(WORD[hz])))
made={}
def make(code,hz):                         # (key in the recipe, op, samples)
    if (code,hz) not in made:
        word=WORD[hz];sc.now_packet[:]=packet_of(code)
        if code in tones:
            s,b,n=source(code);count=int(round(seconds(code)*real_rate(word)));op=dict(code=code,packet=list(sc.now_packet),word=word,count=count,loop=1,fade=0,begin=b,length=n,seconds=9,mode=0)
            m=(s[b:b+n,0]+s[b:b+n,1]).astype(np.float64);scale=a.gain*power(code)/float(np.sqrt((m*m).mean()));peak=float(np.abs(sc.exec_resample(sc.exec_mono(s[b:b+n],0),word,count,n,count,True)).max())*scale
            op['tl']=max(0,min(120,int(np.floor(20*np.log10(32512/peak)/0.375))));op['mul']=int(round(scale*10**(op['tl']*0.375/20)/256*65536))
        else:op,s=sc.decide(int(code,16),word,int(seconds(code)*real_rate(word)),0)
        made[code,hz]=(f"{code}-{word:04x}-{op['count']}"+('t' if code in tones else ''),op,sc.exec_clip(s,op))
    return made[code,hz]
def loudness(image,r):                     # of a clip as the Saturn plays it
    return 20*np.log10(np.sqrt((np.frombuffer(image[r[5]:r[5]+r[4]],dtype=np.int8).astype(np.float64)**2).mean()))-0.375*r[1]
clips_of=dict(recipe['clips']);worst=0
for n,old in images.items():
    name=f'SND{n}.BIN';rows,music=table_of(old);clip_at={c['dst']:c for c in recipe['images'][name]['clips']};codes=set(rows)|wanted[n]
    if not wanted[n]:(a.out/name).write_bytes(old);continue
    if not a.banks:
        for k in list(codes):codes.update(group.get(k,()))
    groups={}
    for k in codes:groups.setdefault(min([x for x in group.get(k,()) if x in codes] or [k]),[]).append(k)
    for k in rows:                         # codes that shared their samples before and are in no group
        first=min(c for c in rows if rows[c][5]==rows[k][5])
        if first!=k and k in groups and first not in groups[k]:groups[next(g for g,l in groups.items() if first in l)]+=groups.pop(k)
    # The copy that stays: the one at the highest rate.
    best={g:max((k for k in l if k in rows and k not in tones),key=lambda k:(real_rate(rows[k][3]),-int(k,16)),default=None) for g,l in groups.items()}
    first=(0x30+16*len(codes)+len(music)+15)&~15
    def choose(limit):                     # (bytes of the image, rate of each clip that is made; None: it stays)
        total=first;pick={};lower=[]
        for g,k in best.items():
            if k:
                pick[g]=None;size=clip_at[rows[k][5]]['bytes'];total+=size
                if rows[k][2]:continue     # a loop
                hz=rate_for(k,limit);less=size-bytes_at(k,hz)
                if hz<real_rate(rows[k][3])*0.995 and less>0:lower.append((loss(k)[hz]/less,g,hz,less))
            else:pick[g]=rate_for(g,limit);total+=bytes_at(g,pick[g])
        for _,g,hz,less in sorted(lower):
            if total<=a.budget:break
            pick[g]=hz;total-=less
        return total,pick
    limit=next((l/2000 for l in range(10,int(a.most*2000)+1) if choose(l/2000)[0]<=a.budget),None);assert limit is not None,f'{name}: does not fit, {choose(a.most)[0]-a.budget} bytes too many'
    total,pick=choose(limit)
    if n in plan.get('fill',[]) and not a.banks:
        for g in sorted((g for g,k in best.items() if k and pick[g]),key=lambda g:(-loss(best[g])[pick[g]],g)):
            k=best[g];whole=clip_at[rows[k][5]]['bytes'];room=a.budget-total+bytes_at(k,pick[g]);total-=bytes_at(k,pick[g])
            pick[g]=None if whole<=room else max(hz for hz in RATES if bytes_at(k,hz)<=min(room,whole))
            total+=whole if pick[g] is None else bytes_at(k,pick[g])
    at=first;data=bytearray();entry={};clips=[];moved=[];once=0;effects={}
    for g in sorted(groups):
        k=best[g] or g;once+=len({rows[x][5] for x in groups[g] if x in rows})-1 if best[g] else 0
        if pick[g] is None:r=rows[k];c=clip_at[r[5]];b=old[r[5]:r[5]+c['bytes']];key=c['clip'];play=r
        else:
            key,op,b=make(k,pick[g]);clips_of[key]=op;time=tones[k]['seconds']*60 if k in tones else op['count']/real_rate(op['word'])*60+2
            play=(0,op['tl'],2 if k in tones else 0,op['word'],op['count'],0,min(0xffff,int(np.ceil(time))),0)
            if best[g]:moved.append((k,int(round(real_rate(rows[k][3]))),pick[g],clip_at[rows[k][5]]['bytes']-len(b),round(100*loss(k)[pick[g]],2)))
        for x in groups[g]:
            level=play[1]+(level_steps(x,k) if x in group else 0);assert 0<=level<=255,(name,x,level);entry[x]=(level,*play[2:5],at,play[6])
            effects[x]=dict(rate=min(RATES,key=lambda hz:abs(hz-real_rate(play[3]))),samples=play[4],bytes=len(b) if x==min(groups[g]) else 0,tl=level,loop=play[2],same_as=None if x==min(groups[g]) else min(groups[g]),
                            seconds=round(tones[k]['seconds'] if k in tones else play[4]/real_rate(play[3]),3))
        clips.append(dict(dst=at,bytes=len(b),clip=key));data+=b+bytes(len(b)&1);at+=even(len(b))
    assert at<=a.budget
    image=bytearray(old[:0x30]);struct.pack_into('>H',image,0x26,len(codes))
    for k in sorted(codes):image+=struct.pack('>HBBHHIHH',int(k,16),*entry[k],0)
    image+=music;image+=bytes(first-len(image));image+=data;image+=bytes(-len(image)%2048);image=bytes(image);(a.out/name).write_bytes(image)
    recipe['images'][name]=dict(size=len(image),crc32=f'{zlib.crc32(image)&0xffffffff:08x}',clips=clips)
    after,_=table_of(image);change={k:loudness(image,after[k])-loudness(old,rows[k]) for k in rows if not rows[k][2]};k=max(change,key=lambda k:abs(change[k]));worst=max(worst,abs(change[k]));per={}
    for x in effects.values():
        if not x['same_as']:per[str(x['rate'])]=per.get(str(x['rate']),0)+1
    summary['sets'][str(n)]=dict(clips=len(codes),own_clips=len(groups),sample_bytes=at-first,image_bytes=at,effect_seconds=round(sum(x['seconds'] for x in effects.values() if not x['same_as']),1),loss_allowed=limit,
                                 clips_per_rate=dict(sorted(per.items(),key=lambda x:int(x[0]))),effects=dict(sorted(effects.items())))
    print(f'{name}: {len(rows)} -> {len(codes)} effects, {at} bytes ({a.budget-at} free), {once} copies less, limit {limit*100:.2f} %, {len(moved)} clips at a lower rate; loudness changes most in {k}: {change[k]:+.2f} dB')
    print('   new:',' '.join(f"{k}@{effects[k]['rate']}" if not effects[k]['same_as'] else f"{k}={effects[k]['same_as']}" for k in sorted(codes-set(rows))))
    print('   lower:',' '.join(f'{k}:{was}>{hz}({l}%)' for k,was,hz,_,l in sorted(moved,key=lambda x:-x[3])))
used={c['clip'] for im in recipe['images'].values() for c in im['clips']};recipe['clips']={k:v for k,v in clips_of.items() if k in used}
words=sorted({op['word'] for op in recipe['clips'].values()});recipe['filters']=[f'{w:04x}' for w in words];(a.out/'filters.bin').write_bytes(b''.join(sc.table(w).astype('>i2').tobytes() for w in words))
(a.out/'recipe.json').write_text(json.dumps(recipe,separators=(',',':')));(a.out/'sound.json').write_text(json.dumps(summary,indent=1))
for f in a.pack.iterdir():
    t=a.out/f.name
    if not f.is_file() or f.name in ('recipe.json','sound.json','filters.bin') or f.name.startswith('SND'):continue
    if t.exists():t.unlink()
    if f.name.startswith('track'):os.link(f,t)
    else:shutil.copyfile(f,t)
print('clips',len(recipe['clips']),'filters',len(words),f'loudness of what was there within {worst:.2f} dB')
