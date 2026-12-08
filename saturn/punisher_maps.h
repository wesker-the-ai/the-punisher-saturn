#ifndef PUNISHER_MAPS_H
#define PUNISHER_MAPS_H
#include "punisher_cells.h"
enum { PUNISHER_MAP_WIDTH=352, PUNISHER_MAP_HEIGHT=224 };
typedef struct {
    uint32_t valid,error,enabled_mask,unique_cells[3],collision_layer,collision_slot;
    uint32_t scroll_x[4],scroll_y[4],lines[224],names[4][4096];
} PunisherMaps;
/* Low six coordinate bits are already the ring slot. Only the two high
 * bits per axis plus a valid bit are needed to distinguish world aliases. */
typedef struct {uint8_t tags[3][4096];} PunisherMapWork;
/* Known QS3 first-level order only: scroll2,scroll3,sprites,scroll1.
 * Planes 0/1/2 are scroll1/2/3; plane3 is filtered scroll3 above sprites.
 * Crop is CPS x=16..367, y=0..223 (raster origin 80,16).
 * Plane1 always uses horizontal line scroll; its global X is zero.
 * Pure preparation, no GPU access. Input RAM/regs must stay unchanged.
 * Failed plans may contain partial names/cache additions: never publish
 * unless return==0 and valid==1. Cache reset/bank ownership is external.
 * Errors: -1 arguments/cache, -2 order/video mode, -3 transparent-pen mask,
 * -4 ring alias, -5 cell cache/resource, -6 source map/row table bounds. */
int punisher_maps_build(PunisherMaps *,PunisherMapWork *,PunisherCellCache *,
    const CpsDashVideoRam *,const uint16_t regs[64],CpsDashMapper,void *,
    const uint8_t *gfx,size_t bytes);
/* In-game compact 1P/2P HUD: scores move to the top row, 144-pixel life
 * bars become 120; faces, names, clock and score glyphs stay native size.
 * Requires cell-aligned scroll1 X/Y (-7 otherwise). A composed cell that
 * cannot use one 16-colour palette is rejected (-8), never approximated.
 * Does not change the stored CPS RAM or any other layer. */
int punisher_maps_build_hud_safe(PunisherMaps *,PunisherMapWork *,PunisherCellCache *,
    const CpsDashVideoRam *,const uint16_t regs[64],CpsDashMapper,void *,
    const uint8_t *gfx,size_t bytes);
#endif
