#define PUNISHER_LIVE
#include "preview_main.c"
#include "live_runtime.h"
static int live_error;
int live_present(void)
{
    unsigned reg=((unsigned)RAMB[0x5b88]<<8)|RAMB[0x5b89],i;uint32_t tex,clut,hash=2166136261u;PunisherFrame frame;
    const uint8_t *objects=video.bytes+((reg<<8)&0x3ffffu);
    hash=(hash^(reg>>8))*16777619u;hash=(hash^(reg&255))*16777619u;
    for(i=0;i<2048;i++)hash=(hash^objects[i])*16777619u;
    for(i=0;i<1024;i++)hash=(hash^video.bytes[0x14000+i])*16777619u;
    if(!live_graphics||live_graphics>420||hash!=live_expected_hashes[live_graphics-1])live_error=1;
    else if(punisher_present_addresses(&presenter,&tex,&clut))live_error=2;
    else if(punisher_cache_begin(&cache,provider,0,video.bytes+0x14000,1024,tex,32768,clut))live_error=3;
    else if(punisher_frame_build(&video,(uint16_t)reg,mapper,0,tiles,512,commands,515,PUNISHER_FIT_352,punisher_cache_resolve,&cache,&frame))live_error=4;
    else if(clear_prepend(&frame)||punisher_present_submit(&presenter,&cache,&frame,commands,515))live_error=5;
    preview_diagnostics[2]=live_graphics-1;preview_diagnostics[3]=(unsigned)live_error;preview_diagnostics[4]=presenter.submitted;
    return live_error?-1:0;
}
void live_idle_tick(void){vdp2_sync();vdp2_sync_wait();}
int main(void)
{
    punisher_present_init(&presenter);vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);preview_diagnostics[1]=1;
    for(;;){
        if(punisher_live_run()){
            preview_diagnostics[3]=live_error?(unsigned)live_error:(live_fault?live_fault:0xff);
            vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3,0x1fffe),RGB1555(1,31,0,0));
            for(;;)live_idle_tick();
        }
    }
}
