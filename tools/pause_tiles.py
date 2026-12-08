"""The word PAUSE in the style of the game's TIME sign (scroll 1 tiles 016C-016F / 017C-017F).

  python tools/pause_tiles.py --out punisher_pause_data.h [--preview pause.png]

TIME is 32x16 pixels: letters 11 rows high from row 2, strokes two pixels wide,
a black shadow to the right of and under every stroke, and colours 2 (white)
to 8 (orange) of its colour group in a diagonal band: |x + y - 22| picks the
colour. The game has no P, A, U or S drawn like that, so they are made here
with the same rules, five pixels wide so that the word fits in the same four
cells. Output: eight tiles (four upper, four lower) in the layout the picture
plan reads scroll 1 tiles in: 64 bytes each, eight rows of eight bytes, the
tile in bytes 0-3 and again in bytes 4-7 (even and odd columns).
"""
import argparse
from pathlib import Path
LETTERS={
'P':('XXXX.','XXXXX','XX.XX','XX.XX','XX.XX','XXXXX','XXXX.','XX...','XX...','XX...','XX...'),
'A':('.XXX.','XXXXX','XX.XX','XX.XX','XX.XX','XXXXX','XXXXX','XX.XX','XX.XX','XX.XX','XX.XX'),
'U':('XX.XX',)*9+('XXXXX','.XXX.'),
'S':('.XXXX','XXXXX','XX...','XX...','XXXX.','.XXXX','...XX','...XX','...XX','XXXXX','XXXX.'),
'E':('XXXXX','XXXXX','XX...','XX...','XXXX.','XXXX.','XX...','XX...','XX...','XXXXX','XXXXX'),
}
def colour(x,y):
    t=abs(x+y-22)
    return 8 if t<=1 else 7 if t<=4 else 6 if t<=8 else 5 if t<=11 else 4 if t<=14 else 3 if t<=17 else 2
def picture():
    fill=[[0]*32 for _ in range(16)]
    for n,c in enumerate('PAUSE'):
        for y,row in enumerate(LETTERS[c]):
            for x,p in enumerate(row):
                if p=='X':fill[2+y][1+n*6+x]=1
    out=[[0]*32 for _ in range(16)]
    for y in range(16):
        for x in range(32):
            if fill[y][x]:out[y][x]=colour(x,y)
            elif (x and fill[y][x-1]) or (y and fill[y-1][x]) or (x and y and fill[y-1][x-1]):out[y][x]=1
    return out
def main():
    p=argparse.ArgumentParser();p.add_argument('--out',required=True,type=Path);p.add_argument('--preview',type=Path);a=p.parse_args()
    pic=picture();data=[]
    for ty in range(2):
        for tx in range(4):
            for y in range(8):
                row=[pic[ty*8+y][tx*8+x] for x in range(8)]
                half=[row[i]<<4|row[i+1] for i in range(0,8,2)]
                data+=half+half
    a.out.write_text('/* tools/pause_tiles.py: PAUSE drawn like the TIME sign, 8 scroll 1 tiles of 64 bytes. */\n'
        'static const uint8_t punisher_pause_tiles[512] __attribute__((aligned(4)))={'+','.join(map(str,data))+'};\n')
    if a.preview:
        from PIL import Image
        rgb={0:(40,30,60),1:(0,0,0),2:(255,255,255),3:(255,255,170),4:(255,255,85),5:(255,221,0),6:(255,187,0),7:(255,136,0),8:(255,102,0)}
        im=Image.new('RGB',(32,16));im.putdata([rgb[v] for r in pic for v in r]);im.resize((256,128),Image.NEAREST).save(a.preview)
if __name__=='__main__':main()
