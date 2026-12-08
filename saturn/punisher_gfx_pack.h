#ifndef PUNISHER_GFX_PACK_H
#define PUNISHER_GFX_PACK_H
#include <stdint.h>
/* Block-compressed graphics (tools/gfx_pack.c writes the file).
 *
 * File, big endian: "PGFX", block bytes, block count, offset bits, then
 * count+1 offsets from the start of the file, then the blocks. A block whose
 * stored size equals the block size is stored raw.
 *
 * Compressed block: groups of one control byte and up to eight items, most
 * significant control bit first. Bit 1: one literal byte. Bit 0: two bytes,
 * big endian, (distance-1) in the high `offset_bits` bits and (length-3) in
 * the rest; the copy may overlap its own output. */
/* Returns 0 when exactly `bytes` were produced from exactly `packed` bytes. */
int punisher_gfx_unpack(const uint8_t *source,uint32_t packed,uint8_t *destination,uint32_t bytes,unsigned offset_bits);
#endif
