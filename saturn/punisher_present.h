#ifndef PUNISHER_PRESENT_H
#define PUNISHER_PRESENT_H
#include "punisher_cache.h"
#include "punisher_frame.h"
typedef struct { unsigned bank, initialized, submitted; } PunisherPresenter;
/* Exclusive owner of VDP1 after libyaul/video initialization. Reserve
 * 64 KiB commands at VRAM offset 0, CLUTs at 10000/10400, textures at
 * 20000/30000 (32 KiB each). Configure libyaul partitions accordingly.
 * Init requires idle hardware; selects variable manual erase/change mode,
 * waiting for completed plotting rather than a fixed-frame forced abort.
 * Single-threaded synchronous path; no IRQ callbacks may submit VDP1 work.
 * Buffers may be reused after submit returns. No DMA for resource copies. */
void punisher_present_init(PunisherPresenter *);
int punisher_present_addresses(const PunisherPresenter *,uint32_t *textures,uint32_t *cluts);
/* Only pass a successful frame_build and its same unmodified cache/list.
 * Validation failures do not touch hardware or advance the bank. */
int punisher_present_submit(PunisherPresenter *,const PunisherCache *,
    const PunisherFrame *,const vdp1_cmdt_t *,unsigned command_capacity);
/* Resource/command uploads finish before returning, but plotting and the
 * framebuffer change may still be pending. CPU cache/list may be reused;
 * the next submit waits before touching VDP1 VRAM. Caller must explicitly
 * vdp1_sync_wait() before a matching VDP2 bank switch or shutdown. */
int punisher_present_submit_async(PunisherPresenter *,const PunisherCache *,
    const PunisherFrame *,const vdp1_cmdt_t *,unsigned command_capacity);
#endif
