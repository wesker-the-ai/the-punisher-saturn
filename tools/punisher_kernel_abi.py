"""Whole-program boundaries for the private lifter: kernel entry, traps, SR.

Installed after punisher_call_abi. The arcade's task kernel (0x884..0xa63)
is supplied natively: the scanner cannot be lifted because it enters tasks
with RTE and user stacks. Lifted code reaches it through three doors only:

  0x884            fall into the scanner            -> punisher_kernel()
  trap #n          create/exit/cancel/sleep/yieldÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€šÃ‚Â¦  -> punisher_trap(n, return_pc)
  SR operations    interrupt mask and mode          -> punisher_sr_*()

Flags are materialised (CCOUT) before each door and reloaded after it,
because the kernel saves and restores the task's SR. Contains no ROM code.
"""
import re

KERNEL_ENTRY=0x884
# Callees that add to their own return address (addq.l #n,(a7)) so the
# caller skips the instruction after the call. One site in the whole map.
# Listed only so the skipped-to address becomes a function entry.
SKIP_RETURN={0x9c8a0:6}


def install(g):
    previous=g['emit']

    def immediate(text):
        match=re.fullmatch(r'#\$?(-?[0-9a-f]+)',text.strip())
        return int(match[1],16) if match else None

    def emit(fn,a,i,m,sz,live,ccret,entry):
        ops=g['split_ops'](i.op_str) if i.op_str else []
        if a==KERNEL_ENTRY:
            return 'CCOUT();punisher_kernel();return;'
        if m=='trap':
            return f'CCOUT();punisher_trap({immediate(ops[0])},0x{a+i.size:x}u);CCAFTER();'
        if m=='rte':
            return 'CCOUT();return;'
        if m=='stop':
            return f'CCOUT();punisher_stop(0x{immediate(ops[0]):x}u,0x{a+i.size:x}u);CCAFTER();'
        if m=='reset':
            return ''
        if m in ('move','andi','ori','eori') and len(ops)==2 and ops[1]=='sr':
            value=immediate(ops[0])
            if value is None:
                operand=g['Operand'](fn,ops[0],2)
                return ''.join(operand.pre)+f'CCOUT();punisher_sr_write({operand.read()});CCAFTER();'
            call={'move':'punisher_sr_write','andi':'punisher_sr_and','ori':'punisher_sr_or','eori':'punisher_sr_eor'}[m]
            return f'CCOUT();{call}(0x{value&0xffff:x}u);CCAFTER();'
        if m=='move' and len(ops)==2 and ops[0]=='sr':
            operand=g['Operand'](fn,ops[1],2)
            return 'CCOUT();'+''.join(operand.pre)+operand.write('punisher_sr_read()')
        text=previous(fn,a,i,m,sz,live,ccret,entry)
        if m in ('jsr','bsr') and 'call_sp' in text:
            # General return rule. The callee's RTS left the real continuation
            # in punisher_lift_return_pc. When it is not the instruction after
            # the call, the stack says which case it is:
            #   A7 == call_sp+4  the callee dropped its own return address and
            #                    returned to this function's caller: unwind one
            #                    C frame; that caller checks the PC itself.
            #   A7 == call_sp    the callee changed its return address (e.g.
            #                    addq.l #6,(a7)): continue there as a tail.
            #   A7 <  call_sp    the callee pushed a return itself (pea) and
            #                    our own return is still stacked: run the pushed
            #                    continuation and check again.
            # An address that is not a pushed continuation stops in f_dispatch_ret.
            # The rule itself is the shared routine punisher_ret (emitted once
            # by punisher_flags_abi); the call site only tests the common case.
            sp=fn.reg('a7');nxt=a+i.size
            rule=f'if(punisher_lift_return_pc!=0x{nxt:x}u&&punisher_ret(call_sp,0x{nxt:x}u))return;CCAFTER();}}'
            text,count=re.subn(r'CCAFTER\(\);if\(punisher_lift_return_pc!=0x[0-9a-f]+u\)\{.*BADJUMP\(punisher_lift_return_pc\);return;\}\}$',lambda _:rule,text)
            assert count==1,text
        # A 68000 Scc or CLR on memory reads the address before writing it.
        # MAME logs that read on I/O, so the host check must perform it too.
        if (m=='clr' or (m[0]=='s' and m[1:] in g['COND'])) and len(ops)==1 and not re.fullmatch(r'[da][0-7]',ops[0]):
            operand=g['Operand'](fn,ops[0],sz or 1)
            if not operand.pre:text=f'HOSTREAD({operand.read()});'+text
        return text

    # pea RET(pc) followed (within four instructions) by jmp (An): the callee's
    # RTS continues at RET. punisher_call_abi reads this table.
    cfg=g['cfg'];seen=g['SEEN'];returns=g['D'].setdefault('pea_returns',{})
    for a in sorted(seen):
        i=cfg.insn(a)
        match=re.fullmatch(r'\$([0-9a-f]+)\(pc\)',i.op_str.strip()) if i.mnemonic.startswith('pea') else None
        if not match or int(match[1],16) not in seen:continue
        b=a+i.size
        for _ in range(4):
            j=cfg.insn(b) if b in seen else None
            if j is None:break
            if j.mnemonic.startswith('jmp') and re.fullmatch(r'\(a[0-7]\)',j.op_str.strip()):
                returns.setdefault(f'{b:x}',match[1]);break
            b+=j.size
    for a in sorted(seen):
        i=cfg.insn(a)
        if i.mnemonic.split('.')[0] in ('jsr','bsr') and re.fullmatch(r'\$[0-9a-f]+(\.[lw]|\(pc\))?',i.op_str.strip()) and cfg.hexval(i.op_str) in SKIP_RETURN:
            skip=a+i.size+SKIP_RETURN[cfg.hexval(i.op_str)]
            assert skip in seen,hex(skip)
            g['FUNCS'].add(skip)
    g['emit']=emit;g['SKIP_RETURN']=SKIP_RETURN
    g['HEADER']+='''
extern void punisher_kernel(void);
extern void punisher_trap(int,u32);
extern void punisher_stop(u32,u32);
extern void punisher_sr_write(u32),punisher_sr_and(u32),punisher_sr_or(u32),punisher_sr_eor(u32);
extern u32 punisher_sr_read(void);
#ifdef HOST
#define HOSTREAD(x) ((void)(x))
#else
#define HOSTREAD(x)
#endif
#ifdef HOST
/* Host check only: accesses through registers may reach board I/O too. */
#define HOST_IO(a) ((((u32)(a)>>16)&0xff)==0x80||(((u32)(a)>>16)&0xff)==0xf1)
static inline u32 host_rd8(u32 a){return HOST_IO(a)?IOR8(a&0xffffff)&0xff:*PB(a);}
static inline u32 host_rd16(u32 a){return HOST_IO(a)?IOR16(a&0xffffff)&0xffff:be16r(PB(a));}
static inline u32 host_rd32(u32 a){return HOST_IO(a)?IOR32(a&0xffffff):punisher_page_read32(a);}
static inline void host_wr8(u32 a,u32 v){if(HOST_IO(a))IOW8(a&0xffffff,v);else *PB(a)=(u8)v;}
static inline void host_wr16(u32 a,u32 v){if(HOST_IO(a))IOW16(a&0xffffff,v);else be16w(PB(a),v);}
static inline void host_wr32(u32 a,u32 v){if(HOST_IO(a))IOW32(a&0xffffff,v);else punisher_page_write32(a,v);}
#undef RD8
#undef RD16
#undef RD32
#undef WR8
#undef WR16
#undef WR32
#define RD8(a) ((u8)host_rd8((u32)(a)))
#define RD16(a) ((u16)host_rd16((u32)(a)))
#define RD32(a) host_rd32((u32)(a))
#define WR8(a,v) host_wr8((u32)(a),(v))
#define WR16(a,v) host_wr16((u32)(a),(v))
#define WR32(a,v) host_wr32((u32)(a),(v))
#endif
'''
