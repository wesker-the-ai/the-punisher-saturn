#include "cpsdash_object_latch.h"
void cpsdash_object_latch_init(CpsDashObjectLatch *objects)
{
    unsigned i;
    if(!objects)return;
    for(i=0;i<CPSDASH_OBJECT_BYTES;i++)objects->bytes[i]=0;
    objects->source_address=0;
    objects->transfers=0;
}
int cpsdash_object_latch_capture(CpsDashObjectLatch *objects,
    const CpsDashVideoRam *video,uint16_t object_register)
{
    uint32_t offset=((uint32_t)object_register<<8)&0x3ffffu;
    unsigned i;
    if(!objects||!video||offset>CPSDASH_VIDEO_BYTES-CPSDASH_OBJECT_BYTES)return -1;
    for(i=0;i<CPSDASH_OBJECT_BYTES;i++)objects->bytes[i]=video->bytes[offset+i];
    objects->source_address=CPSDASH_VIDEO_BASE+offset;
    objects->transfers++;
    return 0;
}
