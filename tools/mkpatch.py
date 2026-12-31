"""Makes the patch the web patcher (tools/web/punpatch.js) applies to the user's own ROM sets.

  python tools/mkpatch.py --cue BUILD.cue --roms DIR --sound PACK --sound-ja PACK --sound-test PACK --sound-test-ja PACK
                          --track-filter filter-44100.bin --out FILE.patch [--title "The Punisher (v1.0)"]

BUILD.cue: the disc of tools/build_boot.py, built with those sound packs (tools/sound_regen.py, tools/sound_tracks.py).
DIR: where punisher.zip, qsound_hle.zip and the regional sets are (to find the ROMs by CRC-32 and to work out what the
patcher must give for every choice of regional sets).

The patch holds nothing of the ROMs. It is: "PUNP", the manifest's length (4 bytes, low first), the manifest (JSON),
then, raw DEFLATE and sealed, the skeleton and a few tables of ours one after another:
  skeleton     the Saturn data track (2048 bytes a sector) with every byte that comes from the ROMs at zero: ROM.BIN,
               the blocks of GFX.BIN, the clips of the effect images, REGION.BIN
  gfx_tokens   how each block of GFX.BIN is coded (literal runs and matches, without the literals)
  clip_filters, track_filter   our resampling tables
The patcher makes the missing bytes again from the ROMs (whole numbers only), writes Track 01 as MODE1/2352 and the
music tracks with their pregap (tools/release_disc.py), and checks the CRC-32 of every file.

Sealed: the compressed part is XORed with SHA-256 in counter mode, its key the SHA-256 of a label, the salt in the
manifest and the World set's whole 68000 program (1.5 MB), which the patcher has from the user's own ROMs. Without that
set the patch is of no use to anybody, not even to look at the port's program. (With it, it opens: it is no secret.)

Before writing, this tool fills the skeleton itself from DIR, the way the patcher does, and compares with the disc.
"""
import argparse,hashlib,json,re,struct,zipfile,zlib,sys
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--cue',required=True,type=Path);p.add_argument('--roms',required=True,type=Path);p.add_argument('--out',required=True,type=Path)
p.add_argument('--sound',required=True,type=Path);p.add_argument('--sound-ja',required=True,type=Path);p.add_argument('--sound-test',required=True,type=Path);p.add_argument('--sound-test-ja',required=True,type=Path)
p.add_argument('--track-filter',required=True,type=Path);p.add_argument('--title',default='The Punisher (v1.0)')
a=p.parse_args()
crc=lambda d:'%08x'%(zlib.crc32(d)&0xffffffff)
# ---- the ROMs: found by CRC-32 in any zip of DIR, whatever their names (they change between sets) ----
ROMS=dict(
 world=[('pse_26.11e','389a99d2'),('pse_30.11f','68fb06ac'),('pse_27.12e','3eb181c3'),('pse_31.12f','37108e7b'),('pse_24.9e','0f434414'),('pse_28.9f','b732345d'),('pse_25.10e','b77102e2'),('pse_29.10f','ec037bce')],
 common=[('ps_21.6f','8affa5a9')],
 gfx=[('ps-1m.3a','77b7ccab'),('ps-3m.5a','0122720b'),('ps-2m.4a','64fa58d4'),('ps-4m.6a','60da42c8'),('ps-5m.7a','c54ea839'),('ps-7m.9a','04c5acbd'),('ps-6m.8a','a544f4cc'),('ps-8m.10a','8f02f436')],
 z80=[('ps_q.5k','49ff4446')],samples=[('ps-q1.1k','31fd8726'),('ps-q2.2k','980a9eef'),('ps-q3.3k','0dd44491'),('ps-q4.4k','bed42f03')],dsp=[('dl-1425.bin','d6cf5ef5')],
 usa=[('psu_26.11e','9236d121'),('psu_30.11f','8320e501'),('psu_27.12e','61c960a1'),('psu_31.12f','78d4c298'),('psu_24.9e','1cfecad7'),('psu_28.9f','bdf921c1'),('psu_25.10e','c51acc94'),('psu_29.10f','52dce1ca')],
 japan=[('psj_23.8f','6b2fda52'),('psj_22.7f','e01036bc')],
 hispanic=[('psh_26.11e','6ad2bb83'),('psh_30.11f','058d3659'),('psh_27.12e','579f4fd3'),('psh_31.12f','2c9f70b5'),('psh_24.9e','faa14841'),('psh_28.9f','5c5b1f20'),('psh_25.10e','724fdfda'),('psh_29.10f','779cf901')])
have={}
for z in sorted(a.roms.glob('*.zip')):
    with zipfile.ZipFile(z) as f:
        for i in f.infolist():
            c='%08x'%i.CRC
            if c not in have and any(c==x for g in ROMS.values() for _,x in g):have[c]=f.read(i)
group=lambda g:[have[c] for _,c in ROMS[g]]
def swap(d):
    o=bytearray(len(d));o[::2],o[1::2]=d[1::2],d[::2];return bytes(o)
def program(region):
    out=bytearray(0x180000)
    if region=='japan':
        for i,d in enumerate(group('japan')):out[i*0x80000:(i+1)*0x80000]=swap(d)
    else:
        for i,d in enumerate(group(region)):bank,lane=i>>1,i&1;out[bank*0x40000+lane:(bank+1)*0x40000:2]=d
    out[0x100000:]=swap(have[ROMS['common'][0][1]]);return bytes(out)
def graphics():
    """The 4 MiB of tiles as the disc packs them: 4 bits a pixel, (pen + 1) & 15, left pixel in the high half."""
    import numpy as np
    planar=np.zeros(0x400000,dtype=np.uint8);g=group('gfx')
    for base,four in ((0,g[:4]),(0x200000,g[4:])):
        for lane,d in enumerate(four):
            d=np.frombuffer(d,dtype=np.uint8);planar[base+lane*2:base+0x200000:8]=d[::2];planar[base+lane*2+1:base+0x200000:8]=d[1::2]
    bits=np.unpackbits(planar.reshape(-1,4),axis=1).reshape(-1,4,8);pen=sum(bits[:,k,:]<<k for k in range(4));nib=(pen+1)&15
    return ((nib[:,0::2]<<4)|nib[:,1::2]).astype(np.uint8).tobytes()
# REGION.BIN: tools/region_table.py
R_BLOCK=0xaf586;R_SHIFT=dict(usa=14,japan=308,hispanic=664);R_ID=dict(usa=1,japan=0,hispanic=8)
R_HEAD=((0xada75,1,dict(usa=0xada75,japan=0xada75,hispanic=0xada75)),(0xadb11,1,dict(usa=0xadb1f,japan=0xadb11,hispanic=0xadb1f)),
        (0xadb2a,2,dict(usa=0xadb38,japan=None,hispanic=0xadb38)),(0xadb82,2,dict(usa=0xadb90,japan=0xadb74,hispanic=0xadb90)))
R_TABLES=((0xadea9,1),(0xadee8,1),(0xadef0,1),(0xadf1f,1),(0xadf3f,1),(0xadf47,1),(0xadfa8,1),(0xae066,4))
def region_file(w,regional):
    """regional: [(name, program)] in the order usa, japan, hispanic. One sector."""
    for n,r in regional:assert r[0xada75]==R_ID[n] and r[R_BLOCK+R_SHIFT[n]:R_BLOCK+R_SHIFT[n]+64]==w[R_BLOCK:R_BLOCK+64],n
    patches=[(at,[w[at:at+size]]+[r[where[n]:where[n]+size] if where[n] is not None else w[at:at+size] for n,r in regional]) for at,size,where in R_HEAD]
    patches+=[(at,[w[at:at+size]]+[r[at+R_SHIFT[n]:at+R_SHIFT[n]+size] for n,r in regional]) for at,size in R_TABLES]
    out=bytearray(b'PREG')+bytes([len(regional)+1,len(patches)])+bytes([2]+[R_ID[n] for n,_ in regional])
    for at,cols in patches:out+=struct.pack('>IB',at,len(cols[0]))+b''.join(cols)
    assert len(out)<=256;return bytes(out)+bytes(2048-len(out))

# ---- the disc ----
entries=re.findall(r'FILE "([^"]+)" BINARY\s+TRACK (\d+) (\S+)',a.cue.read_text());assert entries[0][2]=='MODE1/2048'
iso=(a.cue.parent/entries[0][0]).read_bytes();assert len(iso)%2048==0
root_lba,root_size=struct.unpack_from('<I',iso,16*2048+156+2)[0],struct.unpack_from('<I',iso,16*2048+156+10)[0];where={};at=root_lba*2048
while at<root_lba*2048+root_size:
    n=iso[at]
    if not n:at=(at//2048+1)*2048;continue
    name=iso[at+33:at+33+iso[at+32]].decode('ascii','replace').split(';')[0]
    if not iso[at+25]&2:where[name]=(struct.unpack_from('<I',iso,at+2)[0]*2048,struct.unpack_from('<I',iso,at+10)[0])
    at+=n
print('files',sorted(where))
skeleton=bytearray(iso);fill={};aux={}
def zero(at,size):skeleton[at:at+size]=bytes(size)
# ROM.BIN
at,size=where['ROM.BIN'];world=program('world');assert iso[at:at+size]==world;zero(at,size);fill['rom']=dict(at=at,size=size)
# bytes of the World program inside our own files (tables and texts the port keeps in its program): copied from the ROM too
def copies(names,minimum=24):
    key={};out=[]
    for i in range(len(world)-16):
        w=world[i:i+16]
        if len(set(w))>5:key.setdefault(w,i)
    for nm in names:
        base,size=where[nm];d=iso[base:base+size];i=0
        while i<size-16:
            p=key.get(d[i:i+16])
            if p is None:i+=1;continue
            s=i;q=p
            while s>0 and q>0 and d[s-1]==world[q-1] and skeleton[base+s-1]:s-=1;q-=1
            e=i+16;r=p+16
            while e<size and r<len(world) and d[e]==world[r]:e+=1;r+=1
            if e-s>=minimum:out.append([base+s,q,e-s]);zero(base+s,e-s);i=e
            else:i+=1
    return out
fill['copies']=copies(['A.BIN','CODE.BIN'])
print('copied from the program into our files:',len(fill['copies']),'runs,',sum(c[2] for c in fill['copies']),'bytes')
# REGION.BIN
at,size=where['REGION.BIN'];regions=[(n,program(n)) for n in ('usa','japan','hispanic')];assert iso[at:at+2048]==region_file(world,regions),'REGION.BIN of the disc is not that of the three regional sets'
zero(at,2048);fill['region']=dict(at=at)
# GFX.BIN: its blocks, as tokens
LBASE=[3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258];LEXTRA=[0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0]
DEXTRA=[0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13];DBASE=[1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
at,size=where['GFX.BIN'];pack=iso[at:at+size];assert pack[:4]==b'PGFS';block,count,sets,lb,db=struct.unpack_from('>5I',pack,4);tab=24;per=(1<<lb)+(1<<db)
tables=[struct.unpack_from(f'>{per}H',pack,tab+2*per*k) for k in range(sets)];which=pack[tab+2*per*sets:tab+2*per*sets+count];off0=tab+2*per*sets+count
offs=[int.from_bytes(pack[off0+3*i:off0+3*i+3],'big') for i in range(count+1)];gfx=graphics();assert len(gfx)==block*count
tokens=bytearray()
def encode(i,tok,start):
    """What the patcher does for block i: (its bytes, where its tokens end)."""
    t=tables[which[i]];lit={};dist={}
    for k in range(1<<lb):
        e=t[k];l=e&15
        if l:lit.setdefault(e>>4,(k&((1<<l)-1),l))
    for k in range(1<<db):
        e=t[(1<<lb)+k];l=e&15
        if l:dist.setdefault(e>>4,(k&((1<<l)-1),l))
    value=0;bits=0;pos=0;q=start;base=i*block
    while pos<block:
        n=tok[q];q+=1
        for _ in range(n):c,l=lit[gfx[base+pos]];value|=c<<bits;bits+=l;pos+=1
        if n==255 or pos>=block:continue
        ls,ev,ds,dv=tok[q],tok[q+1],tok[q+2],tok[q+3]|tok[q+4]<<8;q+=5
        c,l=lit[257+ls];value|=c<<bits;bits+=l;value|=ev<<bits;bits+=LEXTRA[ls];c,l=dist[ds];value|=c<<bits;bits+=l;value|=dv<<bits;bits+=DEXTRA[ds];pos+=LBASE[ls]+ev
    return value.to_bytes((bits+7)//8,'little'),q
stored=0
for i in range(count):
    body=pack[offs[i]:offs[i+1]];want=gfx[i*block:(i+1)*block]
    if which[i]==255:assert body==want;stored+=1;continue
    t=tables[which[i]];value=int.from_bytes(body,'little');bits=0;out=bytearray();run=0;start=len(tokens)
    def flush(last):
        global run
        while run>=255:tokens.append(255);run-=255
        if run or not last:tokens.append(run)
        run=0
    while len(out)<block:
        e=t[(value>>bits)&((1<<lb)-1)];bits+=e&15;s=e>>4
        if s<256:out.append(s);run+=1;continue
        ls=s-257;ev=(value>>bits)&((1<<LEXTRA[ls])-1);bits+=LEXTRA[ls];e=t[(1<<lb)+((value>>bits)&((1<<db)-1))];bits+=e&15;ds=e>>4
        dv=(value>>bits)&((1<<DEXTRA[ds])-1);bits+=DEXTRA[ds];d=DBASE[ds]+dv;flush(False);tokens+=bytes([ls,ev,ds,dv&255,dv>>8])
        for _ in range(LBASE[ls]+ev):out.append(out[-d])
    flush(True);assert bytes(out)==want,i
    again,end=encode(i,tokens,start);assert again==body and end==len(tokens),i
zero(at+offs[0],offs[count]-offs[0]);aux['gfx_tokens']=bytes(tokens);fill['gfx']=dict(at=at,size=size)
print('GFX.BIN blocks',count,'stored',stored,'token bytes',len(tokens))
# the effect images
clips={};images=[];filters=None;sound=None
for folder,prefix in ((a.sound,'SND'),(a.sound_ja,'SNJ'),(a.sound_test,'SNT'),(a.sound_test_ja,'SNU')):
    r=json.loads((folder/'recipe.json').read_text());f=(folder/'filters.bin').read_bytes()
    head=dict(source_rate=r['source_rate'],boot_seconds=r['boot_seconds'],phases=r['phases'],taps=r['taps'],bits=r['bits'],filters=r['filters'])
    assert filters in (None,f) and sound in (None,head);filters=f;sound=head
    for name,im in sorted(r['images'].items()):
        disc=prefix+name[3:];at,size=where[disc];data=(folder/name).read_bytes();assert iso[at:at+size]==data and crc(data)==im['crc32'],disc
        for c in im['clips']:
            op={k:v for k,v in r['clips'][c['clip']].items() if k in ('code','packet','word','count','loop','fade','begin','length','num','den','seconds','mode','mul')}
            assert clips.setdefault(c['clip'],op)==op,c['clip'];zero(at+c['dst'],c['bytes'])
        images.append(dict(name=disc,at=at,size=size,crc32=im['crc32'],clips=[[c['dst'],c['bytes'],c['clip']] for c in im['clips']]))
aux['clip_filters']=filters;fill['sound']=dict(sound,images=images,clips=clips)
print('effect images',len(images),'clips',len(clips),'board runs',len({(o['code'],tuple(o['packet']),o['seconds']) for o in clips.values()}))
# the tracks
tr=json.loads((a.sound/'tracks.json').read_text());aux['track_filter']=a.track_filter.read_bytes();out_files={}
assert [int(n) for _,n,_ in entries[1:]]==[t['track'] for t in tr['tracks']]
for (name,number,kind),t in zip(entries[1:],tr['tracks']):
    d=(a.cue.parent/name).read_bytes();assert kind=='AUDIO' and crc(d)==t['crc32'] and len(d)==t['size'],name
    d=bytes(150*2352)+d;out_files['Track %02d'%t['track']]=dict(size=len(d),crc32=crc(d))
# ---- Track 01 for every choice of regional sets ----
sys.path.insert(0,str(Path(__file__).parent))
EDC=[]
for i in range(256):
    e=i
    for _ in range(8):e=(e>>1)^(0xD8018001 if e&1 else 0)
    EDC.append(e)
ECC_F=[0]*256;ECC_B=[0]*256
for i in range(256):
    j=(i<<1)^(0x11D if i&0x80 else 0);ECC_F[i]=j&0xFF;ECC_B[i^j&0xFF]=i
def ecc_part(s,major,minor,mmult,minc,off):
    size=major*minor
    for mj in range(major):
        idx=(mj>>1)*mmult+(mj&1);x=0;y=0
        for _ in range(minor):
            t=s[0xC+idx];idx+=minc
            if idx>=size:idx-=size
            x^=t;y^=t;x=ECC_F[x]
        x=ECC_B[ECC_F[x]^y];s[off+mj]=x;s[off+mj+major]=x^y
def sector(lba,data):
    s=bytearray(2352);s[0:12]=b'\x00'+b'\xff'*10+b'\x00';m,r=divmod(lba+150,4500);sec,f=divmod(r,75);bcd=lambda v:((v//10)<<4)|(v%10)
    s[12]=bcd(m);s[13]=bcd(sec);s[14]=bcd(f);s[15]=1;s[16:2064]=data;e=0
    for b in s[0:2064]:e=(e>>8)^EDC[(e^b)&0xFF]
    s[2064:2068]=e.to_bytes(4,'little');ecc_part(s,86,24,2,86,0x81C);ecc_part(s,52,43,86,88,0x8C8);return bytes(s)
print('Track 01: sectors',len(iso)//2048,flush=True)
track1=bytearray(b''.join(sector(l,iso[l*2048:l*2048+2048]) for l in range(len(iso)//2048)));rl=where['REGION.BIN'][0]//2048;first={}
for mask in range(8):
    chosen=[(n,r) for k,(n,r) in enumerate(regions) if mask>>k&1];track1[rl*2352:(rl+1)*2352]=sector(rl,region_file(world,chosen))
    first[''.join(n[0] for n,_ in chosen)]=dict(size=len(track1),crc32=crc(bytes(track1)))
out_files['Track 01']=first
man=dict(format=2,title=a.title,roms={g:[dict(name=n,crc32=c,size=len(have[c])) for n,c in v] for g,v in ROMS.items()},iso_size=len(iso),fill=fill,
         tracks=dict(rate=tr['rate'],gain=tr['gain'],boot_seconds=tr['boot_seconds'],list=[{k:t[k] for k in ('track','code','packet','board_seconds','frames','fade')} for t in tr['tracks']]),
         region=dict(block=R_BLOCK,shift=R_SHIFT,id=R_ID,head=[[at,size,w] for at,size,w in R_HEAD],tables=[list(t) for t in R_TABLES]),out=out_files,aux={})
payload=bytes(skeleton);
for k,v in aux.items():man['aux'][k]=[len(payload),len(v)];payload+=v
packed=zlib.compressobj(9,zlib.DEFLATED,-15);body=packed.compress(payload)+packed.flush()
def seal(data,salt):
    key=hashlib.sha256(b'THE PUNISHER SATURN PATCH'+salt+world).digest()
    stream=b''.join(hashlib.sha256(key+struct.pack('<I',i)).digest() for i in range((len(data)+31)//32))[:len(data)]
    return (int.from_bytes(data,'little')^int.from_bytes(stream,'little')).to_bytes(len(data),'little')
salt=hashlib.sha256(body).digest()[:16];sealed=seal(body,salt);assert sealed!=body and seal(sealed,salt)==body
body=sealed;man['seal']=dict(salt=salt.hex());text=json.dumps(man,separators=(',',':')).encode()
a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_bytes(b'PUNP'+struct.pack('<I',len(text))+text+body)
zeroed=sum(1 for x,y in zip(iso,skeleton) if x!=y)
print(json.dumps(dict(patch_bytes=a.out.stat().st_size,manifest_bytes=len(text),skeleton_bytes=len(skeleton),bytes_taken_out=zeroed,tracks=len(tr['tracks']),track01=first)))
