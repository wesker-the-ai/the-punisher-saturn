#include "cpsdash_video_ram.h"
int cpsdash_video_ram_bind(uint8_t *pages[256],CpsDashVideoRam *video)
{
    unsigned i;
    if(!pages || !video || ((uintptr_t)video&3u))return -1;
    for(i=0;i<3;i++)pages[0x90+i]=video->bytes+i*0x10000;
    return 0;
}
void cpsdash_video_ram_fill(CpsDashVideoRam *video,uint8_t value)
{
    unsigned i;if(!video)return;
    for(i=0;i<CPSDASH_VIDEO_BYTES;i++)video->bytes[i]=value;
}
uint8_t *cpsdash_video_ram_range(CpsDashVideoRam *video,uint32_t address,size_t bytes)
{
    uint32_t offset;
    address&=0xffffffu;
    if(!video || address<CPSDASH_VIDEO_BASE)return 0;
    offset=address-CPSDASH_VIDEO_BASE;
    if(offset>=CPSDASH_VIDEO_BYTES || bytes>CPSDASH_VIDEO_BYTES-offset)return 0;
    return video->bytes+offset;
}
