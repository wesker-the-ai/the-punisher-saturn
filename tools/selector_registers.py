"""Decode the fixed 4bpp/8x8/2-word VDP2 format used by this renderer.
Checks register shadow output, not physical fetch timing or GPU execution.
"""
import struct
def decode(data,bank):
 assert len(data)==288 and bank in [0,1]
 u16=lambda at:struct.unpack_from('>H',data,at)[0]
 u32=lambda at:struct.unpack_from('>I',data,at)[0]
 assert (u16(0x0e)>>12)&3==1,'CRAM mode must be 2048-colour RGB555'
 assert (u16(0x0e)>>8)&3==3,'Both VRAM halves must be partitioned'
 assert u16(0x28)==u16(0x2a)==u16(0x3a)==0,'Need 4bpp, 8x8, cell mode, 1x1 planes'
 assert all(u16(at)==0 for at in [0x30,0x32,0x34,0x36]),'Need 2-word names without supplements'
 assert u16(0x20)&~15==0,'Only four transparent normal screens supported'
 pages=[];offsets=u16(0x3c)
 for layer in range(4):
  values=[]
  for at in [0x40+layer*4,0x42+layer*4]:
   for shift in [0,8]:
    number=(u16(at)>>shift)&63
    # 2-word 8x8 names => 16 KiB/page. Normal-map offset supplies the
    # higher page bits; VRAM is physically 512 KiB, so unused address bits
    # from libyaul's CPU-address aliases are discarded by the memory bus.
    values.append(((((offsets>>(layer*4))&7)*64+number)*0x4000)&0x7ffff)
  assert values==[bank*0x40000+0x20000+layer*0x4000]*4,('Map page address',layer,values)
  pages.append(values[0])
 x=[u16(0x70)<<16,u16(0x80)<<16,u16(0x90)<<16,u16(0x94)<<16]
 y=[u16(0x74)<<16,u16(0x84)<<16,u16(0x92)<<16,u16(0x96)<<16]
 assert all(u16(at)==0 for at in [0x72,0x76,0x82,0x86]),'Unexpected fractional scroll'
 assert all(u32(at)==0x10000 for at in [0x78,0x7c,0x88,0x8c]),'Need unit scale'
 assert u16(0x9a)==0x200,'NBG1 horizontal line scroll every line; other scroll effects disabled'
 lines=(u32(0xa4)&0x3ffff)*2;back=(u32(0xac)&0x3ffff)*2
 assert lines==bank*0x40000+0x10000 and back==bank*0x40000+0x107fe
 assert not u32(0xac)&0x80000000,'Back colour must be constant, not per-line'
 assert u16(0xf8)==0x0307 and u16(0xfa)==0x0604 and u16(0xf0)&7==5,'Wrong screen/sprite priorities'
 assert all(u16(at)==0 for at in [0x22,0xd0,0xd2,0xd4,0xd6,0xe8,0xea,0xec,0xee,0x110]),'Unexpected mosaic/window/colour effects'
 cycles=[]
 for physical in range(4):
  value=u32(0x10+physical*4);expected=0xeeee4567 if physical==bank*2 else 0x0123eeee if physical==bank*2+1 else 0xeeeeeeee
  assert value==expected,('SDK cycle pattern',physical,hex(value),hex(expected));cycles.append(f'{value:08x}')
 return dict(enabled_mask=u16(0x20),scroll_x=x,scroll_y=y,maps=pages,lines=lines,back=back,cycles=cycles,map_offset_register=offsets)
