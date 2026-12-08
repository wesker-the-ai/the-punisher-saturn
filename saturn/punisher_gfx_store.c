/* Packed graphics store: see punisher_gfx_store.h. */
#include "punisher_gfx_store.h"
#include "punisher_inflate.h"
#include "punisher_unpack.h"
static uint32_t be24(const uint8_t *p){return ((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2];}
static uint32_t be32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
int punisher_gfx_store_init(PunisherGfxStore *s,const uint8_t *pack,uint8_t *cache,uint32_t slots,uint8_t *slot_of)
{
    uint32_t i;
    if(pack[0]!='P'||pack[1]!='G'||pack[2]!='F'||(pack[3]!='Z'&&pack[3]!='S'))return -1;
    s->shared=pack[3]=='S';
    if(s->shared){
        /* Code tables, then one byte per block (its set), then the offsets. */
        s->sets=be32(pack+12);
        if(be32(pack+16)!=PUNISHER_UNPACK_LITERAL_BITS||be32(pack+20)!=PUNISHER_UNPACK_DISTANCE_BITS||!s->sets||s->sets>254)return -1;
        s->tables=pack+24;s->set_of=s->tables+s->sets*PUNISHER_GFX_STORE_SET_BYTES;s->offsets=s->set_of+be32(pack+8);
    }
    s->pack=pack;s->cache=cache;s->slot_of=slot_of;s->block=be32(pack+4);s->count=be32(pack+8);s->slots=slots;
    if(!s->block||(s->block&(s->block-1))||!s->count||s->count>0xffffu||!slots||slots>255)return -1;
    for(s->shift=0;(1u<<s->shift)<s->block;s->shift++){}
    for(i=0;i<s->count;i++)slot_of[i]=0xff;
    for(i=0;i<slots;i++){s->held[i]=0xffff;s->stamp[i]=0;}
    s->clock=s->hits=s->misses=s->failures=0;
    return 0;
}
const uint8_t *punisher_gfx_store_get(PunisherGfxStore *s,uint32_t offset)
{
    uint32_t index=offset>>s->shift,slot,i,oldest,at,size;uint8_t *to;const uint8_t *from;
    if(index>=s->count)return 0;
    slot=s->slot_of[index];
    if(slot!=0xff){s->hits++;s->stamp[slot]=++s->clock;return s->cache+(slot<<s->shift)+(offset&(s->block-1));}
    /* Miss: reuse the slot touched longest ago (empty slots have stamp 0). */
    slot=0;oldest=s->stamp[0];
    for(i=1;i<s->slots;i++)if(s->stamp[i]<oldest){oldest=s->stamp[i];slot=i;}
    if(s->held[slot]!=0xffff)s->slot_of[s->held[slot]]=0xff;
    s->held[slot]=0xffff;s->stamp[slot]=0;
    to=s->cache+(slot<<s->shift);
    if(s->shared){
        unsigned set=s->set_of[index];
        at=be24(s->offsets+3*index);size=be24(s->offsets+3*index+3)-at;from=s->pack+at;
        if(set==255){if(size!=s->block){s->failures++;return 0;}for(i=0;i<size;i++)to[i]=from[i];}
        else{
            const uint8_t *table=s->tables+set*PUNISHER_GFX_STORE_SET_BYTES;
            if(set>=s->sets||punisher_unpack(table,table+(2u<<PUNISHER_UNPACK_LITERAL_BITS),from,size,to,s->block)){s->failures++;return 0;}
        }
    }else{
    at=be32(s->pack+12+4*index);size=be32(s->pack+16+4*index)-at;from=s->pack+at;
    if(size==s->block){for(i=0;i<size;i++)to[i]=from[i];}      /* stored as is */
    else if(punisher_inflate(from,size,to,s->block)){s->failures++;return 0;}
    }
    s->misses++;s->held[slot]=(uint16_t)index;s->slot_of[index]=(uint8_t)slot;s->stamp[slot]=++s->clock;
    return to+(offset&(s->block-1));
}
