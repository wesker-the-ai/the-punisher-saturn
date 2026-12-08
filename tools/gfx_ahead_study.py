"""Study of decoding graphics blocks ahead of need (PC, no ROM data inside).

Input: the fetch log of the PC video model (PUNISHER_GFX_LOG=FILE with
punisher_host --video-model --video-pack ...): one line per fetch,
"picture offset". Simulates the block cache of the console with a policy
that, in the spare time after each picture, decodes blocks next to the ones
just used, and counts the blocks each picture still has to decode itself.

  python tools/gfx_ahead_study.py LOG [--block 2048] [--slots 32]
"""
import argparse,collections,json
p=argparse.ArgumentParser();p.add_argument('log');p.add_argument('--block',type=int,default=2048);p.add_argument('--slots',type=int,default=32)
a=p.parse_args()
pictures=collections.OrderedDict()
for line in open(a.log):
    n,offset=line.split();pictures.setdefault(int(n),[]).append(int(offset,16)//a.block)
last=max(pictures)
def run(ahead,per_picture,slots):
    """ahead: offsets of the neighbours to queue; per_picture: blocks decoded in spare time after each picture."""
    cache=collections.OrderedDict();queue=[];demand=collections.Counter();wasted=0;spare=0;fresh=set()
    def touch(b):
        cache.move_to_end(b)
    def insert(b):
        nonlocal wasted
        if len(cache)>=slots:
            old,_=cache.popitem(last=False)
            if old in fresh:wasted+=1;fresh.discard(old)
        cache[b]=1
    for n in range(last+1):
        misses=0
        for b in pictures.get(n,()):
            if b in cache:touch(b);fresh.discard(b)
            else:insert(b);misses+=1
            for d in ahead:
                c=b+d
                if c>=0 and c not in cache and c not in queue:queue.append(c)
        demand[misses]+=1
        for _ in range(per_picture):
            while queue and queue[-1] in cache:queue.pop()
            if not queue:break
            c=queue.pop();insert(c);fresh.add(c);spare+=1    # newest request first
        del queue[:-64]
    total=sum(k*v for k,v in demand.items())
    return dict(decoded_by_pictures=total,pictures_decoding=sum(v for k,v in demand.items() if k),
        pictures_decoding_2_or_more=sum(v for k,v in demand.items() if k>=2),pictures_decoding_3_or_more=sum(v for k,v in demand.items() if k>=3),
        blocks_beyond_the_first=sum((k-1)*v for k,v in demand.items() if k>1),blocks_beyond_the_second=sum((k-2)*v for k,v in demand.items() if k>2),
        decoded_ahead=spare,ahead_evicted_unused=wasted)
out={}
for name,ahead,per in [('none',(),0),('+1',(1,),1),('+1 -1',(-1,1),1),('+1 +2',(2,1),1),('+1 +2 -1',(-1,2,1),1),('+1 +2 -1, two per picture',(-1,2,1),2),('+1..+3 -1, two per picture',(-1,3,2,1),2),('+1..+4 -1 -2, two per picture',(-2,-1,4,3,2,1),2)]:
    out[name]=run(ahead,per,a.slots)
print(json.dumps(dict(pictures=last+1,block=a.block,slots=a.slots,policies=out),indent=1))
