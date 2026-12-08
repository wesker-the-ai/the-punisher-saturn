#include "punisher_cache.h"
#include "punisher_frame.h"
CpsDashVideoRam cache_video;
CpsDashTile cache_tiles[512];
struct {uint8_t before[32];vdp1_cmdt_t list[515];uint8_t after[32];} cache_commands;
PunisherCache cache_state;
const uint32_t cache_texture_offset=offsetof(PunisherCache,textures),cache_clut_offset=offsetof(PunisherCache,cluts);
PunisherFrame cache_frame_result;
PunisherUpload cache_plan[2];
uint32_t cache_codes[2048],cache_code_count;
uint8_t cache_payload[2048*128];
uint16_t cache_all_colors[65536];
uint32_t cache_register,cache_bank,cache_fault,cache_upload_count,cache_error,cache_tiles_used,cache_palette_used;
volatile int cache_return,cache_begin_return;
void *memset(void *p,int value,size_t bytes)
{ uint8_t *q=p;while(bytes--)*q++=(uint8_t)value;return p; }
void *memcpy(void *dst,const void *src,size_t bytes)
{ uint8_t *d=dst;const uint8_t *s=src;while(bytes--)*d++=*s++;return dst; }
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
static const uint8_t *provider(void *p,uint32_t code)
{
    unsigned lo=0,hi=cache_code_count,i;static const uint8_t blank[128]={0};(void)p;
    if(cache_fault==1)return 0;
    if(cache_fault==6)return blank;
    while(lo<hi){i=lo+(hi-lo)/2;if(cache_codes[i]<code)lo=i+1;else hi=i;}
    return lo<cache_code_count&&cache_codes[lo]==code?cache_payload+lo*128u:0;
}
void cache_palette_test(void)
{ unsigned i;for(i=0;i<65536;i++)cache_all_colors[i]=punisher_palette_rgb555((uint16_t)i); }
void cache_test(void)
{
    uint32_t texture=0x25c20000u+cache_bank*0x10000u,clut=0x25c10000u+cache_bank*1024u;
    unsigned capacity=cache_fault==2?128u:32768u;
    cache_upload_count=0;memset(cache_plan,0,sizeof(cache_plan));
    if(cache_fault==3)texture=clut;
    if(cache_fault==5)texture=0x25c80000u;
    if(cache_fault==8)clut=0x25c7fc00u;
    cache_begin_return=punisher_cache_begin(&cache_state,provider,0,cache_video.bytes+0x14000,
        cache_fault==4?1023u:1024u,texture,capacity,clut);
    cache_return=punisher_frame_build(cache_begin_return?0:&cache_video,(uint16_t)cache_register,
        mapper,0,cache_tiles,512,cache_commands.list,cache_fault==7?3:515,
        PUNISHER_FIT_352,punisher_cache_resolve,&cache_state,&cache_frame_result);
    if(!cache_begin_return&&!cache_return)cache_upload_count=punisher_cache_uploads(&cache_state,cache_plan);
    cache_error=cache_state.error;cache_tiles_used=cache_state.tile_count;cache_palette_used=cache_state.palette_mask;
}
