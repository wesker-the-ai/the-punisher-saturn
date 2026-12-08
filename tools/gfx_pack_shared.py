"""Pack the physical graphics file into small independent blocks that share a
few fixed Huffman code sets (decoder: saturn/punisher_unpack.c).

Why: with DEFLATE every block carries its own code description and the
console rebuilds its tables for each one, so blocks must be large (2 KiB)
and a picture that needs five tiles decodes sixteen. Here the codes are
common, so blocks can be 512 bytes and the tables are ready-made in the pack.

Method: zlib finds the matches of each block (raw DEFLATE, level 9); its
literal/length and distance symbols are then coded again with one of SETS
shared codes, limited to LIT_BITS and DIST_BITS so that one table look-up
decodes any symbol. Blocks are assigned to the set that codes them shortest
(a few rounds of reassignment). No end-of-block symbol: the size is known.

File, big endian:
  "PGFS", block bytes, block count, sets, LIT_BITS, DIST_BITS
  sets x (2^LIT_BITS + 2^DIST_BITS) 16-bit table entries: (symbol<<4)|length,
      indexed by the next bits of the stream, first bit in bit 0
  count bytes: the set of each block (255: stored as is)
  count+1 offsets of 3 bytes from the start of the file
  the blocks: bits packed first bit in bit 0 of each byte, extra bits as in DEFLATE

  python tools/gfx_pack_shared.py --input GFX.bin --out PACK [--block 512] [--sets 8]
"""
import argparse,heapq,json,struct,zlib
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--input',required=True,type=Path);p.add_argument('--out',required=True,type=Path)
p.add_argument('--block',type=int,default=512);p.add_argument('--sets',type=int,default=8)
p.add_argument('--lit-bits',type=int,default=10);p.add_argument('--dist-bits',type=int,default=8)
p.add_argument('--rounds',type=int,default=8)
a=p.parse_args()
LBASE=[3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258]
LEXTRA=[0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0]
DBASE=[1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577]
DEXTRA=[0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13]
ORDER=[16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15]

def canonical(lengths):
    """symbol -> (code, length), DEFLATE's canonical assignment."""
    count=[0]*17
    for l in lengths:count[l]+=1
    count[0]=0;code=0;nxt=[0]*17
    for bits in range(1,17):code=(code+count[bits-1])<<1;nxt[bits]=code
    out={}
    for s,l in enumerate(lengths):
        if l:out[s]=(nxt[l],l);nxt[l]+=1
    return out
def decoder(lengths):
    return {(l,c):s for s,(c,l) in canonical(lengths).items()}
def tokens(data):
    """The symbols zlib chose for one block: [(literal/length symbol, extra value, distance symbol or -1, extra value)]."""
    raw=zlib.compressobj(9,zlib.DEFLATED,-15,9);stream=raw.compress(data)+raw.flush()
    value=int.from_bytes(stream,'little');at=0;out=[]
    def take(n):
        nonlocal at
        v=(value>>at)&((1<<n)-1);at+=n;return v
    def symbol(table):
        code=0;length=0
        while True:
            code=(code<<1)|take(1);length+=1
            if (length,code) in table:return table[(length,code)]
            if length>15:raise ValueError('bad code')
    while True:
        last=take(1);kind=take(2)
        if kind==0:
            at=(at+7)&~7;n=take(16);take(16)
            for _ in range(n):out.append((take(8),0,-1,0))
        else:
            if kind==1:lit=decoder([8]*144+[9]*112+[7]*24+[8]*8);dist=decoder([5]*30)
            else:
                nlen=take(5)+257;ndist=take(5)+1;ncode=take(4)+4;cl=[0]*19
                for i in range(ncode):cl[ORDER[i]]=take(3)
                cld=decoder(cl);lengths=[]
                while len(lengths)<nlen+ndist:
                    s=symbol(cld)
                    if s<16:lengths.append(s)
                    elif s==16:lengths+=[lengths[-1]]*(3+take(2))
                    elif s==17:lengths+=[0]*(3+take(3))
                    else:lengths+=[0]*(11+take(7))
                lit=decoder(lengths[:nlen]);dist=decoder(lengths[nlen:])
            while True:
                s=symbol(lit)
                if s==256:break
                if s<256:out.append((s,0,-1,0));continue
                e=take(LEXTRA[s-257]);d=symbol(dist);out.append((s,e,d,take(DEXTRA[d])))
        if last:return out
def limited(freq,size,limit):
    """Code lengths for the symbols with freq>0, none longer than limit."""
    used=[s for s in range(size) if freq[s]]
    lengths=[0]*size
    if not used:return lengths
    if len(used)==1:lengths[used[0]]=1;return lengths
    # Huffman, then shorten what is too long and repair the Kraft sum.
    heap=[(freq[s],s,None,None) for s in used];heapq.heapify(heap);tie=size
    while len(heap)>1:
        x=heapq.heappop(heap);y=heapq.heappop(heap);heapq.heappush(heap,(x[0]+y[0],tie,x,y));tie+=1
    stack=[(heap[0],0)]
    while stack:
        node,depth=stack.pop()
        if node[2] is None:lengths[node[1]]=max(depth,1)
        else:stack.append((node[2],depth+1));stack.append((node[3],depth+1))
    for s in used:lengths[s]=min(lengths[s],limit)
    kraft=sum(1<<(limit-lengths[s]) for s in used);full=1<<limit
    order=sorted(used,key=lambda s:(freq[s],s))            # rarest first
    while kraft>full:
        for s in order:
            if lengths[s]<limit:kraft-=1<<(limit-lengths[s]-1);lengths[s]+=1;break
    for s in reversed(order):                               # give back what is left to the commonest
        while lengths[s]>1 and kraft+(1<<(limit-lengths[s]))<=full:kraft+=1<<(limit-lengths[s]);lengths[s]-=1
    return lengths
data=a.input.read_bytes();block=a.block;count=len(data)//block
assert len(data)%block==0 and count<=65535 and block<=32768
print('finding matches',flush=True)
parsed=[tokens(data[i*block:(i+1)*block]) for i in range(count)]
hist=[];extra=[]
for t in parsed:
    h={};e=0
    for s,ev,d,dv in t:
        h[s]=h.get(s,0)+1
        if d>=0:h[288+d]=h.get(288+d,0)+1;e+=LEXTRA[s-257]+DEXTRA[d]
    hist.append(h);extra.append(e)
sets=a.sets;assign=[i*sets//count for i in range(count)]
INF=1<<30
def codes(assign):
    out=[]
    for k in range(sets):
        f=[1]*318                                          # every symbol stays codable: any block may move to any set
        for i in range(count):
            if assign[i]==k:
                for s,n in hist[i].items():f[s]+=n*64
        out.append((limited(f[:288],288,a.lit_bits),limited(f[288:],30,a.dist_bits)))
    return out
def cost(i,code):
    lit,dist=code;bits=extra[i]
    for s,n in hist[i].items():bits+=n*(lit[s] if s<288 else dist[s-288])
    return bits
for r in range(a.rounds):
    code=codes(assign);total=0;moved=0
    for i in range(count):
        best=min(range(sets),key=lambda k:cost(i,code[k]));total+=cost(i,code[best])
        if best!=assign[i]:assign[i]=best;moved+=1
    print(f'round {r}: {total//8} bytes of blocks, {moved} blocks moved',flush=True)
    if not moved:break
code=codes(assign)
def table(lengths,bits):
    out=[0]*(1<<bits)
    for s,(c,l) in canonical(lengths).items():
        rev=int(format(c,f'0{l}b')[::-1],2)
        for at in range(rev,1<<bits,1<<l):out[at]=(s<<4)|l
    return out
tables=b''
for lit,dist in code:
    tables+=struct.pack(f'>{1<<a.lit_bits}H',*table(lit,a.lit_bits))+struct.pack(f'>{1<<a.dist_bits}H',*table(dist,a.dist_bits))
blocks=[];which=bytearray(count);stored=0
for i in range(count):
    lit,dist=code[assign[i]];lc=canonical(lit);dc=canonical(dist);value=0;at=0
    def put(v,n):
        global value,at
        value|=v<<at;at+=n
    def put_code(c,l):put(int(format(c,f'0{l}b')[::-1],2),l)
    for s,ev,d,dv in parsed[i]:
        put_code(*lc[s])
        if d>=0:put(ev,LEXTRA[s-257]);put_code(*dc[d]);put(dv,DEXTRA[d])
    body=value.to_bytes((at+7)//8,'little')
    if len(body)>=block:body=data[i*block:(i+1)*block];which[i]=255;stored+=1
    else:which[i]=assign[i]
    blocks.append(body)
head=b'PGFS'+struct.pack('>5I',block,count,sets,a.lit_bits,a.dist_bits)+tables+bytes(which)
at=len(head)+3*(count+1);offsets=b''
for body in blocks:offsets+=at.to_bytes(3,'big');at+=len(body)
offsets+=at.to_bytes(3,'big')
out=head+offsets+b''.join(blocks);out+=b'\0'*(-len(out)%4)
a.out.write_bytes(out)
print(json.dumps(dict(block_bytes=block,blocks=count,sets=sets,stored_blocks=stored,input_bytes=len(data),packed_bytes=len(out),
    tables_bytes=len(tables),index_bytes=count+3*(count+1),block_data_bytes=sum(map(len,blocks)))))
