"""How the arcade shares its voices among the effects, read by running its sound program in our model of the board
(tools/host/sound_board.c): the fixed tracks (voices of its chip) each effect takes, its priority, and how long.

  python tools/sound_voices.py --pack DIR [--pack DIR...] --board sound_board.exe --program ps_q.5k
      --samples qsound.samples.bin --dsp dl-1425.bin --out saturn/punisher_voices_data.h

--pack: directories of tools/sound_regen.py (SNDn.BIN and recipe.json); every effect in them gets a row.

An effect asked for with byte 6 = 7 also takes the track after each of its own (the 15th is followed by the 0th): it
sounds twice, 3 dB louder. The last bit of a row says that its clip was made that way."""
import argparse,json,math,os,struct,subprocess,tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument('--pack',required=True,type=Path,action='append')
for n in ('board','program','samples','dsp','out'):p.add_argument('--'+n,required=True,type=Path)
a=p.parse_args()

made={}                                   # code -> the clip was made with byte 6 = 7
for d in a.pack:
    recipe=json.loads((d/'recipe.json').read_text())
    for name,image in recipe['images'].items():
        b=(d/name).read_bytes();count,=struct.unpack_from('>H',b,0x26);clip={c['dst']:recipe['clips'][c['clip']] for c in image['clips']}
        for i in range(count):             # the clip whose samples the row plays (twin effects share them)
            code,_,_,_,_,at,_,_=struct.unpack_from('>HBBHHIHH',b,0x30+16*i);seven=clip[at]['packet'][2]==7
            if made.setdefault(code,seven)!=seven:raise SystemExit(f'{code:04x}: clips made with different values of byte 6')

def tracks(code,seven):
    """{track: (priority, seconds until the program lets go of it or None)} for the code"""
    with tempfile.TemporaryDirectory() as t:
        f=os.path.join(t,'tracks.txt')
        subprocess.run([str(a.board.resolve()),'--program',str(a.program),'--samples',str(a.samples),'--dsp',str(a.dsp),'--boot','2','--code',f'{code:04x}','--bytes',f'0 0 {seven} 10 0 0 0 0 0','--seconds','9' if not seven else '0.05','--tracks',f],check=True,capture_output=True)
        out={}
        for line in open(f):
            at,track,_,priority=line.split()
            if float(at)<0:continue
            if int(priority):out.setdefault(int(track),[int(priority),None])
            elif out.get(int(track),[0,0])[1] is None:out[int(track)][1]=float(at)
    return out
codes=sorted(made)
with ThreadPoolExecutor(8) as ex:plain=dict(zip(codes,ex.map(lambda c:tracks(c,0),codes)));twice=dict(zip(codes,ex.map(lambda c:tracks(c,7),codes)))
rows=[]
for c in codes:
    level={v[0] for v in plain[c].values()}
    if len(level)!=1:raise SystemExit(f'{c:04x}: no track, or tracks of different priority: {plain[c]}')
    mask=sum(1<<t for t in plain[c]);double=(mask|mask<<1|mask>>15)&0xffff
    if sum(1<<t for t in twice[c])!=double or {v[0] for v in twice[c].values()}!=level:raise SystemExit(f'{c:04x}: byte 6 = 7 does not take the next tracks: {twice[c]}')
    ends=[v[1] for v in plain[c].values()]
    rows.append((c,mask,level.pop()<<8|made[c],0xffff if None in ends else math.ceil(max(ends)*60)))
text='''/* Written by tools/sound_voices.py from the arcade's sound program. A row per effect: its code, the tracks it takes
 * (bit n: voice n of the arcade's chip), its priority in the high byte, and for how many sixtieths of a second it holds
 * them (0xffff: until it is stopped); the last bit of the third says that its clip was made as the game asks for it with
 * byte 6 = 7 (also on the track after each of its own, 3 dB louder). */
#define PUNISHER_VOICE_ROWS %du
static const uint16_t punisher_voice_rows[PUNISHER_VOICE_ROWS][4] PUNISHER_VOICE_ATTR={
%s};
'''%(len(rows),''.join('    '+''.join('{0x%04x,0x%04x,0x%04x,%d},'%r for r in rows[i:i+5])+'\n' for i in range(0,len(rows),5)))
a.out.write_bytes(text.encode())
print(f'{len(rows)} effects, priorities',dict(sorted((v,sum(r[2]>>8==v for r in rows)) for v in {r[2]>>8 for r in rows})),'made with byte 6 = 7:',sum(made.values()))
