"""Shared code emitted once (size), for the private lifter.

Installed after punisher_kernel_abi and before punisher_flags_abi. The
inherited lifter builds each function by following branches from its entry
until it meets another function's entry, so a block that two functions
branch into (a common tail, a common error path) is copied into both. Here
the first instruction of every such block becomes a function entry of its
own: each user then leaves through the tail transfer the lifter already
has, and punisher_flags_abi analyses flags and stack depth across it like
across any other tail. Contains no ROM code.

A block is split off only when that saves instructions, and never when the
new entry would close a cycle of tail transfers (a loop through it would
then depend on the compiler turning the tail call into a jump).

Environment: PUNISHER_SPLIT=0 disables it; PUNISHER_SPLIT_MIN=N is the
least number of instruction copies a split must save (default 2).
"""
import os,re


def install(g):
    if os.environ.get('PUNISHER_SPLIT','1')=='0':return
    cfg=g['cfg'];SEEN=g['SEEN'];FUNCS=g['FUNCS'];TABLES=g['TABLES'];FLAGS_OF=g['FLAGS_OF'];collect=g['collect'];stats=g['stats']
    least=int(os.environ.get('PUNISHER_SPLIT_MIN','2'))
    KERNEL_END=0xaa6                    # the native kernel and the vectors keep their shape

    def base(i):
        return i.mnemonic.split('.')[0]

    def successors(a,i):
        m=base(i);nxt=a+i.size
        if m=='bra':return [cfg.hexval(i.op_str)]
        if (m[0]=='b' and m[1:] in FLAGS_OF) or m.startswith('db'):return [cfg.hexval(i.op_str.split(',')[-1]),nxt]
        if m=='jmp':
            pc=re.search(r'\$([0-9a-f]+)\(pc,',i.op_str)
            return list(TABLES.get(int(pc[1],16),[])) if pc else []
        if m in ('rts','rte','rtr','stop'):return []
        return [nxt]

    def bodies():
        return {entry:collect(entry)[0] for entry in sorted(FUNCS)}

    def owners_of(all_bodies):
        owners={}
        for entry,body in all_bodies.items():
            for a in body:owners.setdefault(a,set()).add(entry)
        return owners

    original=set(FUNCS);added=set()
    for _ in range(40):
        all_bodies=bodies();owners=owners_of(all_bodies);heads={}
        for entry,body in all_bodies.items():
            for a,i in body.items():
                for s in successors(a,i):
                    if s in body and len(owners[s])>1 and owners[s]!=owners[a] and s>=KERNEL_END and s not in FUNCS:heads[s]=None
        new=set()
        for head in heads:
            # What the block would hold as a function, and how many copies of it exist now.
            block,_=collect(head)
            block={a:i for a,i in block.items() if a==head or a not in heads}
            if any(base(i) in ('rte','rtr') for i in block.values()):continue
            if (len(owners[head])-1)*len(block)>=least:new.add(head)
        if not new:break
        FUNCS.update(new);added|=new
    # ---- no cycle of tail transfers through a new entry ----
    removed=set()
    while True:
        all_bodies=bodies();tails={}
        for entry,body in all_bodies.items():
            tails[entry]={s for a,i in body.items() for s in successors(a,i) if s not in body and s in FUNCS}
        # Strongly connected components (iterative Tarjan).
        index={};low={};stack=[];on=set();cyclic=[];counter=[0]
        for root in tails:
            if root in index:continue
            work=[(root,iter(tails[root]))];index[root]=low[root]=counter[0];counter[0]+=1;stack.append(root);on.add(root)
            while work:
                node,it=work[-1]
                for nxt in it:
                    if nxt not in tails:continue
                    if nxt not in index:
                        index[nxt]=low[nxt]=counter[0];counter[0]+=1;stack.append(nxt);on.add(nxt);work.append((nxt,iter(tails[nxt])));break
                    if nxt in on:low[node]=min(low[node],index[nxt])
                else:
                    work.pop()
                    if work:low[work[-1][0]]=min(low[work[-1][0]],low[node])
                    if low[node]==index[node]:
                        group=[]
                        while True:
                            x=stack.pop();on.discard(x);group.append(x)
                            if x==node:break
                        if len(group)>1 or node in tails[node]:cyclic.append(set(group))
        # One new entry out of each cycle at a time: the one with the least code.
        drop={min(group&added,key=lambda x:(len(all_bodies[x]),x)) for group in cyclic if group&added}
        if not drop:break
        FUNCS.difference_update(drop);added-=drop;removed|=drop
    assert original<=FUNCS
    g['_targets'].clear()
    stats['split_entries']=len(added);stats['split_rejected_cycles']=len(removed)
