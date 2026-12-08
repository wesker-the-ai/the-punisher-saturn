#ifndef PUNISHER_CELLS_H
#define PUNISHER_CELLS_H
#include "cpsdash_video_ram.h"
#include "cpsdash_objects.h"
enum { PUNISHER_CELL_CAPACITY=2048, PUNISHER_CELL_HASH=4096 };
typedef struct {
    uint32_t offset;
    uint16_t palette,mask;
    uint8_t stride,flip_x,flip_y,group;
} PunisherCell;
typedef struct {uint32_t offset;uint16_t mask;uint8_t stride,reserved;} PunisherCellKey;
typedef struct {
    uint32_t capacity,count,char_base,hits,misses;
    uint16_t hash[PUNISHER_CELL_HASH];
    PunisherCellKey keys[PUNISHER_CELL_CAPACITY];
    uint8_t pixels[PUNISHER_CELL_CAPACITY][32];
} PunisherCellCache;
/* World coordinates are 8x8 cells, wrapped to the layer's complete map.
 * front selects the QS3 group mask; bit 15 cannot be represented by this
 * filtered-texture path and is rejected. No screen-enable or scroll setup. */
int punisher_cell_read(const CpsDashVideoRam *video,const uint16_t regs[64],
    unsigned layer,unsigned col,unsigned row,int front,CpsDashMapper map,
    void *context,PunisherCell *cell);
/* Persistent, non-evicting cache. Reset only when its VRAM bank is no longer
 * visible. Hits never change existing slots. Exhaustion returns an error.
 * char_base is a byte offset in 512 KiB VDP2 VRAM, not a CPU address. */
int punisher_cells_init(PunisherCellCache *cache,unsigned capacity,uint32_t char_base);
int punisher_cells_name(PunisherCellCache *cache,const PunisherCell *cell,
    const uint8_t *gfx,size_t bytes,uint32_t *pattern);
/* Cache a composed 8x8 packed cell. Zero remains transparent. Palette is
 * a background bank (0..95). Content hash collisions compare all 32 bytes. */
int punisher_cells_pixels(PunisherCellCache *,const uint8_t pixels[32],
    unsigned palette,uint32_t *pattern);
/* Produces 2-word pattern names; failed rectangles must be discarded.
 * Map placement, visible-bank ownership, VRAM upload and line scroll are
 * caller responsibilities. A rectangle is not a complete residency planner. */
int punisher_cells_rect(PunisherCellCache *cache,const CpsDashVideoRam *video,
    const uint16_t regs[64],unsigned layer,unsigned col,unsigned row,
    unsigned width,unsigned height,int front,CpsDashMapper map,void *context,
    const uint8_t *gfx,size_t bytes,uint32_t *names,unsigned stride);
#endif
