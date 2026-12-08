#include "cpsdash_palette_latch.h"
void cpsdash_palette_latch_init(CpsDashPaletteLatch *palette)
{
    unsigned i;if(!palette)return;
    for(i=0;i<CPSDASH_PALETTE_BYTES;i++)palette->bytes[i]=0;
    palette->transfers=0;
}
int cpsdash_palette_latch_transfer(CpsDashPaletteLatch *palette,
    const CpsDashVideoRam *video,uint16_t control,uint16_t base)
{
    unsigned i;
    if(!palette||!video||control!=0x3f||base!=0x9140)return -1;
    for(i=0;i<CPSDASH_PALETTE_BYTES;i++)palette->bytes[i]=video->bytes[0x14000+i];
    palette->transfers++;return 0;
}
