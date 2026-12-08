#ifndef PUNISHER_BG_BANKS_H
#define PUNISHER_BG_BANKS_H
#include "punisher_cells.h"
#include "cpsdash_palette_latch.h"
enum { PUNISHER_BG_NONE=2, PUNISHER_BG_COLORS=1536, PUNISHER_BG_MAP_WORDS=4096 };
typedef struct {uint32_t characters,maps[4],lines,back;} PunisherBgLayout;
typedef struct {
    uint32_t active,ready,serial,ready_serial,submitted;
    uint16_t palette[PUNISHER_BG_COLORS],back;
} PunisherBgBanks;
typedef int (*PunisherBgCopy16)(void *,uint32_t,uint16_t);
typedef void (*PunisherBgStore16)(void *,uint32_t,uint16_t);
typedef void (*PunisherBgWaitSafe)(void *);
typedef void (*PunisherBgSelect)(void *,unsigned);
/* State initialization only. Frontend must first stop any previous VDP2
 * owner and hold display off; this function does not change hardware. */
void punisher_bg_init(PunisherBgBanks *);
int punisher_bg_layout(unsigned bank,PunisherBgLayout *);
int punisher_bg_next(const PunisherBgBanks *,unsigned *bank);
/* Fixed provisional layout: each bank has 64 KiB characters, four 16 KiB
 * 2-word name maps, 224 horizontal line-scroll words and one back colour.
 * Validates every name before the first write. Copy must be synchronous.
 * Failed copy can alter only the inactive bank; it never touches CRAM.
 * Source arrays/cache must stay unchanged until stage returns. */
int punisher_bg_stage(PunisherBgBanks *,unsigned bank,const PunisherCellCache *,
    const uint32_t maps[4][PUNISHER_BG_MAP_WORDS],const uint32_t lines[224],
    const CpsDashPaletteLatch *,PunisherBgCopy16,void *,uint32_t *ticket);
int punisher_bg_cancel(PunisherBgBanks *,uint32_t ticket);
/* wait_safe must establish a display-off or otherwise adequate safe window
 * for 1536 CRAM stores plus register selection; no duration is assumed.
 * store/select must complete synchronously and cannot fail. Caller owns
 * VDP2 configuration and synchronization with VDP1. No GPU registers are
 * configured here. Invalid/stale tickets perform no callbacks. */
int punisher_bg_commit(PunisherBgBanks *,uint32_t ticket,PunisherBgWaitSafe,
    PunisherBgStore16,PunisherBgSelect,void *);
/* Optional volatile hardware stores; tests use an observed bus instead. */
int punisher_bg_copy16_hardware(void *,uint32_t,uint16_t);
void punisher_bg_store16_hardware(void *,uint32_t,uint16_t);
#endif
