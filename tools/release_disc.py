"""The disc in release form, as Captain Commando's: Redump style names and layout.

  python tools/release_disc.py --cue BUILD.cue --out DIR [--title "The Punisher (v1.0)"]

BUILD.cue: what tools/build_boot.py leaves (Track 01 as a MODE1/2048 .iso, audio tracks with a PREGAP line).
DIR gets  TITLE.cue  and  TITLE (Track 01).bin ... (Track NN).bin :
  Track 01  MODE1/2352: every sector with its sync, header (time from LBA + 150, mode 1), EDC and ECC;
  audio     each file begins with its 2 seconds of pregap (silence): INDEX 00 00:00:00, INDEX 01 00:02:00.
Every audio track has a pregap here (BUILD.cue gives one to the first only): tracks begin 2 s later each. The cue uses CR LF.
"""
import argparse,re,zlib
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cue',required=True,type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--title',default='The Punisher (v1.0)')
a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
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
files=re.findall(r'FILE "([^"]+)" BINARY\s+TRACK (\d+) (\S+)((?:\s+(?:PREGAP|INDEX) [^\n]*)*)',a.cue.read_text())
assert files and files[0][2]=='MODE1/2048',files[:1]
cue='';total=0
for name,number,kind,rest in files:
    src=(a.cue.parent/name).read_bytes();out=f'{a.title} (Track {int(number):02d}).bin'
    if kind=='MODE1/2048':
        assert len(src)%2048==0;data=b''.join(sector(l,src[l*2048:l*2048+2048]) for l in range(len(src)//2048))
        cue+=f'FILE "{out}" BINARY\r\n  TRACK {int(number):02d} MODE1/2352\r\n    INDEX 01 00:00:00\r\n'
    else:
        assert kind=='AUDIO' and len(src)%2352==0,(name,rest);data=bytes(150*2352)+src   # every audio track gets its pregap
        cue+=f'FILE "{out}" BINARY\r\n  TRACK {int(number):02d} AUDIO\r\n    INDEX 00 00:00:00\r\n    INDEX 01 00:02:00\r\n'
    (a.out/out).write_bytes(data);total+=len(data);print(out,len(data),f'{zlib.crc32(data)&0xffffffff:08x}')
(a.out/(a.title+'.cue')).write_bytes(cue.encode('ascii'));print(len(files),'tracks',total,'bytes',f'{total/2352/75/60:.1f} min')
