"""Linear 68000 disassembly of program ranges: dis_range.py PROGRAM START-END [START-END...] (hex)."""
import sys,capstone
rom=open(sys.argv[1],'rb').read()
md=capstone.Cs(capstone.CS_ARCH_M68K,capstone.CS_MODE_M68K_000|capstone.CS_MODE_BIG_ENDIAN)
for span in sys.argv[2:]:
    a,b=(int(x,16) for x in span.split('-'))
    while a<b:
        i=next(md.disasm(rom[a:a+12],a,1),None)
        if i is None:print(f'{a:06x} dc.w ${rom[a]<<8|rom[a+1]:04x}');a+=2;continue
        print(f'{a:06x} {i.mnemonic} {i.op_str}');a+=i.size
    print()
