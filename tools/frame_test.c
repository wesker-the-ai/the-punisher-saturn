#include "punisher_frame.h"
CpsDashVideoRam frame_video;
CpsDashTile frame_tiles[512];
struct {uint8_t before[32];vdp1_cmdt_t list[515];uint8_t after[32];} frame_storage;
#define frame_commands frame_storage.list
PunisherFrame frame_result;
uint32_t frame_codes[2048],frame_blank[2048],frame_code_count;
uint32_t frame_register,frame_screen,frame_fault,frame_tile_capacity,frame_command_capacity;
volatile int frame_return;
CpsDashObjectLatch frame_latched;
uint32_t frame_use_latch;
static unsigned resolve_calls;
void *memset(void *p,int value,size_t bytes)
{ unsigned char *q=p;while(bytes--)*q++=(unsigned char)value;return p; }
static uint32_t mapper(void *p,uint16_t code)
{ (void)p;return frame_fault==1?UINT32_MAX:code; }
static int resolver(void *p,uint32_t code,unsigned palette,PunisherTexture *out)
{
    unsigned i,lo=0,hi=frame_code_count;(void)p;
    resolve_calls++;if(frame_fault==13&&resolve_calls==3)return -1;
    if(frame_fault==2)return -1;
    if(frame_fault==6)return 0;
    while(lo<hi){i=lo+(hi-lo)/2;if(frame_codes[i]<code)lo=i+1;else hi=i;}
    i=lo;
    if(i<frame_code_count&&frame_codes[i]==code){
        if(frame_blank[i])return 0;
        out->texture=0x25c10000u+i*128u;out->clut=0x25c08000u+palette*32u;
        if(frame_fault==3)out->texture=0x25c80000u;
        if(frame_fault==4)out->texture++;
        if(frame_fault==5)out->clut=0x25bfffe0u;
        if(frame_fault==7)out->clut=out->texture;
        if(frame_fault==11)out->texture=0x25c7ff80u;
        if(frame_fault==12)out->clut=0x25c7ffe0u;
        return 1;
    }
    return -1;
}
void frame_test(void)
{
    resolve_calls=0;
    if(frame_use_latch){
        uint32_t offset=((uint32_t)frame_register<<8)&0x3ffffu;
        cpsdash_object_latch_init(&frame_latched);
        if(cpsdash_object_latch_capture(&frame_latched,&frame_video,(uint16_t)frame_register)){
            frame_return=-99;return;
        }
        /* Destroy the live source to detect accidental renderer reads. */
        memset(frame_video.bytes+offset,0xa5,CPSDASH_OBJECT_BYTES);
        frame_return=punisher_frame_build_latched(&frame_latched,mapper,0,frame_tiles,
            frame_tile_capacity,frame_commands,frame_command_capacity,
            (PunisherScreen)frame_screen,resolver,0,&frame_result);
        return;
    }
    frame_return=punisher_frame_build(frame_fault==8?0:&frame_video,(uint16_t)frame_register,
        frame_fault==9?0:mapper,0,frame_tiles,frame_tile_capacity,
        frame_commands,frame_command_capacity,(PunisherScreen)frame_screen,
        frame_fault==10?0:resolver,0,&frame_result);
}
