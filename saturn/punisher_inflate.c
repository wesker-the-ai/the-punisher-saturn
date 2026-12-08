/* Raw DEFLATE (RFC 1951) decoder for one graphics block: stored, fixed and
 * dynamic blocks, no zlib or gzip wrapper, no history outside the output.
 * Codes up to FAST bits are decoded by table; longer ones bit by bit.
 * Not reentrant (static tables).
 * The SH-2 has no shift by a variable count (the compiler calls a routine
 * for each one), so shifts go through multiplications by table. */
#include "punisher_inflate.h"
#define FAST 9
typedef struct{uint16_t table[1<<FAST],count[16],symbol[288];}Huffman;
typedef struct{const uint8_t *in,*end;uint32_t bits;unsigned held;int over;}Bits;
static Huffman literal,distance;
/* POWER[n] = 2^n; DOWN(x,n) = x>>n for n in 1..16, as the high half of a product. */
static const uint32_t POWER[33]={1u,2u,4u,8u,16u,32u,64u,128u,256u,512u,1024u,2048u,4096u,8192u,16384u,32768u,
    1u<<16,1u<<17,1u<<18,1u<<19,1u<<20,1u<<21,1u<<22,1u<<23,1u<<24,1u<<25,1u<<26,1u<<27,1u<<28,1u<<29,1u<<30,1u<<31,0};
#define UP(x,n) ((uint32_t)(x)*POWER[n])
#define DOWN(x,n) ((uint32_t)(((uint64_t)(x)*POWER[32-(n)])>>32))
#define MASK(n) (POWER[n]-1u)
static void fill(Bits *b)
{
    while(b->held<=24){
        if(b->in<b->end)b->bits|=UP(*b->in++,b->held);else b->over++;
        b->held+=8;
    }
}
static unsigned take(Bits *b,unsigned n)
{
    unsigned v;
    if(!n)return 0;
    if(b->held<n)fill(b);
    v=b->bits&MASK(n);b->bits=DOWN(b->bits,n);b->held-=n;return v;
}
static int build(Huffman *h,const uint8_t *lengths,unsigned n)
{
    unsigned offsets[16],i,length,code=0,index=0;int left=1;
    for(i=0;i<16;i++)h->count[i]=0;
    for(i=0;i<n;i++)h->count[lengths[i]]++;
    h->count[0]=0;
    for(length=1;length<16;length++){left=left*2-(int)h->count[length];if(left<0)return -1;}
    offsets[1]=0;
    for(length=1;length<15;length++)offsets[length+1]=offsets[length]+h->count[length];
    for(i=0;i<n;i++)if(lengths[i])h->symbol[offsets[lengths[i]]++]=(uint16_t)i;
    for(i=0;i<(1u<<FAST);i++)h->table[i]=0;
    /* code: the canonical code bit-reversed, counted up from its top bit. */
    {unsigned step=2;
    for(length=1;length<=FAST;length++,step<<=1){
        unsigned k,n=h->count[length];
        for(k=0;k<n;k++,index++){
            unsigned at,bit=step>>1;uint16_t entry=(uint16_t)((h->symbol[index]<<4)|length);
            for(at=code;at<(1u<<FAST);at+=step)h->table[at]=entry;
            while(code&bit)bit>>=1;
            code=bit?(code&(bit-1))+bit:0;
        }
    }}
    return 0;
}
static int decode(Bits *b,const Huffman *h)
{
    unsigned entry,length;int code=0,first=0,index=0;
    if(b->held<15)fill(b);
    entry=h->table[b->bits&((1u<<FAST)-1)];
    if(entry){b->bits=DOWN(b->bits,entry&15);b->held-=entry&15;return (int)(entry>>4);}
    for(length=1;length<16;length++){
        int count=h->count[length];
        code|=(int)(b->bits&1);b->bits>>=1;b->held--;
        if(code-count<first)return h->symbol[index+(code-first)];
        index+=count;first+=count;first<<=1;code<<=1;
    }
    return -1;
}
int punisher_inflate(const uint8_t *source,uint32_t packed,uint8_t *destination,uint32_t bytes)
{
    static const uint16_t length_base[29]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t length_extra[29]={0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t distance_base[30]={1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t distance_extra[30]={0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    static const uint8_t order[19]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    Bits b;uint8_t lengths[320];uint32_t out=0;unsigned last,i;
    b.in=source;b.end=source+packed;b.bits=0;b.held=0;b.over=0;
    do{
        unsigned type;
        last=take(&b,1);type=take(&b,2);
        if(type==0){
            unsigned n;
            {unsigned odd=b.held&7;if(odd){b.bits=DOWN(b.bits,odd);b.held-=odd;}}
            n=take(&b,16);if((n^take(&b,16))!=0xffffu||n>bytes-out)return -1;
            while(n--)destination[out++]=(uint8_t)take(&b,8);
            continue;
        }
        if(type==1){
            for(i=0;i<144;i++)lengths[i]=8;
            for(;i<256;i++)lengths[i]=9;
            for(;i<280;i++)lengths[i]=7;
            for(;i<288;i++)lengths[i]=8;
            build(&literal,lengths,288);
            for(i=0;i<30;i++)lengths[i]=5;
            build(&distance,lengths,30);
        }else if(type==2){
            unsigned nlen=take(&b,5)+257,ndist=take(&b,5)+1,ncode=take(&b,4)+4;
            if(nlen>286||ndist>30)return -1;
            for(i=0;i<19;i++)lengths[i]=0;
            for(i=0;i<ncode;i++)lengths[order[i]]=(uint8_t)take(&b,3);
            if(build(&literal,lengths,19))return -1;
            for(i=0;i<nlen+ndist;){
                int symbol=decode(&b,&literal);unsigned repeat,value=0;
                if(symbol<0)return -1;
                if(symbol<16){lengths[i++]=(uint8_t)symbol;continue;}
                if(symbol==16){if(!i)return -1;value=lengths[i-1];repeat=3+take(&b,2);}
                else if(symbol==17)repeat=3+take(&b,3);
                else repeat=11+take(&b,7);
                if(i+repeat>nlen+ndist)return -1;
                while(repeat--)lengths[i++]=(uint8_t)value;
            }
            {uint8_t distances[32];
             for(i=0;i<ndist;i++)distances[i]=lengths[nlen+i];
             if(build(&literal,lengths,nlen)||build(&distance,distances,ndist))return -1;}
        }else return -1;
        {
        /* Hot loop: bit state in locals, table lookups inline. */
        const uint8_t *in=b.in,*end=b.end;uint32_t bits=b.bits;unsigned held=b.held;int over=b.over;
#define FILL() do{while(held<=24){if(in<end)bits|=UP(*in++,held);else over++;held+=8;}}while(0)
#define SYNC_OUT() (b.in=in,b.bits=bits,b.held=held,b.over=over)
#define SYNC_IN() (in=b.in,bits=b.bits,held=b.held,over=b.over)
        for(;;){
            unsigned entry;int symbol;
            if(held<15)FILL();
            entry=literal.table[bits&((1u<<FAST)-1)];
            if(entry){bits=DOWN(bits,entry&15);held-=entry&15;symbol=(int)(entry>>4);}
            else{SYNC_OUT();symbol=decode(&b,&literal);SYNC_IN();if(symbol<0)return -1;}
            if(symbol<256){if(out>=bytes)return -1;destination[out++]=(uint8_t)symbol;continue;}
            if(symbol==256)break;
            symbol-=257;
            if(symbol>=29)return -1;
            {unsigned length=length_base[symbol],extra=length_extra[symbol],back;int code;
             if(extra){if(held<extra)FILL();length+=bits&MASK(extra);bits=DOWN(bits,extra);held-=extra;}
             if(held<15)FILL();
             entry=distance.table[bits&((1u<<FAST)-1)];
             if(entry){bits=DOWN(bits,entry&15);held-=entry&15;code=(int)(entry>>4);}
             else{SYNC_OUT();code=decode(&b,&distance);SYNC_IN();}
             if(code<0||code>=30)return -1;
             back=distance_base[code];extra=distance_extra[code];
             if(extra){if(held<extra)FILL();back+=bits&MASK(extra);bits=DOWN(bits,extra);held-=extra;}
             if(back>out||length>bytes-out)return -1;
             {uint8_t *to=destination+out;const uint8_t *from=to-back;out+=length;do *to++=*from++;while(--length);}}
        }
        SYNC_OUT();
        }
    }while(!last);
    /* Look-ahead may have run past the end; consumed bits may not. */
    return out==bytes&&(unsigned)b.over*8u<=b.held?0:-1;
}
