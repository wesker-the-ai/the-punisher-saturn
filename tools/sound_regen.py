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
import argparse,json,math,struct,zlib
from pathlib import Path
import numpy as np
from sound_clip import *
from sound_clip import now_packet,filters
p=argparse.ArgumentParser()
p.add_argument('--pack',required=True,type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--codes',required=True,type=Path,action='append')
p.add_argument('--board',required=True,type=Path);p.add_argument('--program',required=True,type=Path);p.add_argument('--samples',required=True,type=Path);p.add_argument('--dsp',required=True,type=Path)
p.add_argument('--list',type=Path,action='append',default=[]);p.add_argument('--raw',type=Path);p.add_argument('--gain',type=float,default=3.0);p.add_argument('--prefix',default='SND')
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True);setup(a,[(a.raw or out/'raw').resolve()])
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
