#ifndef PUNISHER_INFLATE_H
#define PUNISHER_INFLATE_H
#include <stdint.h>
/* Decode one raw DEFLATE stream of `packed` bytes into exactly `bytes`
 * bytes. Returns 0 on success, -1 on any malformed or short input. */
int punisher_inflate(const uint8_t *source,uint32_t packed,uint8_t *destination,uint32_t bytes);
#endif
