/* Check a whole graphics pack (PGFZ or PGFS) through the console's store:
 * every block must come back equal to the original graphics. PC tool.
 *   gfx_pack_all_check PACK ORIGINAL [SLOTS] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_gfx_store.h"
static unsigned char *load(const char *path,long *size)
{FILE *f=fopen(path,"rb");unsigned char *p;if(!f)return 0;fseek(f,0,SEEK_END);*size=ftell(f);fseek(f,0,SEEK_SET);p=malloc((size_t)*size);if(fread(p,1,(size_t)*size,f)!=(size_t)*size)return 0;fclose(f);return p;}
int main(int argc,char **argv)
{
    static PunisherGfxStore store;long pack_size,raw_size;unsigned char *pack,*raw;unsigned slots=argc>3?(unsigned)atoi(argv[3]):32,pass;unsigned long offset;
    if(argc<3||!(pack=load(argv[1],&pack_size))||!(raw=load(argv[2],&raw_size))){fprintf(stderr,"usage: gfx_pack_all_check PACK ORIGINAL [SLOTS]\n");return 2;}
    if(punisher_gfx_store_init(&store,pack,malloc((size_t)slots*32768),slots,malloc(65536))){fprintf(stderr,"bad pack or slot count\n");return 2;}
    if((unsigned long)store.block*store.count!=(unsigned long)raw_size){fprintf(stderr,"sizes differ\n");return 2;}
    /* Forwards, then backwards in steps that revisit cached blocks. */
    for(pass=0;pass<2;pass++)for(offset=0;offset<(unsigned long)raw_size;offset+=pass?192:store.block){
        unsigned long at=pass?(unsigned long)raw_size-64-offset/64*64:offset;const unsigned char *p=punisher_gfx_store_get(&store,(uint32_t)at);
        if(!p||memcmp(p,raw+at,pass?64:store.block)){fprintf(stderr,"offset %lx differs\n",at);return 1;}
    }
    printf("{\"block\":%u,\"blocks\":%u,\"decodes\":%u,\"hits\":%u,\"failures\":%u,\"verified\":true}\n",store.block,store.count,store.misses,store.hits,store.failures);
    return 0;
}
