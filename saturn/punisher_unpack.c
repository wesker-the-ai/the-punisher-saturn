/* See punisher_unpack.h. The SH-2 has no shift by a variable count, so the
 * bit buffer is moved with multiplications by a table of powers of two. */
#include "punisher_unpack.h"
static const uint32_t POWER[33]={1u,2u,4u,8u,16u,32u,64u,128u,256u,512u,1024u,2048u,4096u,8192u,16384u,32768u,
    1u<<16,1u<<17,1u<<18,1u<<19,1u<<20,1u<<21,1u<<22,1u<<23,1u<<24,1u<<25,1u<<26,1u<<27,1u<<28,1u<<29,1u<<30,1u<<31,0};
#define UP(x,n) ((uint32_t)(x)*POWER[n])
#define DOWN(x,n) ((uint32_t)(((uint64_t)(x)*POWER[32-(n)])>>32))      /* n in 1..16 */
#define MASK(n) (POWER[n]-1u)
#if defined(__BYTE_ORDER__)&&__BYTE_ORDER__==__ORDER_BIG_ENDIAN__
#define ENTRY(table,i) (((const uint16_t *)(const void *)(table))[i])  /* the pack is aligned to 4 bytes */
#else
#define ENTRY(table,i) ((unsigned)((table)[(i)*2]<<8)|(table)[(i)*2+1])
#endif
int punisher_unpack(const uint8_t *literal,const uint8_t *distance,const uint8_t *in,uint32_t packed,
    uint8_t *destination,uint32_t bytes)
{
    static const uint16_t length_base[29]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t length_extra[29]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t distance_base[30]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t distance_extra[30]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    const uint8_t *end=in+packed;uint8_t *to=destination,*stop=destination+bytes;
    uint32_t bits=0;unsigned held=0,over=0;
    /* At least 25 bits held after FILL: a literal/length code and its extra
     * bits (15), or a distance code and its extra bits (21). */
#define FILL() do{while(held<=24){if(in<end)bits|=UP(*in++,held);else over++;held+=8;}}while(0)
    while(to<stop){
        unsigned entry,n,symbol;
        if(held<15)FILL();
        entry=ENTRY(literal,bits&((1u<<PUNISHER_UNPACK_LITERAL_BITS)-1));n=entry&15;
        if(!n)return -1;
        bits=DOWN(bits,n);held-=n;symbol=entry>>4;
        if(symbol<256){*to++=(uint8_t)symbol;continue;}
        symbol-=257;
        if(symbol>=29)return -1;
        {unsigned length=length_base[symbol],extra=length_extra[symbol],back;const uint8_t *from;
         if(extra){length+=bits&MASK(extra);bits=DOWN(bits,extra);held-=extra;}
         if(held<21)FILL();
         entry=ENTRY(distance,bits&((1u<<PUNISHER_UNPACK_DISTANCE_BITS)-1));n=entry&15;
         if(!n)return -1;
         bits=DOWN(bits,n);held-=n;symbol=entry>>4;
         if(symbol>=30)return -1;
         back=distance_base[symbol];extra=distance_extra[symbol];
         if(extra){back+=bits&MASK(extra);bits=DOWN(bits,extra);held-=extra;}
         if(back>(uint32_t)(to-destination)||length>(uint32_t)(stop-to))return -1;
         from=to-back;do *to++=*from++;while(--length);}
    }
    /* Look-ahead may have run past the end; consumed bits may not. */
    return over*8u<=held?0:-1;
}
