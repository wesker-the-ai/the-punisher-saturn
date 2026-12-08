#ifndef PUNISHER_HUD_H
#define PUNISHER_HUD_H
#include "punisher_cells.h"
/* Output/source coordinates are visible pixels. Portraits, names, clock
 * and score glyphs are 1:1; only the 144-pixel life bars become 120.
 * Score fields move to the existing top row. Used for in-game HUD only. */
int punisher_hud_source(unsigned x,unsigned y,unsigned *sx,unsigned *sy);
int punisher_hud_name(PunisherCellCache *,const CpsDashVideoRam *,const uint16_t [64],
    CpsDashMapper,void *,const uint8_t *,size_t,unsigned x,unsigned y,uint32_t *);
#endif
