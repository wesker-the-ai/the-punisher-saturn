#ifndef CPSDASH_SCROLL_H
#define CPSDASH_SCROLL_H
#include "cpsdash_video_ram.h"
#include "cpsdash_objects.h"
enum { CPSDASH_SCROLL_WIDTH=384, CPSDASH_SCROLL_SPANS=49 };
typedef struct {
    uint32_t gfx_offset;
    uint16_t x,length,palette;
    uint8_t px,py,flip_x,stride,group,reserved;
} CpsDashScrollSpan;
typedef struct {
    uint32_t count,enabled;
    CpsDashScrollSpan spans[CPSDASH_SCROLL_SPANS];
} CpsDashScrollLine;
/* QS3/Punisher register layout. regs is the retained CPS-A then CPS-B bank.
 * Output describes live map spans, not a prerendered screenshot. GFX offsets
 * address the existing physical 4bpp file, with zero = CPS transparent pen.
 * map is supplied for this scroll layer by the board owner. */
int cpsdash_scroll_line(const CpsDashVideoRam *video,const uint16_t regs[64],
    unsigned layer,unsigned y,CpsDashMapper map,void *context,CpsDashScrollLine *line);
/* Diagnostic/reference sampling into (priority group << 12)|palette index.
 * This CPU rasterizer is not a measured Saturn frame-rate implementation. */
int cpsdash_scroll_sample(const CpsDashScrollLine *line,const uint8_t *gfx,
    size_t gfx_bytes,uint16_t pixels[CPSDASH_SCROLL_WIDTH]);
/* Background palette indices and per-pixel sprite occlusion. Requires exactly
 * one sprite slot in QS3 layer order. No flip-screen/stars/raster interrupts.
 * Pure CPU reference path; VDP2 upload and tile residency remain external. */
int cpsdash_background_line(const CpsDashVideoRam *video,const uint16_t regs[64],
    unsigned y,CpsDashMapper map,void *context,const uint8_t *gfx,size_t gfx_bytes,
    uint16_t background[CPSDASH_SCROLL_WIDTH],uint8_t front[CPSDASH_SCROLL_WIDTH]);
#endif
