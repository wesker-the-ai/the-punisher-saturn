#ifndef CPSDASH_PALETTE_LATCH_H
#define CPSDASH_PALETTE_LATCH_H
#include "cpsdash_video_ram.h"
enum { CPSDASH_PALETTE_BYTES=6144 };
typedef struct CpsDashPaletteLatch {
    uint8_t bytes[CPSDASH_PALETTE_BYTES];
    uint32_t transfers;
} CpsDashPaletteLatch;
void cpsdash_palette_latch_init(CpsDashPaletteLatch *palette);
/* Observed Punisher IRQ configuration only: base 9140, all six pages (3F).
 * Output remains unchanged until this transfer is triggered. */
int cpsdash_palette_latch_transfer(CpsDashPaletteLatch *palette,
    const CpsDashVideoRam *video,uint16_t control,uint16_t base);
#endif
