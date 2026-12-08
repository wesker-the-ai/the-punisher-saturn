"""REGION: what the program of each region the user has differs in from the World program, as a file for the disc.

  region_table.py --world world.program.bin [--usa F] [--japan F] [--hispanic F] --out REGION.BIN

Outside the regional block (ada72-af586 in World) the programs are the same but for addresses. Inside it, apart from
the texts asked for (LANGUAGE, tools/lang_table.py), these few bytes differ: the region byte, what the title and the
warning ask the drawing task for, and in Japan and Hispanic some values of the weapon tables and of a new game. The
bytes are read from the user's own ROMs: nothing of them is kept in this project. analysis/avance_109.md.
File: "PREG", regions, patches, region byte of each region (World first), then per patch: address (4 bytes, high
first), length, and its bytes for each region in that order."""
import argparse,struct
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--world',type=Path,required=True)
for n in ('usa','japan','hispanic'):p.add_argument('--'+n,type=Path)
p.add_argument('--out',type=Path,required=True);a=p.parse_args()
w=a.world.read_bytes()
BLOCK=0xaf586                                   # end of World's regional block; what follows is the same code, moved
SHIFT={'usa':14,'japan':308,'hispanic':664}
ID={'usa':1,'japan':0,'hispanic':8}
# World address, bytes, and where each region has it (None: nowhere, the World's stays)
HEAD=((0xada75,1,{'usa':0xada75,'japan':0xada75,'hispanic':0xada75}),   # region byte
      (0xadb11,1,{'usa':0xadb1f,'japan':0xadb11,'hispanic':0xadb1f}),   # colours of the title (moveq)
      (0xadb2a,2,{'usa':0xadb38,'japan':None,'hispanic':0xadb38}),      # second line of the title: its routine
      (0xadb82,2,{'usa':0xadb90,'japan':0xadb74,'hispanic':0xadb90}))   # warning: its routine
TABLES=((0xadea9,1),(0xadee8,1),(0xadef0,1),(0xadf1f,1),(0xadf3f,1),(0xadf47,1),(0xadfa8,1),(0xae066,4))   # weapon tables, values of a new game
regions=[('world',2,w)]
for n in ('usa','japan','hispanic'):
    f=getattr(a,n)
    if not f:continue
    r=f.read_bytes();assert len(r)==len(w),n
    assert r[0xada75]==ID[n],'%s: not the %s program'%(f,n)
    assert r[BLOCK+SHIFT[n]:BLOCK+SHIFT[n]+64]==w[BLOCK:BLOCK+64],n      # the common code right after the block, where expected
    regions.append((n,ID[n],r))
patches=[]
for at,size,where in HEAD:
    patches.append((at,[w[at:at+size]]+[r[where[n]:where[n]+size] if where[n] is not None else w[at:at+size] for n,_,r in regions[1:]]))
for at,size in TABLES:
    patches.append((at,[w[at:at+size]]+[r[at+SHIFT[n]:at+SHIFT[n]+size] for n,_,r in regions[1:]]))
out=bytearray(b'PREG')+bytes([len(regions),len(patches)])+bytes(i for _,i,_ in regions)
for at,cols in patches:
    out+=struct.pack('>IB',at,len(cols[0]))+b''.join(cols)
assert len(out)<=256
a.out.write_bytes(out)
print('regions',[n for n,_,_ in regions],'patches',len(patches),'bytes',len(out))
for at,cols in patches:print('  %06x %s'%(at,' '.join(c.hex() for c in cols)))
