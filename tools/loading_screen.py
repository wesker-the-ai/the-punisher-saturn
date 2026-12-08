"""The NOW LOADING screen of the Saturn version, from the game's own tall font.

  python tools/loading_screen.py --graphics GFX.BIN --dump DUMP --out punisher_loading_data.h
                                 [--text "NOW LOADING"] [--palette 2] [--preview X.png] [--name loading]

GFX.BIN: the game's graphics as the picture reference reads them. DUMP: a
punisher_host --gfx-out file (graphics memory and video registers of one
interrupt of the game), for the colours. The tall font is the game's 8x16
scroll 1 set: capitals A-P at tile 0x100, Q-Z at 0x180, lower halves 0x10
further on; the picture of a tile depends on whether its column is even or
odd, so the text is drawn as it would stand from column 16 on.
Writes a C header with the cells (8x8, 16 colours, pen 0 transparent; top row
of cells first, then the bottom row) and their 16 colours for the Saturn.
The header holds game graphics: private, it goes in work/, not in saturn/.
"""
import argparse,struct
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--graphics',required=True,type=Path);p.add_argument('--dump',required=True,type=Path);p.add_argument('--out',required=True,type=Path)
p.add_argument('--text',default='NOW LOADING');p.add_argument('--palette',type=int,default=2);p.add_argument('--preview',type=Path);p.add_argument('--name',default='loading',help='the names in the header: punisher_NAME_cells, punisher_NAME_colours, PUNISHER_NAME_COLUMNS')
a=p.parse_args();gfx=a.graphics.read_bytes();d=a.dump.read_bytes();video=d[:0x30000];regs=struct.unpack('>64H',d[0x30000:0x30080])
base=((regs[5]<<8)&0x3ffff)&~0x3ff
def colour(pen):
    raw=struct.unpack_from('>H',video,base+((a.palette+0x20)*16+pen)*2)[0];bright=0x0f+((raw>>12)<<1)
    return tuple(((raw>>s)&15)*0x11*bright//0x2d for s in (8,4,0))
def tile(ch):
    if 'A'<=ch<='P':return 0x100+ord(ch)-65
    if 'Q'<=ch<='Z':return 0x180+ord(ch)-81
    if ch==' ':return None
    raise SystemExit(f'no tile known for {ch!r}')
def cell(code,column):
    out=bytearray(32)
    if code is None:return out
    for y in range(8):
        for x in range(8):
            v=gfx[code*64+4*(column&1)+y*8+x//2];v=(v&15) if x&1 else v>>4;pen=(v+15)&15
            if pen!=15:out[y*4+x//2]|=(pen+1)<<(0 if x&1 else 4)
    return out
cells=[cell(tile(ch),16+i) for i,ch in enumerate(a.text)]+[cell(None if tile(ch) is None else tile(ch)+0x10,16+i) for i,ch in enumerate(a.text)]
colours=[0]+[(b>>3)<<10|(g>>3)<<5|(r>>3) for r,g,b in (colour(pen) for pen in range(15))]
lines=['/* Made by tools/loading_screen.py: game graphics, private. */',f'#define PUNISHER_{a.name.upper()}_COLUMNS {len(a.text)}u',
    f'static const uint8_t punisher_{a.name}_cells[]={{',*[','.join(str(b) for b in c)+',' for c in cells],'};',
    f'static const uint16_t punisher_{a.name}_colours[16]={{'+','.join(f'0x{c:04x}' for c in colours)+'};','']
a.out.write_text('\n'.join(lines))
if a.preview:
    from PIL import Image
    im=Image.new('RGB',(352,224),(0,0,0));x0=(352-8*len(a.text))//2
    for n,c in enumerate(cells):
        cx=x0+(n%len(a.text))*8;cy=104+(n//len(a.text))*8
        for y in range(8):
            for x in range(8):
                pen=(c[y*4+x//2]>>(0 if x&1 else 4))&15
                if pen:im.putpixel((cx+x,cy+y),colour(pen-1))
    im.save(a.preview)
print(len(cells),'cells')
