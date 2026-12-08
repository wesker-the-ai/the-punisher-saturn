#ifndef PUNISHER_UNPACK_H
#define PUNISHER_UNPACK_H
#include <stdint.h>
/* Decoder of the blocks of a PGFS pack (tools/gfx_pack_shared.py): matches
 * and literals as in DEFLATE, coded with a code set shared by many blocks
 * whose look-up tables are part of the pack. Nothing is built per block.
 * literal: 1024 entries, distance: 256 entries, 16 bits big endian each,
 * (symbol<<4)|length. Decodes exactly `bytes` bytes from `packed` bytes.
 * Returns 0, or -1 on malformed or short input. Reentrant. */
enum {PUNISHER_UNPACK_LITERAL_BITS=10,PUNISHER_UNPACK_DISTANCE_BITS=8};
int punisher_unpack(const uint8_t *literal,const uint8_t *distance,const uint8_t *source,uint32_t packed,
    uint8_t *destination,uint32_t bytes);
#endif
