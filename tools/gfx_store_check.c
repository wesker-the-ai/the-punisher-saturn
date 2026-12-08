/* Replay a graphics trace (punisher_host --gfx-trace) through the console's
 * packed graphics store and report how the block cache behaves. Every block
 * returned is compared with the original graphics. PC tool.
 *   gfx_store_check PACK ORIGINAL TRACE SLOTS [SLOTS...] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_gfx_store.h"
static unsigned char *load(const char *path,long *size)
{FILE *f=fopen(path,"rb");unsigned char *p;if(!f)return 0;fseek(f,0,SEEK_END);*size=ftell(f);fseek(f,0,SEEK_SET);p=malloc((size_t)*size);if(fread(p,1,(size_t)*size,f)!=(size_t)*size)return 0;fclose(f);return p;}
int main(int argc,char **argv)
{
    long pack_size,raw_size,trace_size;unsigned char *pack,*raw,*trace;int a,bad=0;
    static PunisherGfxStore store;
    if(argc<5){fprintf(stderr,"usage: gfx_store_check PACK ORIGINAL TRACE SLOTS [SLOTS...]\n");return 2;}
    pack=load(argv[1],&pack_size);raw=load(argv[2],&raw_size);trace=load(argv[3],&trace_size);
    if(!pack||!raw||!trace){fprintf(stderr,"cannot read inputs\n");return 2;}
    for(a=4;a<argc;a++){
        unsigned slots=(unsigned)atoi(argv[a]),frames=0,miss_frames=0,worst=0,over=0,most=0,histogram[5]={0};long at=0;
        unsigned char *cache,*slot_of;
        cache=malloc((size_t)slots*8192);slot_of=malloc(65536);
        if(punisher_gfx_store_init(&store,pack,cache,slots,slot_of)){fprintf(stderr,"bad pack or slot count\n");return 2;}
        while(at+2<=trace_size){
            unsigned n=trace[at]|trace[at+1]<<8,i,before=store.misses,m;at+=2;
            if(n>most)most=n;
            if(n>slots)over++;
            for(i=0;i<n;i++,at+=2){
                unsigned long offset=(unsigned long)(trace[at]|trace[at+1]<<8)*2048ul;const unsigned char *p;
                if(offset>=(unsigned long)raw_size)continue;
                p=punisher_gfx_store_get(&store,offset);
                if(!p||memcmp(p,raw+offset,store.block-(offset&(store.block-1))<2048?store.block-(offset&(store.block-1)):2048))bad++;
            }
            m=store.misses-before;frames++;
            if(m){miss_frames++;if(m>worst)worst=m;}
            histogram[m==0?0:m<=2?1:m<=6?2:m<=20?3:4]++;
        }
        printf("{\"slots\":%u,\"cache_bytes\":%u,\"frames\":%u,\"most_blocks_in_a_frame\":%u,\"frames_over_cache\":%u,\"decodes\":%u,\"frames_with_decodes\":%u,\"worst_frame_decodes\":%u,\"frames_by_decodes_0_1to2_3to6_7to20_more\":[%u,%u,%u,%u,%u],\"wrong_blocks\":%d}\n",
            slots,slots*store.block,frames,most,over,store.misses,miss_frames,worst,histogram[0],histogram[1],histogram[2],histogram[3],histogram[4],bad);
        free(cache);free(slot_of);
    }
    return bad?1:0;
}
