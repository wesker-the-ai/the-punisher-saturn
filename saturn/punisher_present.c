#include "punisher_present.h"
extern void punisher_present_profile(unsigned) __attribute__((weak));
static void profile(unsigned stage){if(punisher_present_profile)punisher_present_profile(stage);}
void punisher_present_init(PunisherPresenter *p)
{
    if(p){
        /* Manual frame changes: automatic mode may redraw the list while
         * the next synchronous upload replaces its command table. */
        vdp1_sync_interval_set(-1);
        vdp1_sync_mode_set(VDP1_SYNC_MODE_ERASE_CHANGE);
        p->bank=0;p->submitted=0;p->initialized=1;
    }
}
int punisher_present_addresses(const PunisherPresenter *p,uint32_t *textures,uint32_t *cluts)
{
    if(!p||p->initialized!=1||p->bank>1||!textures||!cluts)return -1;
    *textures=0x25c20000u+p->bank*0x10000u;
    *cluts=0x25c10000u+p->bank*0x400u;return 0;
}
static int submit(PunisherPresenter *p,const PunisherCache *c,
    const PunisherFrame *f,const vdp1_cmdt_t *commands,unsigned capacity,unsigned wait_complete)
{
    uint32_t tex,clut;PunisherUpload uploads[2];unsigned n,i,j,count;
    if(punisher_present_addresses(p,&tex,&clut)||!c||!f||!commands||
        ((uintptr_t)commands&31u)||f->error!=PUNISHER_FRAME_OK||
        c->error!=PUNISHER_CACHE_OK||c->texture_base!=tex||c->clut_base!=clut||
        !c->texture_bytes||c->texture_bytes>32768u||c->texture_bytes%128u||
        c->tile_count>256u||c->tile_count*128u>c->texture_bytes||
        (!c->tile_count&&c->palette_mask)||(c->tile_count&&!c->palette_mask))return -1;
    count=f->draw.commands;
    if(count<3||count>capacity||count>2048u||
        !(commands[count-1].cmd_ctrl&0x8000u))return -1;
    n=punisher_cache_uploads(c,uploads);
    /* Finish the previous frame before any VRAM write or command replacement.
     * The CPU copy is volatile 16-bit VDP1 bus traffic, not memcpy/DMA. */
    profile(0x301);vdp1_sync_wait();profile(0x302);
    for(i=0;i<n;i++){
        volatile uint16_t *dst=(volatile uint16_t *)(uintptr_t)uploads[i].destination;
        const uint8_t *src=(const uint8_t *)uploads[i].source;
        for(j=0;j<uploads[i].bytes/2u;j++)
            dst[j]=(uint16_t)(((unsigned)src[j*2u]<<8)|src[j*2u+1]);
    }
    profile(0x303);vdp1_sync_cmdt_put(commands,(uint16_t)count,0);
    profile(0x304);vdp1_sync_put_wait();
    profile(0x305);vdp1_sync_render();
    vdp1_sync();
    profile(0x306);if(wait_complete)vdp1_sync_wait();
    p->bank^=1u;p->submitted++;return 0;
}
int punisher_present_submit(PunisherPresenter *p,const PunisherCache *c,
    const PunisherFrame *f,const vdp1_cmdt_t *commands,unsigned capacity)
{return submit(p,c,f,commands,capacity,1);}
int punisher_present_submit_async(PunisherPresenter *p,const PunisherCache *c,
    const PunisherFrame *f,const vdp1_cmdt_t *commands,unsigned capacity)
{return submit(p,c,f,commands,capacity,0);}
