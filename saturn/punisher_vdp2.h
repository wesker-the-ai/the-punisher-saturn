#ifndef PUNISHER_VDP2_H
#define PUNISHER_VDP2_H
#include "punisher_bg_banks.h"
#include "punisher_maps.h"
typedef struct {
    uint32_t valid,bank,ticket,enabled_mask,scroll_x[4],scroll_y[4];
    uint16_t back,reserved;
} PunisherVdp2Binding;
typedef void (*PunisherVdp2Flush)(void *);
/* Snapshot immediately after a successful stage, while plan still belongs
 * to that ticket. Does not read names/atlas or perform hardware I/O. */
int punisher_vdp2_bind(PunisherVdp2Binding *,const PunisherBgBanks *,
    uint32_t ticket,const PunisherMaps *);
/* Configure libyaul's register shadow using the matching pending ticket.
 * Does not call sync, display_set or publish the bank by itself. */
int punisher_vdp2_apply(const PunisherVdp2Binding *,const PunisherBgBanks *);
/* Prevalidates the binding before any CRAM write, then commits through the
 * bank manager. flush must publish the SDK register shadow and complete
 * before returning. Single owner/thread; callbacks cannot fail/reenter. */
int punisher_vdp2_commit(const PunisherVdp2Binding *,PunisherBgBanks *,
    PunisherBgWaitSafe,PunisherBgStore16,PunisherVdp2Flush,void *);
/* Conservative real-device hooks: display off before CRAM, on after setup.
 * These hooks do not establish frame-rate or synchronization with VDP1. */
void punisher_vdp2_wait_hardware(void *);
void punisher_vdp2_flush_hardware(void *);
#endif
