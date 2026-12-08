"""The screens for a missing or badly inserted 4 MB RAM cartridge, in the style of the Captain Commando and
Strider ports (their mkimg.py): 352x240, 16 colours (black + 5 levels of yellow, cyan and white).

  python tools/nocart_screen.py --font NotoSansCJKjp-Regular.otf --deps work/python-deps --out DIR [--size 15] [--spanish A|B]

Writes DIR/img_<lang>[_bad].bin (32 bytes of colours, big-endian RGB555 with bit 15, then 42240 bytes 4bpp) and
DIR/preview_<lang>[_bad].png (2x) for en, ja, es. Title yellow, the cartridge's name cyan, the rest white.
"""
import argparse,sys
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--font',required=True,type=Path);p.add_argument('--deps',type=Path);p.add_argument('--out',required=True,type=Path)
p.add_argument('--size',type=int,default=15);p.add_argument('--spanish',default='A')
a=p.parse_args()
if a.deps:sys.path.insert(0,str(a.deps))
from PIL import Image,ImageDraw,ImageFont
W,H=352,240;LH=17;TR=1
F=ImageFont.truetype(str(a.font),a.size)
COL={'y':(255,255,0),'c':(0,255,255),'w':(255,255,255)}
CART_EN='EXTENDED RAM CARTRIDGE ４ＭＢ';CART_JA='拡張ラムカートリッジ４ＭＢ'
CART_ES='CARTUCHO DE RAM AMPLIADA ４ＭＢ'
def texts(lang,bad):
    if lang=='ja':
        return '警告',24,70,[[('c',CART_JA),('w','が')],[('w','正しく差し込まれていません。' if bad else '差し込まれていません。')],
            [('w','電源を切り、')],[('c',CART_JA),('w','を')],[('w','差し直してください。')]]
    if lang=='en':
        return 'WARNING',4,44,[[('c',CART_EN)],[('w','is not inserted correctly.' if bad else 'is not inserted.')],
            [('w','Turn the power off, reinsert the' if bad else 'Turn the power off, insert the')],[('c',CART_EN)],[('w','and turn the power on again.')]]
    name=CART_EN if a.spanish=='A' else CART_ES
    return 'ADVERTENCIA',4,None,[[('w','El '),('c',name)],[('w','no está bien insertado.' if bad else 'no está insertado.')],
        [('w','Apaga la consola, reinserta el' if bad else 'Apaga la consola, inserta el')],[('c',name)],[('w','y vuelve a encenderla.')]]
def width(parts):return sum(F.getlength(ch)+TR for k,t in parts for ch in t)
def make(lang,bad):
    title,tt,x0,lines=texts(lang,bad)
    widest=max(width(l) for l in lines)
    if x0 is None:x0=min(44,int((W-widest)/2))
    assert x0>=8 and x0+widest<=W-8,(lang,bad,x0,widest)
    masks={k:Image.new('L',(W,H),0) for k in COL}
    tw=sum(F.getlength(c)+tt for c in title)-tt;x=(W-tw)/2
    for c in title:ImageDraw.Draw(masks['y']).text((x,28),c,font=F,fill=255);x+=F.getlength(c)+tt
    ys=[64,64+LH,64+LH*2+12,64+LH*3+12,64+LH*4+12]
    for y,parts in zip(ys,lines):
        x=x0
        for k,t in parts:
            for ch in t:ImageDraw.Draw(masks[k]).text((x,y),ch,font=F,fill=255);x+=F.getlength(ch)+TR
    keys=list(COL);pal=[(0,0,0)]+[tuple(round(c*l/5) for c in COL[k]) for k in keys for l in range(1,6)]
    px={k:masks[k].load() for k in keys};idx=bytearray(W*H);img=Image.new('RGB',(W,H));out=img.load()
    for y in range(H):
        for x in range(W):
            best=0;ba=0
            for i,k in enumerate(keys):
                v=px[k][x,y]
                if v>ba:ba=v;best=i
            l=round(ba*5/255);v=0 if l==0 else 1+best*5+(l-1);idx[y*W+x]=v;out[x,y]=pal[v]
    suffix=lang+('_bad' if bad else '');a.out.mkdir(parents=True,exist_ok=True)
    img.resize((W*2,H*2),Image.NEAREST).save(a.out/f'preview_{suffix}.png')
    lut=b''.join((0x8000|((b>>3)<<10)|((g>>3)<<5)|(r>>3)).to_bytes(2,'big') for r,g,b in pal)
    (a.out/f'img_{suffix}.bin').write_bytes(lut+bytes((idx[i]<<4)|idx[i+1] for i in range(0,W*H,2)))
    print(suffix,'left',x0,'widest',round(widest))
for lang in ('en','ja','es'):
    for bad in (0,1):make(lang,bad)
