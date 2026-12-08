#include "cpsdash_objects.h"

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

/* CPS-1/CPS-Dash format. Output order is source order: entry zero is on top.
 * VDP1 submission must reverse that order. No ROM-specific PAL table here. */
CpsDashDecode cpsdash_decode_objects(const uint8_t *table, size_t bytes,
    CpsDashMapper map, void *context, CpsDashTile *tiles, size_t capacity)
{
    CpsDashDecode result = {0, 0, 0, 0, 0};
    size_t entry;
    if (!table || !map || (!tiles && capacity)) {
        result.overflow = 1;
        return result;
    }
    if (bytes > 0x800) bytes = 0x800;
    for (entry = 0; entry + 8 <= bytes; entry += 8) {
        uint16_t x = be16(table + entry), y = be16(table + entry + 2);
        uint16_t attr = be16(table + entry + 6);
        uint32_t code;
        unsigned width, height, fx, fy, row, col;
        if ((attr & 0xff00) == 0xff00) {
            result.end_marker = 1;
            break;
        }
        result.objects++;
        code = map(context, be16(table + entry + 4));
        if (code == UINT32_MAX) {
            result.unmapped_objects++;
            continue;
        }
        width = ((attr >> 8) & 15) + 1;
        height = ((attr >> 12) & 15) + 1;
        fx = (attr >> 5) & 1;
        fy = (attr >> 6) & 1;
        for (row = 0; row < height; row++) {
            int sy = (int)((y + row * 16) & 0x1ff) - 16;
            unsigned source_row = fy ? height - 1 - row : row;
            for (col = 0; col < width; col++) {
                int sx = (int)((x + col * 16) & 0x1ff) - 64;
                unsigned source_col = fx ? width - 1 - col : col;
                CpsDashTile *tile;
                if (sx <= -16 || sx >= 384 || sy <= -16 || sy >= 224) continue;
                if (result.visible_tiles >= capacity) {
                    result.overflow = 1;
                    result.visible_tiles++;
                    continue;
                }
                tile = &tiles[result.visible_tiles++];
                tile->code = (code & ~15u) + ((code + source_col) & 15u) + source_row * 16u;
                tile->x = (int16_t)sx;
                tile->y = (int16_t)sy;
                tile->palette = (uint8_t)(attr & 31);
                tile->flip_x = (uint8_t)fx;
                tile->flip_y = (uint8_t)fy;
            }
        }
    }
    return result;
}
