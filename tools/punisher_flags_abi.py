"""Whole-program flag and stack analysis for the private lifter (size).

Installed last (after punisher_call_abi and punisher_kernel_abi). Replaces
lift(): the inherited boundary rule "all five flags are stored before and
reloaded after every call, jump and return" becomes "only the flags that
the other side can read". Contains no ROM code.

Sets, as bit masks z=1 n=2 c=4 v=8 x=16:

  IN[f]    flags f may read before writing them (f loads them on entry;
           every transfer into f stores them first)
  OUT[f]   flags that whoever continues after f's RTS may read (f stores
           them at RTS; the continuation loads what it needs)

HOW[f] says how a call to f can come back: normally, having dropped its
return address, having changed it, or with a continuation it pushed still
pending. It comes from following A7 through every path of f (anything not
understood counts as all four) and through what f calls and jumps to. A
call to a function that can only come back normally needs no return check,
and the flag constraints for the other three apply only where they can
happen.

Address-taken functions (INDIRECT) are the only ones the dispatcher may
select; pushed continuations (CONT) the only ones a return may select.
A target outside those sets stops in f_badjump instead of running with
flags nobody stored.

Under -DHOST every store poisons the flags it does not carry and every load
checks for the poison, so a flag read that the analysis did not foresee
stops the host check instead of passing silently.
"""
import re

BIT={'z':1,'n':2,'c':4,'v':8,'x':16};ALL=31


def mask(chars):
    return sum(BIT[c] for c in chars)


def install(g):
    cfg=g['cfg'];SEEN=g['SEEN'];FUNCS=g['FUNCS'];TABLES=g['TABLES'];D=g['D'];FLAGS_OF=g['FLAGS_OF']
    collect=g['collect'];split_ops=g['split_ops'];Fn=g['Fn'];stats=g['stats'];unh=g['unh'];ABORTS=g['ABORTS']
    import os
    KERNEL_ENTRY=0x884
    DIRECT=re.compile(r'\$[0-9a-f]+(\.[lw]|\(pc\))?')
    g['PUNISHER_EXACT_FLAGS']=True

    def base(i):
        return i.mnemonic.split('.')[0]

    def uses_defs(i):
        """Flags read and flags always written by the code emitted for i."""
        m=base(i);ops=i.op_str
        if m in ('move','andi','ori','eori') and ('sr' in ops or 'ccr' in ops):
            # An immediate move to CCR sets every flag and reads none.
            return (0 if m=='move' and re.fullmatch(r'#\$?[0-9a-f]+,\s*ccr',ops) else ALL),ALL
        use=0;defs=0
        if m[0] in 'bs' and m[1:] in FLAGS_OF:use=mask(FLAGS_OF[m[1:]])
        elif m.startswith('db') and m[2:] in FLAGS_OF:use=mask(FLAGS_OF[m[2:]])
        elif m in ('addx','subx','negx','roxl','roxr','abcd','sbcd','nbcd'):use=mask('xz')
        if m in ('move','moveq','and','andi','or','ori','eor','eori','not','clr','tst','ext','swap','mulu','muls','rol','ror'):
            defs=mask('zncv')
        elif m in ('divu','divs'):
            defs=mask('cv')                 # Z and N are left alone on overflow
        elif m in ('add','addi','addq','sub','subi','subq','neg'):
            defs=ALL
        elif m in ('addx','subx','negx'):
            defs=mask('ncvx')               # Z is sticky
        elif m in ('abcd','sbcd'):
            defs=mask('cx')
        elif m in ('lsl','lsr','asl','asr'):
            # X changes only when the count is not zero: certain for immediate and memory forms.
            parts=split_ops(ops)
            defs=ALL if len(parts)==1 or parts[0].startswith('#') else mask('zncv')
        elif m in ('roxl','roxr'):
            defs=mask('zncv')
        elif m in ('cmp','cmpi','cmpa','cmpm'):
            defs=mask('zncv')
        elif m in ('btst','bset','bclr','bchg'):
            defs=mask('z')
        if re.search(r',\s*a[0-7]$',ops) and not m.startswith('cmp'):
            defs=0
        return use,defs

    # ---- address-taken functions and pushed continuations ----
    cont=set();skip=set()
    for a in SEEN:
        i=cfg.insn(a);m=base(i);ops=i.op_str.replace(' ','')
        if m=='pea':
            t=re.fullmatch(r'\$([0-9a-f]+)(\(pc\)|\.[lw])',ops)
            if t and int(t[1],16) in FUNCS:cont.add(int(t[1],16))
        elif m=='move':
            t=re.fullmatch(r'#\$([0-9a-f]+),-\(a7\)',ops)
            if t and i.mnemonic.endswith('.l') and int(t[1],16) in FUNCS:cont.add(int(t[1],16))
        elif m in ('jsr','bsr') and DIRECT.fullmatch(ops) and cfg.hexval(ops) in g.get('SKIP_RETURN',{}):
            skip.add(a+i.size+g['SKIP_RETURN'][cfg.hexval(ops)])
    cont|={int(v,16) for v in D.get('pea_returns',{}).values()}
    skip&=FUNCS;cont=(cont|skip)&FUNCS;switch_tables=set();other_tables=set()
    # Tables of code pointers: instructions that name one, and those of them
    # that only feed the computed jump right after (a resolved site).
    table_users={};table_loose=set();literals=set()
    import struct
    def pointers_at(t0):
        return [struct.unpack('>I',cfg.OP[t0+4*k:t0+4*k+4])[0] for k in range(len(TABLES[t0]))]

    # ---- per-function structure ----
    class Info:
        pass
    infos={}

    def info(entry):
        if entry in infos:return infos[entry]
        f=Info();f.entry=entry;f.body,f.labels=collect(entry);f.order=sorted(f.body)
        f.succ={};f.kind={};f.tails={};f.callee={};f.ud={};f.carry={};f.cases={};f.site={}
        named={};last=None
        for a in f.order:
            i=f.body[a];m=base(i);ops=i.op_str.replace(' ','');nxt=a+i.size;succ=[nxt];kind='norm'
            if a==KERNEL_ENTRY:kind='kernel';succ=[]
            elif m=='rts':kind='rts';succ=[]
            elif m in ('rte','rtr'):kind='rte';succ=[]
            elif m=='bra':succ=[cfg.hexval(ops)]
            elif (m[0]=='b' and m[1:] in FLAGS_OF) or m.startswith('db'):succ=[cfg.hexval(ops.split(',')[-1]),nxt]
            elif m in ('jsr','bsr'):
                if DIRECT.fullmatch(ops):kind='call';f.callee[a]=cfg.hexval(ops)
                else:kind='icall'
            elif m=='jmp':
                succ=[];table=re.fullmatch(r'\$([0-9a-f]+)\(pc,(d[0-7])\.w\)',ops)
                if DIRECT.fullmatch(ops):succ=[cfg.hexval(ops)]
                elif table and int(table[1],16) in TABLES:
                    # Jump table: a switch inside the function, exact for the entries the map knows.
                    t0=int(table[1],16);first=cfg.insn(t0) if t0 in SEEN else None;cases=[];seen_off=set()
                    if first is not None and base(first) in ('bra','jmp'):
                        p=t0
                        for t in TABLES[t0]:cases.append((p-t0,t));p+=cfg.insn(p).size
                    else:cases=[(t-t0,t) for t in TABLES[t0]]
                    cases=[(off,t) for off,t in cases if not (off in seen_off or seen_off.add(off))]
                    kind='switch';f.cases[a]=(table[2],cases);succ=list(dict.fromkeys(t for _,t in cases));switch_tables.add(t0)
                elif re.fullmatch(r'\(a[0-7]\)',ops) and f'{a:x}' in D.get('pea_returns',{}):
                    kind='peajmp';f.callee[a]=int(D['pea_returns'][f'{a:x}'],16)
                else:kind='itail'
            elif m=='trap':kind='sys';f.carry[a]=ALL      # the kernel saves and restores SR: flags pass through
            elif m=='stop':kind='sys';f.carry[a]=0
            elif m in ('move','andi','ori','eori') and re.search(r',sr$',ops):
                # Flags that keep their value through the SR write; the rest are set by it.
                kind='sys';value=re.fullmatch(r'#\$?([0-9a-f]+),sr',ops)
                ccr=int(value[1],16) if value else 0
                keep={'move':0,'andi':ccr,'ori':~ccr,'eori':ALL}[m] if value else 0
                f.carry[a]=sum(bit for bit,sr_bit in ((1,4),(2,8),(4,1),(8,2),(16,16)) if keep&sr_bit)
            elif m=='move' and ops.startswith('sr,'):kind='srread'
            if kind in ('icall','itail') and (pc:=re.match(r'\$([0-9a-f]+)\(pc,',ops)):other_tables.add(int(pc[1],16))
            # Any way of naming a table's address (indexed, lea, absolute, immediate).
            for word in re.findall(r'\$([0-9a-f]+)',ops):
                literals.add(int(word,16))
                if int(word,16) in TABLES and kind not in ('call',) and not (m in ('bra','bsr') or m[0]=='b' and m[1:] in FLAGS_OF or m.startswith('db')):
                    if a in named:table_loose.add(named[a])
                    named[a]=int(word,16)
            # movea.l T(pc,dn.w),am straight into jsr/jmp (am): the targets are T's entries.
            through=re.fullmatch(r'\(a([0-7])\)',ops) if kind in ('icall','itail') else None
            if through and last is not None and last+f.body[last].size==a and a!=entry and a not in f.labels and last in named:
                load=re.fullmatch(r'\$[0-9a-f]+\(pc,(d[0-7])\.w\),a'+through[1],f.body[last].op_str.replace(' ',''))
                t0=named[last];targets=TABLES[t0]
                if load and f.body[last].mnemonic=='movea.l' and all(t in FUNCS for t in targets) and pointers_at(t0)==list(targets):
                    f.site[a]=(t0,load[1],len(targets),sorted(set(targets)));del named[last];table_users.setdefault(t0,set()).add(last)
            last=a
            f.kind[a]=kind;f.succ[a]=succ
            f.tails[a]=[s for s in succ if s not in f.body]
            f.ud[a]=uses_defs(i)
        table_loose.update(named.values())
        infos[entry]=f
        return f

    funcs=sorted(FUNCS)
    for entry in funcs:info(entry)
    # Address-taken functions: vectors, roots, code pointers loaded as
    # immediates, and tables reached through the dispatcher (not switches).
    indirect={int(k,16) for k in D['roots']}|{int(k,16) for k in D.get('leas',{})}|cont
    for t0,targets in TABLES.items():
        if t0 not in switch_tables or t0 in other_tables:indirect|=set(targets)
    indirect&=FUNCS
    # Generic: what a computed jump with no known table may select (pointers
    # kept in RAM, roots, continuations). The targets of a table that only
    # resolved sites use are reached from those sites alone; the dispatcher
    # enforces both sides (f_dispatch: generic only; a resolved site checks
    # its index against the table).
    def alone(t0):
        # Not the tail of a longer table (a code pointer right before it), and
        # no instruction names an address inside it.
        before=struct.unpack('>I',cfg.OP[t0-4:t0])[0]
        if not before&1 and before in SEEN:return False
        return not any(t0<x<t0+4*len(TABLES[t0]) for x in literals)
    private={t0 for t0 in table_users if t0 not in table_loose and t0 not in switch_tables and t0 not in other_tables and alone(t0)}
    generic={int(k,16) for k in D['roots']}|{int(k,16) for k in D.get('leas',{})}|cont
    for t0,targets in TABLES.items():
        if (t0 not in switch_tables or t0 in other_tables) and t0 not in private:generic|=set(targets)
    # A pointer to the function anywhere else in the ROM (another table the map
    # does not know, an immediate) may reach a computed jump with no known table.
    inside=set()
    for t0 in private:inside.update(range(t0,t0+4*len(TABLES[t0]),4))
    wanted={t for t0 in private for t in TABLES[t0]}-generic
    image=bytes(cfg.OP)
    for at in range(0,min(len(image),0x180000)-3,2):
        value=struct.unpack_from('>I',image,at)[0]
        if value in wanted and at not in inside:generic.add(value)
    if os.environ.get('PUNISHER_SITES','1')=='0':
        generic=set(indirect)
        for f in infos.values():f.site={}
    else:
        for f in infos.values():f.site={a:v for a,v in f.site.items() if v[0] in private}
    # Flags each function reads on entry by itself (nothing required after it
    # returns). A real handler reached through a pointer starts from flags
    # nobody set for it, so it reads none; the address-taken "functions" that
    # do are data decoded as code (rows of ori #n,ccr, addx, negx). They are
    # removed from the dispatcher: selecting one stops in f_badjump, which is
    # also what must happen with data. Whatever only they reach is not lifted.
    own={entry:0 for entry in funcs};own_live={}
    for _ in range(8):
        moved=False
        for entry in funcs:
            f=infos[entry];live=own_live[entry]={};again=True
            while again:
                again=False
                for a in reversed(f.order):
                    kind=f.kind[a];out=0
                    for s in f.succ[a]:out|=live.get(s,0) if s in f.body else own.get(s,0)
                    use,defs=f.ud[a]
                    if kind=='call':new=own.get(f.callee[a],0)
                    elif kind=='norm' or kind=='switch':new=use|(out&~defs)
                    else:new=0
                    if new!=live.get(a,0):live[a]=new;again=True
            if own[entry]!=live.get(entry,0):own[entry]=live.get(entry,0);moved=True
        if not moved:break
    dropped={entry for entry in indirect if own[entry]&~BIT['z']}
    assert not dropped&cont,sorted(dropped&cont)
    indirect-=dropped
    # The arcade's task kernel (0x888..0xaa5) is supplied natively: its trap
    # handlers and scanner are neither lifted nor selectable. Exception
    # handlers (they end in RTE) are entered by the runtime, never dispatched.
    native={entry for entry in funcs if KERNEL_ENTRY<entry<0xaa6}
    handlers={entry for entry in funcs if any(kind=='rte' for kind in infos[entry].kind.values())}
    handlers|={int(k,16) for k,v in D['roots'].items() if v.startswith('vec') and v!='vec1'}&set(funcs)
    handlers-=native
    indirect-=native|handlers;cont-=native;skip-=native
    reach=set();work=list(indirect|cont|handlers)
    while work:
        entry=work.pop()
        if entry in reach or entry not in infos:continue
        reach.add(entry);f=infos[entry]
        for a in f.order:work.extend(f.tails[a]);work.extend([f.callee[a]] if a in f.callee else [])
    generic&=indirect
    if os.environ.get('PUNISHER_FLAG_DEBUG'):
        import collections
        for name in ('call','icall','itail','peajmp','sys','srread','rts'):
            hits=[]
            for entry in sorted(reach):
                f=infos[entry]
                for a in f.order:
                    if f.kind[a]!=name:continue
                    out=0
                    for s in f.succ[a]:out|=own_live[entry].get(s,0) if s in f.body else own.get(s,0)
                    if out:hits.append((a,out))
            print(name,len(hits),collections.Counter(v for _,v in hits).most_common(8),' '.join(f'{a:x}:{v}' for a,v in [h for h in hits if h[1]&~1][:60]))
        print('own IN',' '.join(f'{e:x}:{own[e]}' for e in sorted(reach) if own[e]))
    stats['indirect_dropped']=len(dropped);stats['functions_unreachable']=len(funcs)-len(reach)
    funcs=sorted(reach)
    g['INDIRECT']=indirect;g['GENERIC']=generic;g['CONT']=cont;g['DISPATCH_DROPPED']=dropped

    # ---- how a call can come back ----
    # N  normally: after the call, stack as it was
    # U  the callee dropped its own return address and returned to the
    #    caller's caller (one level; deeper drops stop in punisher_ret)
    # M  the callee changed its return address (skip return)
    # C  the callee returned with a continuation it pushed still pending
    # Every call site that keeps its return check passes the kinds the
    # analysis found for its callee; punisher_ret stops on any other, so a
    # wrong or incomplete analysis fails loudly instead of running on.
    N,U,M,C=1,2,4,8;EVERY=15

    def has7(text):
        """True when the operand text names register A7 (not the hex digits a7 inside a number)."""
        return re.search(r'(?<![$0-9a-f])a7(?![0-9a-f])',text) is not None

    def stack_step(i,depth):
        """(bytes this function has pushed after i, touched its return address), or None when not understood.
        The depth is relative to the entry and may go negative: a shared epilogue pops what its predecessor pushed."""
        m=base(i);text=i.op_str.replace(' ','')
        size={'b':1,'w':2,'l':4}.get(i.mnemonic.split('.')[1] if '.' in i.mnemonic else '',2)
        if m in ('link','unlk','rtr','rte','exg') and (m!='exg' or has7(text)):return None
        if m=='pea':return None if has7(text) else (depth+4,False)
        if not has7(text):return depth,False
        if m in ('jsr','bsr','jmp','lea') and not (m=='lea' and text.endswith(',a7')):return None
        ops=split_ops(i.op_str.replace(' ',''))
        if m=='movem':
            count=0
            for part in (ops[0] if re.match(r'[da][0-7]',ops[0]) else ops[1]).split('/'):
                r=re.fullmatch(r'([da])([0-7])(?:-[da]([0-7]))?',part)
                if not r:return None
                if r[1]=='a' and int(r[3] or r[2])==7:return None
                count+=int(r[3] or r[2])-int(r[2])+1
            if ops[1]=='-(a7)' and not has7(ops[0]):return depth+count*size,False
            if ops[0]=='(a7)+' and not has7(ops[1]):return depth-count*size,False
            return None
        if m=='lea':
            r=re.fullmatch(r'(-?)\$([0-9a-f]+)\(a7\),a7',text)
            if not r:return None
            return depth+(int(r[2],16) if r[1] else -int(r[2],16)),False
        if len(ops)==2 and ops[1]=='a7':
            r=re.fullmatch(r'#\$?([0-9a-f]+)',ops[0])
            if not r or m not in ('addq','subq','adda','suba','addi','subi','add','sub'):return None
            return depth+(int(r[1],16) if m.startswith('sub') else -int(r[1],16)),False
        readonly=m in ('tst','cmp','cmpi','cmpa','btst');touched=False
        for k,op in enumerate(ops):
            if not has7(op):continue
            written=k==len(ops)-1 and not readonly
            step=2 if size==1 else size
            if op=='-(a7)':
                if not written:return None
                depth+=step
            elif op=='(a7)+':depth-=step
            else:
                r=re.fullmatch(r'(?:\$([0-9a-f]+))?\(a7\)',op)
                if not r:return None
                offset=int(r[1] or '0',16)
                if written and offset+size>depth:
                    if offset<depth or offset+size>depth+4:return None
                    touched=True
        return depth,touched

    # Local part: the depths at which the function's own RTS run, its tails
    # and its calls with the depth at each, all relative to its entry.
    UNKNOWN='unknown';local_exits={};tail_depth={};call_depth={};touches={};stack_unknown={}
    for entry in funcs:
        f=infos[entry];seen=set();work=[(entry,0)];unknown=entry not in f.body;touched=False
        tails=set();calls=set();exits=set();visits={}
        def give_up(reason):
            stack_unknown[entry]=reason;return True
        while work and not unknown:
            a,d=work.pop()
            if (a,d) in seen:continue
            seen.add((a,d));visits[a]=visits.get(a,0)+1;kind=f.kind[a]
            if visits[a]>6 or abs(d)>512:unknown=give_up(f'too many stack depths at {a:x}');break
            if kind=='kernel':continue                      # the scanner never returns here
            if kind in ('rte','srread') or (kind=='sys' and base(f.body[a])!='trap'):unknown=give_up(f'{kind} at {a:x}');break
            step=(d,False) if kind=='rts' else stack_step(f.body[a],d)
            if step is None:unknown=give_up(f'{f.body[a].mnemonic} {f.body[a].op_str} @depth {d}');break
            after,t=step;touched|=t
            if kind=='rts':exits.add(after)
            elif kind=='itail':tails.update((t,after) for t in f.site[a][3]) if a in f.site else tails.add((None,after))
            elif kind=='peajmp':
                if after!=4:unknown=give_up(f'pea+jmp at {a:x} with {after} bytes pushed');break
                tails.add((f.callee[a],0))
            elif kind=='call':calls.add((f.callee[a],after))
            elif kind=='icall':calls.update((t,after) for t in f.site[a][3]) if a in f.site else calls.add((None,after))
            for s in f.succ[a]:
                if s not in f.body:tails.add((s,after))
                else:work.append((s,after))
        if unknown:
            exits={UNKNOWN};tails={(s,0) for a in f.order for s in f.succ[a] if s not in f.body}
            calls={(f.callee[a] if f.kind[a]=='call' else None,0) for a in f.order if f.kind[a] in ('call','icall')}
        local_exits[entry]=exits;tail_depth[entry]=tails;call_depth[entry]=calls;touches[entry]=touched

    def bounded(depths):
        if UNKNOWN in depths or len(depths)>12 or any(abs(d)>512 for d in depths):return {UNKNOWN}
        return depths

    # Exit depths through tails and callees. A callee that comes back at a
    # negative depth executed its RTS on the caller's own stack: at -4 that
    # is the caller's return address when the caller had nothing pushed.
    exits_of={entry:set(local_exits[entry]) for entry in funcs};exits_indirect=set()
    trusted={entry for entry in indirect if UNKNOWN not in local_exits[entry]}
    while True:
        changed=False
        for entry in funcs:
            new=set(exits_of[entry])
            if UNKNOWN not in new:
                for target,d in tail_depth[entry]:
                    other=exits_indirect if target is None else exits_of.get(target,{UNKNOWN})
                    new|={UNKNOWN} if UNKNOWN in other else {d+e for e in other}
                for callee,d in call_depth[entry]:
                    other=exits_indirect if callee is None else exits_of.get(callee,set())
                    if UNKNOWN in other:continue             # enforced at the call site by punisher_ret
                    new|={d+e+4 for e in other if e<0}
                    if callee is None or touches.get(callee):
                        for y in skip:
                            new|={UNKNOWN} if UNKNOWN in exits_of.get(y,{UNKNOWN}) else {d+e for e in exits_of[y]}
                new=bounded(new)
            if new!=exits_of[entry]:exits_of[entry]=new;changed=True
        union=set()
        for entry in trusted:union|=exits_of[entry]
        union=bounded(union-{UNKNOWN})                       # an untrusted exit is stopped by punisher_ret
        if union!=exits_indirect:exits_indirect=union;changed=True
        if not changed:break

    def kinds(depths,touched):
        if UNKNOWN in depths:return EVERY
        bits=0
        for d in depths:
            if d==0:bits|=N|(M if touched else 0)
            elif d==-4:bits|=U
            elif d>0:bits|=C
        return bits                                            # other negative depths stop in punisher_ret
    how={entry:kinds(exits_of[entry],touches[entry]) for entry in funcs}
    how_indirect=kinds(exits_indirect,any(touches[entry] for entry in trusted))
    # Functions whose RTS may enter a pushed continuation: entered by a tail
    # with something pushed, or left with something pushed, and their tails.
    deep={entry for entry in funcs if how[entry]&C or UNKNOWN in local_exits[entry]}
    for entry in funcs:
        deep|={target for target,d in tail_depth[entry] if d and target is not None}
        if any(d>0 and callee is not None for callee,d in call_depth[entry]):
            deep|={callee for callee,d in call_depth[entry] if d>0 and callee is not None and how.get(callee,0)&(U|C)}
    work=list(deep)
    while work:
        for target,_ in tail_depth.get(work.pop(),()):
            if target is not None and target not in deep:deep.add(target);work.append(target)
    deep_indirect=any(d for entry in funcs for target,d in tail_depth[entry] if target is None)
    g['HOW']=how

    # ---- flag fixpoint ----
    IN={entry:0 for entry in funcs};OUT={entry:0 for entry in funcs}
    live_in={entry:{} for entry in funcs}
    # UI  flags an address-taken function may read on entry
    # AI  flags read after an indirect call or needed by whoever an indirect jump returns to
    # BI  flags needed by the callers of functions that call indirectly (a callee may skip them)
    # KS, KC  flags read on entry by skip targets and by pushed continuations
    # WS, WC  flags needed after a skip target or a continuation returns
    glob=dict(UI=0,AI=0,BI=0,KS=0,KC=0,WS=0,WC=0)

    why={};ctx=[None]          # first cause of each bit, for PUNISHER_FLAG_DEBUG

    def grow(table,key,bits):
        if key in table and table[key]|bits!=table[key]:
            for bit in (1,2,4,8,16):
                if bits&bit and not table[key]&bit:why[('OUT' if table is OUT else 'IN',key,bit)]=ctx[0]
            table[key]|=bits;return True
        return False

    def raise_global(name,bits):
        if glob[name]|bits!=glob[name]:
            for bit in (1,2,4,8,16):
                if bits&bit and not glob[name]&bit:why[(name,0,bit)]=ctx[0]
            glob[name]|=bits;return True
        return False

    def out_of(f,a,live):
        """Flags live after instruction a, with the constraints its transfers impose."""
        changed=False;out=0
        for s in f.succ[a]:
            if s in f.body:out|=live.get(s,0)
            else:
                out|=IN.get(s,0);changed|=grow(OUT,s,OUT[f.entry])
        return out,changed

    def analyse(f):
        changed=False;live=live_in[f.entry];again=True;mine=OUT[f.entry]
        while again:
            again=False
            for a in reversed(f.order):
                kind=f.kind[a];ctx[0]=(f.entry,a,kind);out,c=out_of(f,a,live);changed|=c;use,defs=f.ud[a]
                if kind=='rts':new=mine
                elif kind in ('rte','kernel'):new=0
                elif kind=='sys':new=out&f.carry[a]
                elif kind=='srread':new=ALL
                elif kind=='call':
                    callee=f.callee[a];new=IN.get(callee,0);changed|=grow(OUT,callee,out);back=how.get(callee,EVERY)
                    if back&U:changed|=grow(OUT,callee,mine)
                    if back&M:changed|=grow(OUT,callee,glob['KS'])|raise_global('WS',mine)
                    if back&C:changed|=raise_global('WC',out)
                elif kind in ('icall','itail') and a in f.site:
                    # Known targets: the same constraints as direct calls or tails to each.
                    new=0
                    for t in f.site[a][3]:
                        new|=IN.get(t,0)
                        if kind=='itail':changed|=grow(OUT,t,mine);continue
                        changed|=grow(OUT,t,out);back=how.get(t,EVERY)
                        if back&U:changed|=grow(OUT,t,mine)
                        if back&M:changed|=grow(OUT,t,glob['KS'])|raise_global('WS',mine)
                        if back&C:changed|=raise_global('WC',out)
                elif kind=='icall':
                    new=glob['UI'];changed|=raise_global('AI',out)
                    if how_indirect&U:changed|=raise_global('BI',mine)
                    if how_indirect&M:changed|=raise_global('WS',mine)
                    if how_indirect&C:changed|=raise_global('WC',out)
                elif kind=='itail':
                    new=glob['UI'];changed|=raise_global('AI',mine)
                elif kind=='peajmp':
                    new=glob['UI'];changed|=grow(OUT,f.callee[a],mine)|raise_global('AI',IN.get(f.callee[a],0))
                else:new=use|(out&~defs)
                if new!=live.get(a,0):live[a]=new;again=True
        if live.get(f.entry,0)!=IN[f.entry]:IN[f.entry]=live.get(f.entry,0);changed=True
        # Whoever executes the RTS that enters a pushed continuation leaves its flags for it.
        if f.entry in deep:ctx[0]=('KC',0,'');changed|=grow(OUT,f.entry,glob['KC'])
        return changed

    rounds=0
    while True:
        rounds+=1;changed=False
        for entry in funcs:changed|=analyse(infos[entry])
        for entry in generic:ctx[0]=('INof',entry,'');changed|=raise_global('UI',IN[entry])
        for entry in cont:ctx[0]=('INof',entry,'');changed|=raise_global('KC',IN[entry])
        for entry in skip:ctx[0]=('INof',entry,'');changed|=raise_global('KS',IN.get(entry,0))
        for entry in generic:
            back=how.get(entry,EVERY)
            ctx[0]=('AI',0,'');changed|=grow(OUT,entry,glob['AI'])
            if back&U:ctx[0]=('BI',0,'');changed|=grow(OUT,entry,glob['BI'])
            if back&M:ctx[0]=('KS',0,'');changed|=grow(OUT,entry,glob['KS'])
            if deep_indirect:ctx[0]=('KC',0,'');changed|=grow(OUT,entry,glob['KC'])
        ctx[0]=('WC',0,'')
        for entry in cont:changed|=grow(OUT,entry,glob['WC'])
        ctx[0]=('WS',0,'')
        for entry in skip:changed|=grow(OUT,entry,glob['WS'])
        if not changed:break
    if os.environ.get('PUNISHER_FLAG_DEBUG'):
        import collections
        local={e:kinds(local_exits[e],touches[e]) for e in funcs}
        print('return kinds of address-taken functions',collections.Counter(how.get(e,EVERY) for e in indirect).most_common(),
            'kinds of all',collections.Counter(how.values()).most_common(),'local unknown',sum(1 for e in funcs if local[e]==EVERY))
        print('stack unknown',collections.Counter(re.sub(r'\$[0-9a-f]+','$n',v) for v in stack_unknown.values()).most_common(25))
        print('unknown without instruction',' '.join(f'{e:x}' for e in funcs if local[e]==EVERY and e not in stack_unknown)[:500])
        ran=set()
        if os.environ.get('PUNISHER_COVER'):ran={int(x,16) for x in open(os.environ['PUNISHER_COVER']).read().split()}
        print('not plainly returning, address-taken:',' '.join(f"{e:x}:{local[e]}{'*' if e in ran else ''}" for e in sorted(indirect) if local[e]&~N))
        for e in sorted(indirect):
            if local[e]==EVERY:print('  why',format(e,'x'),'*' if e in ran else '',stack_unknown.get(e))
        print('not plainly returning, others:',' '.join(f"{e:x}:{local[e]}{'*' if e in ran else ''}" for e in funcs if local[e]&~N and e not in indirect))
        print('dropped (flags on entry):',' '.join(f"{e:x}{'*' if e in ran else ''}" for e in sorted(dropped)))
        print('native',len(native),'handlers',' '.join(f'{e:x}' for e in sorted(handlers)),'reached native',' '.join(f'{e:x}' for e in sorted(native&reach)))
        for name in ('AI','UI','BI','KC','KS','WC','WS'):
            for bit in (2,4,16):
                key=(name,0,bit);line=[]
                for _ in range(14):
                    cause=why.get(key)
                    if cause is None:break
                    line.append(f'{key[0]}[{key[1]:x}] <- {cause[0] if isinstance(cause[0],str) else format(cause[0],"x")}@{cause[1]:x}:{cause[2]}')
                    if cause[0]=='INof':break
                    key=(cause[0],0,bit) if isinstance(cause[0],str) else ('OUT',cause[0],bit)
                if line:print(f'bit {bit}:',' | '.join(line))
    g['FLAG_IN']=IN;g['FLAG_OUT']=OUT
    stats['flag_rounds']=rounds;stats['generic_functions']=len(generic);stats['resolved_sites']=sum(len(f.site) for f in infos.values() if f.entry in reach);stats['private_tables']=len(private);stats['indirect_functions']=len(indirect);stats['cont_functions']=len(cont)
    stats['functions_normal_return']=sum(1 for v in how.values() if not v&~N);stats['indirect_return_kinds']=how_indirect
    stats['functions_in_flags']=sum(1 for v in IN.values() if v);stats['functions_out_flags']=sum(1 for v in OUT.values() if v)
    for name,value in glob.items():stats['flags_'+name]=value

    # ---- emission ----
    names=[('z','fz'),('n','fn'),('c','fc'),('v','fv'),('x','fx')]

    def chars(bits):
        return {c for c in BIT if bits&BIT[c]}

    def lift(entry,ccret,mode):
        assert mode=='mem','helpers read A7 through the register block'
        f=infos[entry];fn=Fn(entry);live=live_in[entry];code=[];again=False
        for a in f.order:
            i=f.body[a];m0=i.mnemonic;m=m0.split('.')[0]
            sz={'b':1,'w':2,'l':4}.get(m0.split('.')[1] if '.' in m0 else '',None)
            kind=f.kind[a];nxt=a+i.size
            out=0
            for s in f.succ[a]:out|=live.get(s,0) if s in f.body else IN.get(s,0)
            lab=f'L{a:x}:;' if a in f.labels or (a==entry and f.order[0]!=entry) else ''
            stats['insns']+=1
            if kind=='switch':
                index,cases=f.cases[a];fn.reg(index)
                st=f'switch((s16){index}){{'+''.join(f'case {off}:'+(f'goto L{t:x};' if t in f.body else f'CCS({IN.get(t,0)});f_{t:x}();return;') for off,t in cases)+f'default:BADJUMP(0x{a:x});return;}}'
                code.append(f'{lab}P(0x{a:x}u);{{{st}}}');stats['switches']+=1
                continue
            try:
                st=g['emit'](fn,a,i,m,sz,chars(out),set(),entry)
            except (ValueError,TypeError,AttributeError,KeyError,IndexError):
                unh[m]+=1;ABORTS.add(a);st=f'UNHANDLED(0x{a:x});'
            # What each CCOUT()/CCAFTER() in the emitted text carries, in order.
            branch=[t for t in f.tails[a] if t!=nxt or m in ('bra','jmp')]
            if kind=='rts':plan=[OUT[entry]]
            elif kind=='rte':plan=[0]
            elif kind=='kernel':plan=[0]
            elif kind=='sys':plan=[out&f.carry[a],out]
            elif kind=='srread':plan=[ALL]
            elif kind=='call':plan=[IN.get(f.callee[a],0),out]
            elif kind in ('icall','itail') and a in f.site:
                x=0
                for t in f.site[a][3]:x|=IN.get(t,0)
                plan=[x,out if kind=='icall' else 0]
            elif kind=='icall':plan=[glob['UI'],out]
            elif kind=='itail':plan=[glob['UI'],0]
            elif kind=='peajmp':x=IN.get(f.callee[a],0);plan=[glob['UI'],x,x,0]
            else:plan=[IN.get(branch[0],0)] if branch else []
            plan=list(plan)
            def carry(match):
                bits=plan.pop(0)
                return f'CCS({bits});' if match[1]=='OUT' else (f'CCL({bits},0x{a:x}u);' if bits else '')
            st,count=re.subn(r'CC(OUT|AFTER)\(\);',carry,st)
            if 'UNHANDLED' not in st:assert not plan,(hex(a),m0,i.op_str,st,plan)
            st=re.sub(r'u32 call_sp=a7;a7-=4;WR32\(a7,(0x[0-9a-f]+u)\);',r'u32 call_sp=punisher_push(\1);',st)
            st=st.replace('punisher_lift_return_pc=RD32(a7);a7+=4;','punisher_rts();')
            back=how.get(f.callee[a],EVERY) if kind=='call' else how_indirect
            if kind in ('icall','itail') and a in f.site:
                back=0
                for t in f.site[a][3]:back|=how.get(t,EVERY)
                st,count=re.subn(r'DISPATCH\(([^;]*)\);',lambda r:f'DISPATCH_T({r[1]},(u32)(s32)(s16){f.site[a][1]},{4*f.site[a][2]}u);',st)
                assert count==1,st
            st=re.sub(r'punisher_ret\(call_sp,(0x[0-9a-f]+u)\)',lambda r:f'punisher_ret(call_sp,{r[1]},{back})',st)
            if kind in ('call','icall') and not back&~N:
                st,n1=re.subn(r'u32 call_sp=punisher_push\((0x[0-9a-f]+u)\);',r'punisher_push(\1);',st)
                st,n2=re.subn(r'if\(punisher_lift_return_pc!=(0x[0-9a-f]+u)&&punisher_ret\(call_sp,0x[0-9a-f]+u,\d+\)\)return;',r'RETCHECK(\1);',st)
                assert n1==1 and n2==1,st
                stats['calls_unchecked']+=1
            elif kind in ('call','icall'):
                stats['calls_checked']+=1
                # The callee came back, stack clean, a few bytes past the call (addq.l #6,(a7) + rts, 9c8ee)
                # and that address is another function's entry. Go on there as a tail call instead of
                # from punisher_ret: inside a loop that nested C frames at every turn (9c7da: 200 turns,
                # the task's native stack overflowed). Needs the compiler's sibling-call optimisation.
                skip=[x for x in (nxt+2,nxt+4,nxt+6,nxt+8) if x in infos and x not in f.body]
                if back&4 and skip and 'punisher_ret(call_sp' in st:
                    tests=''.join(f'if(punisher_lift_return_pc==0x{x:x}u&&a7==call_sp){{f_{x:x}();return;}}' for x in skip)
                    st,n3=re.subn(r'(if\(punisher_lift_return_pc!=0x[0-9a-f]+u&&punisher_ret\()',lambda r:tests+r[1],st)
                    assert n3==1,st
                    stats['calls_skip']=stats.get('calls_skip',0)+1
            code.append(f'{lab}P(0x{a:x}u);{{{st}}}')
            if nxt not in f.body and nxt in f.succ[a] and m not in ('bra','jmp'):
                code.append(f'{{CCS({IN.get(nxt,0)});f_{nxt:x}();return;}}')
        if f.order and f.order[0]!=entry:code.insert(0,f'goto L{entry:x};')
        if IN[entry]:code.insert(0,f'{{CCL({IN[entry]},0x{entry:x}u);}}')
        return fn,code

    original_main=g['main']

    def main():
        import json,pathlib
        argv=g['_argv'];assert len(argv)==3,'whole program only'
        # Lift only what the remaining roots reach.
        g['_argv']=argv+[f'{x:x}' for x in funcs]
        original_main()
        out=pathlib.Path(argv[1]);path=out/f"lifted_{argv[2]}.c"
        text=path.read_text()
        if os.environ.get('PUNISHER_IO_SITES'):
            for word in pathlib.Path(os.environ['PUNISHER_IO_SITES']).read_text().split('#')[0].split():
                found=re.findall(r'^P\(0x%xu\);.*$'%int(word,16),text,re.M)
                assert found,f'I/O site {word} is not in the lifted code'
                for line in set(found):
                    new=line.replace('RD8(','IORD8(').replace('RD16(','IORD16(')
                    assert new!=line and 'RD32(' not in line,line
                    text=text.replace(line,new)
        path.write_text(text+g['FOOTER'])
        (out/'dispatch_sets.json').write_text(json.dumps(dict(indirect=sorted(indirect),generic=sorted(generic),cont=sorted(cont),return_kinds={f'{k:x}':v for k,v in how.items() if v&~N},
            dropped=[f'{x:x}' for x in sorted(g['DISPATCH_DROPPED'])],
            flag_in={f'{k:x}':v for k,v in IN.items() if v},flag_out={f'{k:x}':v for k,v in OUT.items() if v})))

    g['uses_defs']=uses_defs;g['lift']=lift;g['main']=main
    g['HEADER']+='''
/* Flag transfer across a boundary: z=1 n=2 c=4 v=8 x=16. */
/* NOPOISON: host build with the flag transfer of the console build (free run). */
#if defined(HOST)&&!defined(NOPOISON)
#define CCPOISON 0x5a5au
extern void f_flagpoison(u32);
#define CCS(m) (R->ccz=((m)&1)?(u32)fz:CCPOISON,R->ccn=((m)&2)?(u32)fn:CCPOISON,R->ccc=((m)&4)?(u32)fc:CCPOISON,R->ccv=((m)&8)?(u32)fv:CCPOISON,R->ccx=((m)&16)?(u32)fx:CCPOISON)
#define CCL(m,a) do{if((m)&1){fz=R->ccz;if(R->ccz==CCPOISON)f_flagpoison(a);}if((m)&2){fn=R->ccn;if(R->ccn==CCPOISON)f_flagpoison(a);}if((m)&4){fc=R->ccc;if(R->ccc==CCPOISON)f_flagpoison(a);}if((m)&8){fv=R->ccv;if(R->ccv==CCPOISON)f_flagpoison(a);}if((m)&16){fx=R->ccx;if(R->ccx==CCPOISON)f_flagpoison(a);}}while(0)
#define RETCHECK(n) do{if(punisher_lift_return_pc!=(n))f_badjump(punisher_lift_return_pc);}while(0)
#else
#define CCS(m) do{if((m)&1)R->ccz=fz;if((m)&2)R->ccn=fn;if((m)&4)R->ccc=fc;if((m)&8)R->ccv=fv;if((m)&16)R->ccx=fx;}while(0)
#define CCL(m,a) do{if((m)&1)fz=R->ccz;if((m)&2)fn=R->ccn;if((m)&4)fc=R->ccc;if((m)&8)fv=R->ccv;if((m)&16)fx=R->ccx;}while(0)
#define RETCHECK(n)
#endif
/* Reads at the instructions listed in PUNISHER_IO_SITES reach board I/O through
 * an address register (the host build routes every access already). */
#ifdef HOST
#define IORD8(a) RD8(a)
#define IORD16(a) RD16(a)
#else
#define IO_PAGE(a) ((((u32)(a)>>16)&0xff)==0x80||(((u32)(a)>>16)&0xff)==0xf1)
#define IORD8(a) (IO_PAGE(a)?(u8)IOR8((u32)(a)&0xffffffu):RD8(a))
#define IORD16(a) (IO_PAGE(a)?(u16)IOR16((u32)(a)&0xffffffu):RD16(a))
#endif
/* PUNISHER_MEM_CALLS (console build): memory accesses through the page table
 * are calls instead of inline code. Smaller, slower. */
#if !defined(HOST)&&defined(PUNISHER_MEM_CALLS)
/* pure: a read changes nothing, so the compiler need not reload the 68000 registers after it. */
extern u32 punisher_r8(u32) __attribute__((pure)),punisher_r16(u32) __attribute__((pure)),punisher_r32(u32) __attribute__((pure));
extern void punisher_w8(u32,u32),punisher_w16(u32,u32),punisher_w32(u32,u32);
#undef RD8
#undef RD16
#undef RD32
#undef WR8
#undef WR16
#undef WR32
#define RD8(a) ((u8)punisher_r8((u32)(a)))
#define RD16(a) ((u16)punisher_r16((u32)(a)))
#define RD32(a) punisher_r32((u32)(a))
#define WR8(a,v) punisher_w8((u32)(a),(v))
#define WR16(a,v) punisher_w16((u32)(a),(v))
#define WR32(a,v) punisher_w32((u32)(a),(v))
#endif
extern u32 punisher_push(u32);
extern void punisher_rts(void);
extern int punisher_ret(u32,u32,u32);
extern void f_dispatch_ret(u32);
/* A computed jump whose pointer was just read from a known table: the index
 * must be inside it; then any address-taken function may be selected. */
extern void f_dispatch_any(u32);extern void punisher_dispatch_table(u32,u32,u32);
#define DISPATCH_T(a,i,n) punisher_dispatch_table(a,i,n)
'''
    # Shared call helpers, emitted once after the functions (they use the same memory macros).
    g['FOOTER']='''
#if !defined(HOST)&&defined(PUNISHER_MEM_CALLS)
u32 punisher_r8(u32 a){return *(volatile u8*)(PAGE[(a>>16)&0xff]+(a&0xffff));}
u32 punisher_r16(u32 a){return *(volatile u16*)(PAGE[(a>>16)&0xff]+(a&0xffff));}
u32 punisher_r32(u32 a){return punisher_page_read32(a);}
void punisher_w8(u32 a,u32 v){*(volatile u8*)(PAGE[(a>>16)&0xff]+(a&0xffff))=(u8)v;}
void punisher_w16(u32 a,u32 v){*(volatile u16*)(PAGE[(a>>16)&0xff]+(a&0xffff))=(u16)v;}
void punisher_w32(u32 a,u32 v){punisher_page_write32(a,v);}
#endif
u32 punisher_push(u32 ret){u32 sp=R->a[7];R->a[7]=sp-4;WR32(sp-4,ret);return sp;}
void punisher_rts(void){punisher_lift_return_pc=RD32(R->a[7]);R->a[7]+=4;}
void punisher_dispatch_table(u32 a,u32 index,u32 bytes){if(index>=bytes||(index&3u)){BADJUMP(a);return;}f_dispatch_any(a);}
/* The callee's RTS did not continue after the call (see punisher_kernel_abi). 1: unwind the caller. */
static u32 punisher_unwinding;
int punisher_ret(u32 call_sp,u32 next,u32 kinds)
{
    while(punisher_lift_return_pc!=next){
        u32 sp=R->a[7];
        if(sp==call_sp+4u){if(!(kinds&2u)&&!punisher_unwinding)BADJUMP(punisher_lift_return_pc);punisher_unwinding=0;return 1;}
        /* More than one frame dropped (addq #8,a7 + rts, 7dc3a): unwind this one; the callers find theirs the same way. */
        if(sp-call_sp<0x80000000u&&sp!=call_sp){punisher_unwinding=1;return 1;}
        if(sp==call_sp){if(!(kinds&4u))BADJUMP(punisher_lift_return_pc);f_dispatch_ret(punisher_lift_return_pc);return 1;}
        if(!(kinds&8u))BADJUMP(punisher_lift_return_pc);
        f_dispatch_ret(punisher_lift_return_pc);
    }
    return 0;
}
'''
