"""Collect private ROM patches used by the bounded World layout loader."""
def collect(program, shared=False, demo=False):
    large=[0x400,0x480,0x80,0x100,0x580,0x600,0x180,0x200,0x500,0,
           0x1000,0x1080,0xb00,0xb80,0,0x1380,0x1300,0,0x800,0x880,0xc00,0xc80,0,0]
    if shared:large.extend([0xf00,0xf80])
    small=[0x200,0x220,0x100,0x120,0x20,0x40,0x180,0x1a0,0x60,0x80,0x140,0x160]
    if demo:
        large.extend([0x380,0x300]);small.extend([0xe0,0xc0])
    mapping={0xd:0,0xe:1,0xf:2,0x10:1};physical={};origins={}
    def add(address,count):
        for pos in range(address,address+count):
            if not 0<=pos<len(program):raise ValueError('ROM patch outside program')
            page=pos>>16
            if page not in mapping:raise ValueError(f'Unmapped page {page:x}')
            key=(mapping[page],pos&65535);value=program[pos]
            if key in physical and physical[key]!=value:raise ValueError(f'Physical cache collision {origins[key]:x}/{pos:x}')
            physical[key]=value;origins[key]=pos
    for offsets,table,data,side,stride in [(large,0xd563a,0xe563a,8,16),(small,0xf826a,0xfc26a,4,8)]:
        for offset in offsets:
            add(table+offset,side*side*2)
            for row in range(side):
                for col in range(side):
                    at=table+offset+row*2+col*stride
                    displacement=int.from_bytes(program[at:at+2],'big',signed=True)
                    add(data+displacement,16)
    if demo:
        for table,data,offset,side,stride,rows in [(0xd563a,0xe563a,0x28c,8,16,2),(0xf826a,0xfc26a,0xa6,4,8,1)]:
            add(table+offset,side*side*2)
            for row in range(rows):
                for col in range(side):
                    at=table+offset+row*2+col*stride
                    add(data+int.from_bytes(program[at:at+2],"big",signed=True),16)
    keys=sorted(physical);blob=bytearray();shadow=0;ranges=[];i=0
    while i<len(keys):
        buffer,start=keys[i];end=i+1
        while end<len(keys) and keys[end][0]==buffer and keys[end][1]==start+end-i:end+=1
        values=bytes(physical[key] for key in keys[i:end]);blob+=bytes([buffer])+start.to_bytes(2,'big')+len(values).to_bytes(2,'big')+values
        if buffer==2:shadow+=len(values)
        ranges.append(dict(buffer=buffer,offset=start,bytes=len(values)));i=end
    return bytes(blob),dict(payload_bytes=len(blob),shadow_bytes=shadow,large_calls=len(large),small_calls=len(small),map_write_bytes=len(large)*1024+len(small)*256,ranges=ranges,page10_buffer=1)
