/* Pack the 4 MiB physical graphics file into independently compressed blocks
 * (format in saturn/punisher_gfx_pack.h) and check that every block unpacks
 * to the original with the console's own decoder.
 *
 *   gfx_pack INPUT BLOCK_BYTES OFFSET_BITS [OUTPUT]
 *
 * Optimal parse per block (shortest encoding for this format). PC tool. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_gfx_pack.h"
static unsigned char *in,*out;
static unsigned pack(const unsigned char *b,unsigned n,unsigned offset_bits,unsigned char *to)
{
    unsigned max_len=(1u<<(16-offset_bits))+2,window=1u<<offset_bits,i,j;
    unsigned *best=malloc((n+1)*sizeof *best),*len=calloc(n+1,sizeof *len),*dist=calloc(n+1,sizeof *dist),*take=calloc(n+1,sizeof *take);
    unsigned used=0,flag_at=0,flags=0,count=0;
    for(i=0;i<n;i++){
        unsigned lo=i>window?i-window:0,limit=n-i<max_len?n-i:max_len;
        for(j=lo;j<i;j++){
            unsigned k=0;while(k<limit&&b[j+k]==b[i+k])k++;
            if(k>len[i]||(k==len[i]&&k))len[i]=k,dist[i]=i-j;
        }
    }
    best[n]=0;
    for(i=n;i-->0;){
        unsigned k;best[i]=best[i+1]+9;take[i]=1;
        for(k=3;k<=len[i];k++)if(best[i+k]+17<best[i]){best[i]=best[i+k]+17;take[i]=k;}
    }
    for(i=0;i<n;){
        if(!count){flag_at=used++;flags=0;}
        if(take[i]==1){flags|=0x80u>>count;to[used++]=b[i];i++;}
        else{unsigned word=((dist[i]-1)<<(16-offset_bits))|(take[i]-3);to[used++]=(unsigned char)(word>>8);to[used++]=(unsigned char)word;i+=take[i];}
        to[flag_at]=(unsigned char)flags;
        if(++count==8)count=0;
    }
    free(best);free(len);free(dist);free(take);
    return used;
}
static void put32(unsigned char *p,unsigned v){p[0]=(unsigned char)(v>>24);p[1]=(unsigned char)(v>>16);p[2]=(unsigned char)(v>>8);p[3]=(unsigned char)v;}
int main(int argc,char **argv)
{
    FILE *f;long size;unsigned block,bits,count,i,at,raw=0;unsigned char *check;
    if(argc<4){fprintf(stderr,"usage: gfx_pack INPUT BLOCK_BYTES OFFSET_BITS [OUTPUT]\n");return 2;}
    block=(unsigned)atoi(argv[2]);bits=(unsigned)atoi(argv[3]);
    if(bits<8||bits>13||block>(1u<<bits)||block<256){fprintf(stderr,"block must fit the offset bits (8..13)\n");return 2;}
    f=fopen(argv[1],"rb");if(!f){fprintf(stderr,"cannot open input\n");return 2;}
    fseek(f,0,SEEK_END);size=ftell(f);fseek(f,0,SEEK_SET);
    if(size<=0||size%block){fprintf(stderr,"input is not a whole number of blocks\n");return 2;}
    in=malloc((size_t)size);if(fread(in,1,(size_t)size,f)!=(size_t)size)return 2;fclose(f);
    count=(unsigned)(size/block);out=malloc((size_t)size*2+16+4*(count+1));check=malloc(block);
    memcpy(out,"PGFX",4);put32(out+4,block);put32(out+8,count);put32(out+12,bits);at=16+4*(count+1);
    for(i=0;i<count;i++){
        unsigned used=pack(in+(size_t)i*block,block,bits,out+at);
        if(used>=block){memcpy(out+at,in+(size_t)i*block,block);used=block;raw++;}
        if(punisher_gfx_unpack(out+at,used,check,block,bits)||memcmp(check,in+(size_t)i*block,block)){fprintf(stderr,"block %u does not round-trip\n",i);return 1;}
        put32(out+16+4*i,at);at+=used;
    }
    put32(out+16+4*count,at);
    printf("{\"block_bytes\":%u,\"offset_bits\":%u,\"blocks\":%u,\"raw_blocks\":%u,\"input_bytes\":%ld,\"packed_bytes\":%u,\"verified\":true}\n",block,bits,count,raw,size,at);
    if(argc>4){f=fopen(argv[4],"wb");if(!f||fwrite(out,1,at,f)!=at){fprintf(stderr,"cannot write output\n");return 2;}fclose(f);}
    return 0;
}
