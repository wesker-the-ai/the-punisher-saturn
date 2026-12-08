#ifndef PUNISHER_CACHE_H
#define PUNISHER_CACHE_H
#include "punisher_vdp1.h"
enum { PUNISHER_CACHE_TILES=256, PUNISHER_TILE_BYTES=128, PUNISHER_CLUT_BYTES=1024 };
typedef const uint8_t *(*PunisherTileProvider)(void *,uint32_t code);
typedef enum { PUNISHER_CACHE_OK=0,PUNISHER_CACHE_ARGUMENT,PUNISHER_CACHE_MISSING,PUNISHER_CACHE_FULL } PunisherCacheError;
typedef struct { const void *source;uint32_t destination,bytes; } PunisherUpload;
typedef struct {
    uint8_t textures[PUNISHER_CACHE_TILES*PUNISHER_TILE_BYTES] __attribute__((aligned(8)));
    uint16_t cluts[512] __attribute__((aligned(32)));
    uint32_t keys[PUNISHER_CACHE_TILES],tile_count,palette_mask,texture_base,texture_bytes,clut_base;
    const uint8_t *palette;
    PunisherTileProvider provider;void *context;
    PunisherCacheError error;
} PunisherCache;
uint16_t punisher_palette_rgb555(uint16_t raw);
/* A per-frame staging arena. Caller owns inactive VRAM ranges and must not
 * reuse this cache until uploads/drawing that reference it have finished.
 * Provider supplies 128 packed bytes with CPS pen15 already mapped to zero.
 * Palette is 1024 big-endian CPS bytes. No DMA or hardware access here. */
int punisher_cache_begin(PunisherCache *,PunisherTileProvider,void *,const uint8_t *palette,
    size_t palette_bytes,uint32_t texture_base,uint32_t texture_bytes,uint32_t clut_base);
/* Callback for punisher_frame_build; addresses refer to this frame's PLAN.
 * They become resident only after the caller completes the returned uploads. */
int punisher_cache_resolve(void *,uint32_t code,unsigned palette,PunisherTexture *);
/* Returns 0 on empty/error, otherwise 1 or 2 contiguous transfers. On error
 * no partial transfer plan is published. After a bridge failure the caller
 * must not publish uploads, even if the cache itself has no error.
 * Source bytes remain cache-owned. */
unsigned punisher_cache_uploads(const PunisherCache *,PunisherUpload out[2]);
#endif
