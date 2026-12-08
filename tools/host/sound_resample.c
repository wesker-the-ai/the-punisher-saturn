/* Integer resampler for the sound board's samples: the same as tools/web/sound_resample.js, bit for bit.
 *   sound_resample TABLE.bin IN.raw OUT.raw [CHANNELS=2]
 * 16-bit little-endian samples. The table (tools/sound_filter.py) gives the ratio and the filter. Output n sits
 * at input position n*M/L; its coefficients are the two nearest rows of the table, blended in 1/256. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t *slurp(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");uint8_t *b;long n;if(!f){fprintf(stderr,"cannot read %s\n",path);exit(1);}
    fseek(f,0,SEEK_END);n=ftell(f);fseek(f,0,SEEK_SET);b=malloc((size_t)n+1);if(fread(b,1,(size_t)n,f)!=(size_t)n)exit(1);fclose(f);*size=(size_t)n;return b;
}
int main(int argc,char **argv)
{
    size_t tsize,isize;uint8_t *t,*in;int channels=argc>4?atoi(argv[4]):2,phases,taps,ch,k;uint32_t L,M;const int16_t *rows,*x;
    int64_t frames,out_frames,n,ipos=0;uint32_t rem=0;int16_t *out;FILE *f;
    if(argc<4){fprintf(stderr,"usage: sound_resample TABLE.bin IN.raw OUT.raw [CHANNELS]\n");return 2;}
    t=slurp(argv[1],&tsize);in=slurp(argv[2],&isize);if(memcmp(t,"PRSF",4))return 1;
    phases=t[4]|t[5]<<8;taps=t[6]|t[7]<<8;L=(uint32_t)(t[8]|t[9]<<8|t[10]<<16)|(uint32_t)t[11]<<24;M=(uint32_t)(t[12]|t[13]<<8|t[14]<<16)|(uint32_t)t[15]<<24;
    rows=(const int16_t *)(t+16);x=(const int16_t *)in;frames=(int64_t)(isize/2/(size_t)channels);
    out_frames=(frames*(int64_t)L)/(int64_t)M;out=malloc((size_t)out_frames*(size_t)channels*2+2);
    for(n=0;n<out_frames;n++){
        uint64_t scaled=(uint64_t)rem*(uint64_t)phases;int row=(int)(scaled/L),w=(int)(((scaled%L)*256u)/L);
        const int16_t *c0=rows+row*taps,*c1=c0+taps;int64_t first=ipos-(taps/2-1);
        for(ch=0;ch<channels;ch++){
            int32_t acc=0;
            for(k=0;k<taps;k++){
                int64_t at=first+k;int32_t c;
                if(at<0||at>=frames)continue;
                c=(c0[k]*(256-w)+c1[k]*w+128)>>8;acc+=x[at*channels+ch]*c;
            }
            acc=(acc+8192)>>14;out[n*channels+ch]=(int16_t)(acc<-32768?-32768:acc>32767?32767:acc);
        }
        rem+=M;while(rem>=L){rem-=L;ipos++;}
    }
    f=fopen(argv[3],"wb");if(!f)return 1;fwrite(out,2,(size_t)out_frames*(size_t)channels,f);fclose(f);
    printf("{\"in_frames\":%lld,\"out_frames\":%lld,\"L\":%u,\"M\":%u,\"taps\":%d}\n",(long long)frames,(long long)out_frames,L,M,taps);
    return 0;
}
