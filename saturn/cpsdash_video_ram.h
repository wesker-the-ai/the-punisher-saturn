#ifndef CPSDASH_VIDEO_RAM_H
#define CPSDASH_VIDEO_RAM_H
#include <stddef.h>
#include <stdint.h>
enum { CPSDASH_VIDEO_BASE=0x900000, CPSDASH_VIDEO_BYTES=0x30000 };
/* CPU-visible arcade video RAM shadow. This is not Saturn VDP memory and
 * contains no decoded ROM graphics. A renderer consumes it separately. */
typedef struct { uint8_t bytes[CPSDASH_VIDEO_BYTES] __attribute__((aligned(4))); } CpsDashVideoRam;
int cpsdash_video_ram_bind(uint8_t *pages[256],CpsDashVideoRam *video);
void cpsdash_video_ram_fill(CpsDashVideoRam *video,uint8_t value);
uint8_t *cpsdash_video_ram_range(CpsDashVideoRam *video,uint32_t address,size_t bytes);
#endif
