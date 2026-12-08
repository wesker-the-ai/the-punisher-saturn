#ifndef PUNISHER_CPSDASH_OBJECTS_H
#define PUNISHER_CPSDASH_OBJECTS_H
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t code;
    int16_t x, y;
    uint8_t palette, flip_x, flip_y;
} CpsDashTile;

/* Map the block BASE before expanding it. UINT32_MAX means unmapped. */
typedef uint32_t (*CpsDashMapper)(void *context, uint16_t code);
typedef struct {
    size_t visible_tiles;
    unsigned objects, unmapped_objects;
    int end_marker, overflow;
} CpsDashDecode;

CpsDashDecode cpsdash_decode_objects(const uint8_t *table, size_t bytes,
    CpsDashMapper map, void *context, CpsDashTile *tiles, size_t capacity);
#endif
