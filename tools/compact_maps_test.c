#include "punisher_maps.h"
CpsDashVideoRam maps_video;
uint16_t maps_regs[64];
PunisherCellCache maps_cache;
PunisherMaps maps_plan;
PunisherMapWork maps_work;
uint32_t maps_bank,maps_capacity=2048,maps_layout[]={sizeof(PunisherMaps),
    offsetof(PunisherMaps,names),offsetof(PunisherMaps,lines),offsetof(PunisherMaps,scroll_x),
    offsetof(PunisherMaps,scroll_y),offsetof(PunisherCellCache,pixels)};
int maps_return;
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
void maps_test_build(void)
{
    maps_return=punisher_cells_init(&maps_cache,maps_capacity,maps_bank*0x40000u);
    if(!maps_return)maps_return=punisher_maps_build_hud_safe(&maps_plan,&maps_work,&maps_cache,
        &maps_video,maps_regs,mapper,0,(const uint8_t *)0x02000000,0x400000);
}
