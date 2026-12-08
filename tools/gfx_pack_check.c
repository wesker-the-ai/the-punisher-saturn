/* Check a PGFZ pack (tools/gfx_pack.py) with the console's decoder:
 * every block must unpack to the original graphics. PC tool.
 *   gfx_pack_check PACK ORIGINAL [EVERY] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_inflate.h"
static unsigned char *load(const char *path,long *size)
{FILE *f=fopen(path,"rb");unsigned char *p;if(!f)return 0;fseek(f,0,SEEK_END);*size=ftell(f);fseek(f,0,SEEK_SET);p=malloc((size_t)*size);if(fread(p,1,(size_t)*size,f)!=(size_t)*size)return 0;fclose(f);return p;}
static unsigned be32(const unsigned char *p){return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];}
int main(int argc,char **argv)
{
    long ps,os;unsigned char *pack,*orig,*out;unsigned block,count,i,every=argc>3?(unsigned)atoi(argv[3]):1;
    if(argc<3||!(pack=load(argv[1],&ps))||!(orig=load(argv[2],&os))||memcmp(pack,"PGFZ",4)){fprintf(stderr,"usage: gfx_pack_check PACK ORIGINAL [EVERY]\n");return 2;}
    block=be32(pack+4);count=be32(pack+8);out=malloc(block);
    for(i=0;i<count;i++){
        unsigned at=be32(pack+12+4*i),size=be32(pack+16+4*i)-at;const unsigned char *want=orig+(size_t)i*every*block;
        if(size==block)memcpy(out,pack+at,block);
        else if(punisher_inflate(pack+at,size,out,block)){fprintf(stderr,"block %u: decoder error\n",i);return 1;}
        if(memcmp(out,want,block)){fprintf(stderr,"block %u differs\n",i);return 1;}
    }
    printf("{\"blocks\":%u,\"verified\":true}\n",count);return 0;
}
