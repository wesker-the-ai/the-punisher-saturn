"""Opt-in logical JSR/BSR/RTS and full flag boundaries for the private lifter.

Installed into a prepared adapter; contains no upstream or ROM code.
The verified queue allocator may skip one caller. Other modified returns
are diagnosed instead of guessing a C continuation.
"""
import re


def install(g):
    original_emit=g['emit'];original_uses=g['uses_defs']
    original_operand=g['Operand']
    all_flags=set('zncvx')

    class Operand(original_operand):
        def __init__(self,fn,text,size):
            super().__init__(fn,text,size)
            match=re.fullmatch(r'\$([0-9a-f]+)\.([wl])',text)
            if match:
                value=int(match[1],16)
                if match[2]=='w' and value&0x8000:value|=0xffff0000
                # Address registers retain 32 bits even on a 24-bit bus.
                # Keep const as the upstream bus address for memory folding.
                self.addr=f'0x{value&0xffffffff:x}u'

    def uses_defs(i):
        uses,defs=original_uses(i)
        # Conservative at every boundary: native suspension may inspect SR.
        return uses|all_flags,defs

    def emit(fn,a,i,m,sz,live,ccret,entry):
        if m=='rts':
            sp=fn.reg('a7')
            return f'punisher_lift_return_pc=RD32({sp});{sp}+=4;CCOUT();return;'
        if m in ('jsr','bsr'):
            ops=g['split_ops'](i.op_str);nxt=a+i.size;sp=fn.reg('a7')
            # Capstone already resolves the PC displacement to an absolute
            # base. Operand applies the signed word index before A7 changes.
            # Enable brief word data indices; other forms remain unsupported.
            if '(pc,' in i.op_str and not re.fullmatch(r'\$[0-9a-f]+\(pc,\s*d[0-7]\.w\)',ops[0]):
                g['ABORTS'].add(a);g['unh']['strict_indexed_call']+=1
                return f'UNHANDLED(0x{a:x});return;'
            target=g['cfg'].hexval(ops[0]) if re.fullmatch(r'\$[0-9a-f]+(\.[lw]|\(pc\))?',ops[0]) else None
            prefix=''
            if target is not None:
                invoke=f'f_{target:x}();'
            else:
                operand=g['Operand'](fn,ops[0],4)
                # Evaluate the effective address before changing A7.
                prefix=''.join(operand.pre)+f'u32 call_target={operand.addr};'
                invoke='DISPATCH(call_target);'
            # ROM 4E4E discards its own return address and returns from the
            # caller when the queue is full. Unwind exactly that C frame;
            # its caller still verifies the resulting continuation PC.
            unwind=f'if({sp}==call_sp+4u)return;' if target==0x4e24 else ''
            # Enemy helper 357AC can discard its caller at 357EA, then
            # RTS through the caller's saved return. Require both the
            # exact stack movement and the actual outer return slot.
            if target==0x357ac:
                unwind=f'if({sp}==call_sp+4u&&punisher_lift_return_pc==RD32(call_sp))return;'
            return ('{'+prefix+f'u32 call_sp={sp};{sp}-=4;WR32({sp},0x{nxt:x}u);CCOUT();'+invoke+
                f'CCAFTER();if(punisher_lift_return_pc!=0x{nxt:x}u)'+
                '{'+unwind+'BADJUMP(punisher_lift_return_pc);return;}}')
        if m=='jmp' and re.fullmatch(r'\(a[0-7]\)',i.op_str):
            register=fn.reg(i.op_str[1:3])
            continuation=g.get('D',{}).get('pea_returns',{}).get(f'{a:x}')
            if continuation is not None:
                target=int(continuation,16)
                return (f'CCOUT();DISPATCH({register});CCAFTER();'
                    f'if(punisher_lift_return_pc!=0x{target:x}u){{BADJUMP(punisher_lift_return_pc);return;}}'
                    f'CCOUT();f_{target:x}();CCAFTER();return;')
            return f'CCOUT();DISPATCH({register});CCAFTER();return;'
        if m=='jmp' and '(pc,' in i.op_str:
            ops=g['split_ops'](i.op_str)
            if not re.fullmatch(r'\$[0-9a-f]+\(pc,\s*d[0-7]\.w\)',ops[0]):
                g['ABORTS'].add(a);g['unh']['strict_indexed_jump']+=1
                return f'UNHANDLED(0x{a:x});return;'
            operand=g['Operand'](fn,ops[0],4)
            return ''.join(operand.pre)+f'CCOUT();DISPATCH({operand.addr});CCAFTER();return;'
        if m=='jmp' and re.fullmatch(r'(?:-?\$[0-9a-f]+)?\(a[0-7],\s*d[0-7]\.w\)',i.op_str):
            operand=g['Operand'](fn,i.op_str,4)
            # A brief indexed tail jump has the same flag boundary as JMP (An).
            return ''.join(operand.pre)+f'CCOUT();DISPATCH({operand.addr});CCAFTER();return;'
        # Full flags even when the immediate successor does not branch.
        return original_emit(fn,a,i,m,sz,all_flags,ccret,entry)

    g['uses_defs']=uses_defs;g['emit']=emit;g['Operand']=Operand
    # The 68000 permits longwords aligned to two bytes; SH-2 requires four.
    # In particular the original task USP ends in ...4A. Volatile byte
    # accesses prevent GCC from merging these into unaligned MOV.L.
    g['HEADER']+='''
extern u32 punisher_lift_return_pc;
static inline u32 punisher_read32(const volatile u8 *p) {
    return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];
}
static inline void punisher_write32(volatile u8 *p,u32 v) {
    p[0]=(u8)(v>>24);p[1]=(u8)(v>>16);p[2]=(u8)(v>>8);p[3]=(u8)v;
}
#undef RD32
#undef WR32
#undef RAM32
#undef RAMW32
#undef OP32
#undef OP8
#undef OP16
#undef ROM32
#undef ROM8
#undef ROM16
static inline u32 punisher_page_read32(u32 a) {
    if((a&0xffffu)<=0xfffcu)return punisher_read32(PAGE[(a>>16)&255]+(a&65535));
    u32 v=0;unsigned i;
    for(i=0;i<4;i++,a++)v=(v<<8)|*(volatile u8*)(PAGE[(a>>16)&255]+(a&65535));
    return v;
}
static inline void punisher_page_write32(u32 a,u32 v) {
    if((a&0xffffu)<=0xfffcu){punisher_write32(PAGE[(a>>16)&255]+(a&65535),v);return;}
    unsigned i;
    for(i=0;i<4;i++,a++)*(volatile u8*)(PAGE[(a>>16)&255]+(a&65535))=(u8)(v>>(24-i*8));
}
#define RD32(a) punisher_page_read32((u32)(a))
#define WR32(a,v) punisher_page_write32((u32)(a),(v))
#define RAM32(o) punisher_read32(RAMB+(o))
#define RAMW32(o,v) punisher_write32(RAMB+(o),(v))
#define OP8(a) RD8(a)
#define OP16(a) RD16(a)
#define OP32(a) punisher_page_read32((u32)(a))
#define ROM8(o) RD8(o)
#define ROM16(o) RD16(o)
#define ROM32(o) punisher_page_read32((u32)(o))
'''
