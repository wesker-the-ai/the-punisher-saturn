#ifndef PUNISHER_FRAME_H
#define PUNISHER_FRAME_H
#include "cpsdash_video_ram.h"
#include "cpsdash_object_latch.h"
#include "punisher_vdp1.h"

typedef enum {
    PUNISHER_FRAME_OK=0, PUNISHER_FRAME_ARGUMENT, PUNISHER_FRAME_BUFFER,
    PUNISHER_FRAME_UNTERMINATED, PUNISHER_FRAME_UNMAPPED,
    PUNISHER_FRAME_TILES, PUNISHER_FRAME_RESOURCES, PUNISHER_FRAME_VRAM
} PunisherFrameError;
typedef struct {
    PunisherFrameError error;
    uint32_t object_address;
    CpsDashDecode decoded;
    PunisherDraw draw;
} PunisherFrame;

/* object_register is the CPS object base committed by the game (9000/9040
 * in the verified sequence). map is supplied by the board owner. resolve
 * must return resident resources, with CPU VRAM addresses in 25C00000..
 * 25C7FFFF. It must not upload into a buffer currently being displayed.
 * Commands/tiles are caller-owned scratch; no allocation or hardware I/O.
 * On failure, aligned command storage of capacity >=3 contains a safe
 * empty list. Upload, VBlank and background priorities remain external. */
int punisher_frame_build(const CpsDashVideoRam *video,uint16_t object_register,
    CpsDashMapper map,void *map_context,CpsDashTile *tiles,size_t tile_capacity,
    vdp1_cmdt_t *commands,unsigned command_capacity,PunisherScreen screen,
    PunisherResolve resolve,void *resolve_context,PunisherFrame *result);
/* Consume the retained hardware list, independently of mutable GFX RAM.
 * Requires at least one successful boundary capture. */
int punisher_frame_build_latched(const CpsDashObjectLatch *objects,
    CpsDashMapper map,void *map_context,CpsDashTile *tiles,size_t tile_capacity,
    vdp1_cmdt_t *commands,unsigned command_capacity,PunisherScreen screen,
    PunisherResolve resolve,void *resolve_context,PunisherFrame *result);
#endif
