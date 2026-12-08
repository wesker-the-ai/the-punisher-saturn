"""Minimal ISO9660 level-1 writer for one boot program and text notices.
No audio, multisession or general filesystem support. IP occupies system area.
"""
import struct
from pathlib import Path
def both16(v):return struct.pack('<H',v)+struct.pack('>H',v)
def both32(v):return struct.pack('<I',v)+struct.pack('>I',v)
def record(name,lba,size,directory=False):
 n=bytes(name);length=33+len(n)+(len(n)%2==0)
 return bytes([length,0])+both32(lba)+both32(size)+bytes([126,12,1,0,0,0,0,2 if directory else 0,0,0])+both16(1)+bytes([len(n)])+n+bytes(length-33-len(n))
def make_iso(directory,ip_path,destination,volume=b'PUNISHER_PREVIEW',label=b'PUNISHER PRIVATE SPRITE REPLAY'):
 files=sorted(Path(directory).iterdir(),key=lambda p:p.name.upper());assert files[0].name=='A.BIN'
 ip=Path(ip_path).read_bytes();assert len(ip)<=32768 and ip[:16]==b'SEGA SEGASATURN '
 lba=21;entries=[]
 for f in files:
  assert f.is_file();data=f.read_bytes();entries.append((f.name.upper().encode()+b';1',lba,data));lba+=(len(data)+2047)//2048
 sectors=lba+150;image=bytearray(sectors*2048);image[:len(ip)]=ip
 pvd=bytearray(2048);pvd[:7]=b'\x01CD001\x01';pvd[8:40]=b'SEGA SEGASATURN'.ljust(32);pvd[40:72]=volume.ljust(32)
 pvd[80:88]=both32(sectors);pvd[120:124]=both16(1);pvd[124:128]=both16(1);pvd[128:132]=both16(2048);pvd[132:140]=both32(10)
 pvd[140:144]=struct.pack('<I',18);pvd[148:152]=struct.pack('>I',19);pvd[156:190]=record(b'\0',20,2048,True)
 for at in [190,318,446,574]:pvd[at:at+128]=label.ljust(128)
 for at in [813,830,847,864]:pvd[at:at+17]=b'2026120100000000\0'
 pvd[881]=1;image[16*2048:17*2048]=pvd;image[17*2048:17*2048+7]=b'\xffCD001\x01'
 image[18*2048:18*2048+10]=b'\x01\0'+struct.pack('<IH',20,1)+b'\0\0'
 image[19*2048:19*2048+10]=b'\x01\0'+struct.pack('>IH',20,1)+b'\0\0'
 listing=record(b'\0',20,2048,True)+record(b'\x01',20,2048,True)
 for name,start,data in entries:
  listing+=record(name,start,len(data));image[start*2048:start*2048+len(data)]=data
 assert len(listing)<=2048;image[20*2048:20*2048+len(listing)]=listing
 Path(destination).write_bytes(image)
 return {'sectors':sectors,'first_file_lba':21,'first_file_bytes':len(entries[0][2])}
