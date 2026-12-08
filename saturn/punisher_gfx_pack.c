#include "punisher_gfx_pack.h"
int punisher_gfx_unpack(const uint8_t *s,uint32_t packed,uint8_t *d,uint32_t bytes,unsigned offset_bits)
{
    const uint8_t *end=s+packed;uint8_t *start=d,*stop=d+bytes;
    unsigned length_bits=16-offset_bits,length_mask=(1u<<length_bits)-1;
    if(packed==bytes){while(d<stop)*d++=*s++;return 0;}
    while(d<stop){
        unsigned control,bit;
        if(s>=end)return -1;
        control=*s++;
        for(bit=0;bit<8&&d<stop;bit++,control<<=1){
            if(control&0x80){
                if(s>=end)return -1;
                *d++=*s++;
            }else{
                unsigned word,length;const uint8_t *from;
                if(end-s<2)return -1;
                word=((unsigned)s[0]<<8)|s[1];s+=2;
                length=(word&length_mask)+3;from=d-(word>>length_bits)-1;
                if(from<start||length>(uint32_t)(stop-d))return -1;
                do *d++=*from++;while(--length);
            }
        }
    }
    return s==end?0:-1;
}
