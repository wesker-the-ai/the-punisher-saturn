#ifndef CPSDASH_OBJECT_LATCH_H
#define CPSDASH_OBJECT_LATCH_H
#include "cpsdash_video_ram.h"
enum { CPSDASH_OBJECT_BYTES=2048 };
typedef struct {
    uint8_t bytes[CPSDASH_OBJECT_BYTES];
    uint32_t source_address, transfers;
} CpsDashObjectLatch;
void cpsdash_object_latch_init(CpsDashObjectLatch *objects);
/* Call at the object-buffer boundary, before advancing the next game frame.
 * Register writes alone do not invoke this operation. This API does not
 * impose an extra frame delay or determine IRQ/scanline timing. */
int cpsdash_object_latch_capture(CpsDashObjectLatch *objects,
    const CpsDashVideoRam *video,uint16_t object_register);
#endif
