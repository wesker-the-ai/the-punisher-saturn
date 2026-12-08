#ifndef PUNISHER_GFX_STORE_H
#define PUNISHER_GFX_STORE_H
#include <stdint.h>
#include "punisher_unpack.h"
enum {PUNISHER_GFX_STORE_SET_BYTES=(2<<PUNISHER_UNPACK_LITERAL_BITS)+(2<<PUNISHER_UNPACK_DISTANCE_BITS)};
/* Graphics kept packed in memory and decoded block by block into a small
 * least-recently-used cache. Two packs: PGFZ (tools/gfx_pack.py, DEFLATE
 * blocks) and PGFS (tools/gfx_pack_shared.py, small blocks with shared code
 * tables, decoder punisher_unpack.c). The pack must be aligned to 4 bytes.
 * Block bytes must be a power of two; at most 65535 blocks, 255 slots. */
typedef struct{
    const uint8_t *pack;      /* PGFZ or PGFS image */
    const uint8_t *tables,*set_of,*offsets;uint32_t shared,sets;   /* PGFS */
    uint8_t *cache;           /* slots * block bytes, caller's memory */
    uint8_t *slot_of;         /* one byte per block, caller's memory; 0xff = not cached */
    uint32_t block,count,slots,shift,clock;
    uint32_t hits,misses,failures;
    uint16_t held[255];       /* block held by each slot, 0xffff = empty */
    uint32_t stamp[255];
}PunisherGfxStore;
/* Returns 0, or -1 if the pack or the sizes are not usable. */
int punisher_gfx_store_init(PunisherGfxStore *s,const uint8_t *pack,uint8_t *cache,uint32_t slots,uint8_t *slot_of);
/* Pointer to the decoded bytes at `offset` of the original file, valid
 * until the next call (the slot may be reused). Data must not cross a
 * block boundary: 64-, 128- and 512-byte tiles at their natural offsets
 * never do. Returns 0 on a bad offset or a corrupt block. */
const uint8_t *punisher_gfx_store_get(PunisherGfxStore *s,uint32_t offset);
#endif
