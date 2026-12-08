#!/usr/bin/env python3
"""The game's texts on a 352-pixel screen: saturn/punisher_textfit_data.h.

The board shows 48 columns of 8 pixels; the Saturn picture is columns 2-45.
Most texts fit; some lines of dialogue, of the Spanish introduction and of the
Japanese dialogue start or end outside. This reads the three text tables of
the World program (b948e English, be744 Spanish: x, y, colour, letters, '/'
for another line, FF; bc076 Japanese: x, y, colour word, 16-bit glyphs, 002F,
FFFF) and writes the changes that bring every line inside, for
saturn/punisher_lang.c to make in the copy of the program in memory:

- a text with a line outside moves as a whole (the x of each of its lines),
  so its lines stay one under another; no letter changes;
- a line longer than 44 cells (one, in the Spanish introduction) is cut at
  its last word that fits and the rest goes on a new line; the text starts
  one line higher. The longer text does not fit where it was: in Spanish it
  is written over the first Japanese texts (not used in that language) and
  the table points there.

The rolling text of the ending is placed by its routine, not by the table
(saturn/punisher_lang_code.h, the World routine for English): not here.

  text_fit.py --program WORLD.bin --out saturn/punisher_textfit_data.h [--report]
"""
import argparse,struct
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--program',type=Path,required=True);p.add_argument('--out',type=Path);p.add_argument('--report',action='store_true')
a=p.parse_args()
rom=a.program.read_bytes()
FIRST,LAST=2,45
EN,ES,JA=0xb948e,0xbe744,0xbc076
ROLL={EN:(0x9f,0xa2),ES:(0x62,0x63),JA:(0x7c,0x82)}      # the rolling texts of the ending: their x is not used
COUNT={EN:0xa7,ES:0x7c,JA:0x86}
NAME={EN:'en',ES:'es',JA:'ja'}
def entry_at(tab,i):return tab+struct.unpack_from('>H',rom,tab+2*i)[0]
def lines8(at):
    out=[]
    while True:
        x,y,colour=rom[at],rom[at+1],rom[at+2];start=at;at+=3;s=b''
        while rom[at] not in (0xff,0x2f):s+=bytes([rom[at]]);at+=1
        out.append(dict(at=start,x=x,y=y,colour=colour,text=s))
        if rom[at]==0x2f:at+=1
        if rom[at]==0xff:return out,at+1
def width8(s):return sum(1 for c in s if c not in b'#+&%')       # marks that go with the next letter
def span8(l):
    s=l['text'];lead=len(s)-len(s.lstrip(b' '));t=s.rstrip(b' ')
    return (l['x']+lead,l['x']+width8(t)-1) if t.strip() else None
def glyph_cells(g):                                              # saturn/punisher_lang_code.h, lang_cell_ja
    if g in (0x144,0x14a,0x264,0x8ea,0x8ec,0x9e5):return 1
    if g in (0x9a2,0x9c2):return 3
    return 2
def lines16(at):
    out=[]
    while True:
        x,y,colour=rom[at],rom[at+1],struct.unpack_from('>H',rom,at+2)[0];start=at;at+=4;g=[]
        while struct.unpack_from('>H',rom,at)[0] not in (0xffff,0x2f):g.append(struct.unpack_from('>H',rom,at)[0]);at+=2
        out.append(dict(at=start,x=x,y=y,colour=colour,glyphs=g))
        if struct.unpack_from('>H',rom,at)[0]==0x2f:at+=2
        if struct.unpack_from('>H',rom,at)[0]==0xffff:return out,at+2
def span16(l):return (l['x'],l['x']+sum(map(glyph_cells,l['glyphs']))-1) if l['glyphs'] else None
patches=[]          # (address, [bytes for English, Spanish, Japanese])
def same(at,data):patches.append((at,[bytes(data)]*3))
report=[]
for tab in (EN,ES,JA):
    for i in range(COUNT[tab]):
        if i in ROLL[tab]:continue
        at=entry_at(tab,i)
        ls,end=(lines16 if tab==JA else lines8)(at)
        spans=[(l,(span16 if tab==JA else span8)(l)) for l in ls]
        spans=[(l,s) for l,s in spans if s]
        if not spans or any(l['x']>47 or l['y']>31 for l,s in spans):continue
        low=min(s[0] for l,s in spans);high=max(s[1] for l,s in spans)
        if low>=FIRST and high<=LAST:continue
        widest=max(s[1]-s[0]+1 for l,s in spans)
        if widest<=LAST-FIRST+1 and high-low<=LAST-FIRST:
            move=FIRST-low if low<FIRST else LAST-high                     # cells to the right (negative: left)
            for l in ls:same(l['at'],[l['x']+move])
            report.append('%s %02x moved %+d cells (%d lines, columns %d-%d)'%(NAME[tab],i,move,len(ls),low,high))
            continue
        # A line that does not fit in 44 cells: only known for the 8-bit tables.
        assert tab==ES,(NAME[tab],hex(i))
        pitch=ls[1]['y']-ls[0]['y'];new=[]
        for l in ls:
            words=l['text'].split(b' ');line=b''
            for word in words:
                trial=line+b' '+word if line else word
                if width8(trial)>LAST-FIRST+1:new.append(line);line=word
                else:line=trial
            new.append(line)
        y=ls[-1]['y']-pitch*(len(new)-1);assert y>=0
        data=b'/'.join(bytes([FIRST,y+pitch*k,ls[0]['colour']])+line for k,line in enumerate(new))+b'\xff'
        assert len(data)>end-at
        # Spanish only: over the first Japanese texts, and the table entry points there.
        home=entry_at(JA,0);assert home+len(data)<=entry_at(JA,COUNT[JA]-1) and -0x8000<=home-tab<0
        patches.append((home,[rom[home:home+len(data)],data,rom[home:home+len(data)]]))
        word=struct.pack('>H',(home-tab)&0xffff)
        patches.append((tab+2*i,[rom[tab+2*i:tab+2*i+2],word,rom[tab+2*i:tab+2*i+2]]))
        report.append('%s %02x cut again: %d lines -> %d, at %06x (%d bytes): %s'%(NAME[tab],i,len(ls),len(new),home,len(data),b' / '.join(new).decode('latin1')))
for line in report:print(line)
print(len(report),'texts,',len(patches),'changes,',sum(len(d[0]) for at,d in patches),'bytes')
if a.out:
    out=['/* Generated by tools/text_fit.py from the World program: the texts that start or end outside the Saturn',
         ' * picture, moved in (tools/text_fit.py says how). Same form as saturn/punisher_lang_data.h. */',
         '#ifndef PUNISHER_TEXTFIT_DATA_H','#define PUNISHER_TEXTFIT_DATA_H']
    for n,(at,data) in enumerate(patches):
        for k in range(3):
            if k and data[k]==data[0]:continue
            out.append('static const unsigned char punisher_textfit_%u_%u[]={%s};'%(n,k,','.join('0x%02x'%b for b in data[k])))
    out.append('static const struct{unsigned at;unsigned short bytes;const unsigned char *text[3];}punisher_textfit_patch[]={')
    for n,(at,data) in enumerate(patches):
        out.append('    {0x%06x,%u,{%s}},'%(at,len(data[0]),','.join('punisher_textfit_%u_%u'%(n,k if data[k]!=data[0] else 0) for k in range(3))))
    out+=['};','#endif','']
    a.out.write_text('\n'.join(out),encoding='ascii',newline='\n')
