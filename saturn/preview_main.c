/* Bootable sprite replay. Logic/IRQ scheduling and backgrounds are NOT replayed. */
#include "punisher_present.h"
#include <string.h>
extern const uint32_t preview_codes[],preview_counts[];
extern const uint8_t preview_pixels[],preview_frames[],preview_objects[],preview_palettes[];
#ifdef PUNISHER_LIVE
extern CpsDashVideoRam live_video;
#define video live_video
#else
static CpsDashVideoRam video;
#endif
static PunisherCache cache;
static PunisherPresenter presenter;
static CpsDashTile tiles[512];
static vdp1_cmdt_t commands[515] __attribute__((aligned(32)));
/* Host emulator can inspect this marker and following counters. */
volatile uint32_t preview_diagnostics[5]={0x50523339,0,0,0,0};
#ifndef PUNISHER_LIVE
static unsigned be16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static uint32_t be32(const uint8_t *p){return ((uint32_t)be16(p)<<16)|be16(p+2);}
#endif
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
static const uint8_t *provider(void *p,uint32_t code)
{
    unsigned lo=0,hi=preview_counts[1],mid;(void)p;
    while(lo<hi){mid=lo+(hi-lo)/2;if(preview_codes[mid]<code)lo=mid+1;else hi=mid;}
    return lo<preview_counts[1]&&preview_codes[lo]==code?preview_pixels+lo*128u:0;
}
static int clear_prepend(PunisherFrame *frame)
{
    vdp1_cmdt_t *cmd=&commands[2];
    if(frame->draw.commands>=515)return -1;
    memmove(commands+3,commands+2,(frame->draw.commands-2u)*sizeof(*commands));
    memset(cmd,0,sizeof(*cmd));vdp1_cmdt_polygon_set(cmd);
    cmd->cmd_pmod=0x00c0;cmd->cmd_colr=0x8000;
    cmd->cmd_xa=cmd->cmd_xd=0;cmd->cmd_xb=cmd->cmd_xc=351;
    cmd->cmd_ya=cmd->cmd_yb=0;cmd->cmd_yc=cmd->cmd_yd=223;
    frame->draw.commands++;return 0;
}
void user_init(void)
{
    vdp1_env_t env;
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_B,VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3,0x1fffe),RGB1555(1,0,0,0));
    vdp2_sprite_priority_set(0,6);
    vdp1_env_default_init(&env);env.erase_color=RGB1555(1,0,0,0);vdp1_env_set(&env);
    vdp1_vram_partitions_set(2048,0x28000,0,0);
    vdp2_tvmd_display_set();vdp2_sync();vdp2_sync_wait();
}
#ifndef PUNISHER_LIVE
int main(void)
{
    unsigned i=0;uint32_t tex,clut;PunisherFrame frame;
    punisher_present_init(&presenter);
    /* A full-screen first polygon clears the draw buffer. Do not rely on
     * VBlank erase time being sufficient for all 352x224 pixels. */
    vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);preview_diagnostics[1]=1;
    for(;;){
        const uint8_t *record=preview_frames+i*12u;
        unsigned reg=be16(record),pal=be16(record+2),size=be16(record+8);
        uint32_t offset=be32(record+4),at=(reg<<8)&0x3ffffu;
        int error=0;
        if(at+2048u>CPSDASH_VIDEO_BYTES||size>2048u||pal>=preview_counts[2])error=1;
        else{
            memset(video.bytes+at,0,2048);memcpy(video.bytes+at,preview_objects+offset,size);
            memcpy(video.bytes+0x14000,preview_palettes+pal*1024u,1024);
            if(punisher_present_addresses(&presenter,&tex,&clut))error=2;
            else if(punisher_cache_begin(&cache,provider,0,video.bytes+0x14000,1024,tex,32768,clut))error=3;
            else if(punisher_frame_build(&video,(uint16_t)reg,mapper,0,tiles,512,commands,515,
                PUNISHER_FIT_352,punisher_cache_resolve,&cache,&frame))error=4;
            else if(clear_prepend(&frame))error=5;
            else if(punisher_present_submit(&presenter,&cache,&frame,commands,515))error=6;
        }
        preview_diagnostics[2]=i;preview_diagnostics[3]=(unsigned)error;
        preview_diagnostics[4]=presenter.submitted;
        if(error){
            vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3,0x1fffe),RGB1555(1,31,0,0));
            for(;;){vdp2_sync();vdp2_sync_wait();}
        }
        i++;if(i==preview_counts[0])i=0;
    }
}
#endif
