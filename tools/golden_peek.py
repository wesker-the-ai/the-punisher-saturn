"""Print chosen work-RAM words of a golden at regular IRQ intervals.

golden_peek.py GOLDEN.bin EVERY ADDR[:BYTES] ...   (addresses hex, e.g. ff8e88:2)
Used to see what a recorded route actually did (player position, scroll...).
"""
import struct,sys
data=open(sys.argv[1],'rb').read();every=int(sys.argv[2])
fields=[(int(x.split(':')[0],16),int(x.split(':')[1]) if ':' in x else 2) for x in sys.argv[3:]]
ram=bytearray(0x40000);p=0;n=0
while p<len(data):
    assert data[p:p+4]==b'VBLK';irq,=struct.unpack('>I',data[p+4:p+8]);pc,=struct.unpack('>I',data[p+8:p+12])
    runs,=struct.unpack('>I',data[p+72:p+76]);p+=76
    for _ in range(runs):
        first,words=struct.unpack('>HH',data[p:p+4]);p+=4
        ram[first*4:(first+words)*4]=data[p:p+words*4];p+=words*4
    if n%every==0:
        print(f'irq {irq:5d} pc {pc:06x}',' '.join(f'{a:06x}={ram[(a&0xffff):(a&0xffff)+b].hex()}' for a,b in fields))
    n+=1
print('records',n)
