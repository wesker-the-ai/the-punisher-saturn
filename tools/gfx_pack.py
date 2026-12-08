"""Pack the physical graphics file into independently compressed blocks of
raw DEFLATE (decoder: saturn/punisher_inflate.c).

File, big endian: "PGFZ", block bytes, block count, then count+1 offsets from
the start of the file, then the blocks. A block as long as the block size is
stored raw. --every N keeps one block in N (timing samples).

  python tools/gfx_pack.py --input GFX.bin --block 4096 --out PACK [--every N]
"""
import argparse,json,struct,zlib
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--input',required=True,type=Path);p.add_argument('--out',required=True,type=Path)
p.add_argument('--block',type=int,default=4096);p.add_argument('--every',type=int,default=1)
a=p.parse_args();data=a.input.read_bytes();assert len(data)%a.block==0
blocks=[]
for at in range(0,len(data),a.block*a.every):
    raw=data[at:at+a.block];c=zlib.compressobj(9,zlib.DEFLATED,-15);z=c.compress(raw)+c.flush()
    blocks.append(z if len(z)<a.block else raw)
head=16+4*(len(blocks)+1)-4;offsets=[];at=12+4*(len(blocks)+1)
for b in blocks:offsets.append(at);at+=len(b)
offsets.append(at)
a.out.write_bytes(b'PGFZ'+struct.pack(f'>2I{len(offsets)}I',a.block,len(blocks),*offsets)+b''.join(blocks))
print(json.dumps(dict(block_bytes=a.block,blocks=len(blocks),raw_blocks=sum(len(b)==a.block for b in blocks),input_bytes=a.block*len(blocks),packed_bytes=at)))
