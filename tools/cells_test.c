#include "punisher_cells.h"
CpsDashVideoRam cells_video;
uint16_t cells_regs[64];
PunisherCellCache cells_cache;
PunisherCell cells_cell;
uint32_t cells_layer,cells_col,cells_row,cells_front,cells_unmap;
uint32_t cells_pattern,cells_names[18],cells_guards;
int cells_return;
static uint32_t mapper(void *p,uint16_t code)
{(void)p;return cells_unmap&&(code&1)?UINT32_MAX:code;}
void cells_test_init(void){cells_return=punisher_cells_init(&cells_cache,2048,0x10000);}
void cells_test_one(void)
{
    cells_return=punisher_cell_read(&cells_video,cells_regs,cells_layer,cells_col,cells_row,
        (int)cells_front,mapper,0,&cells_cell);
    if(!cells_return)cells_return=punisher_cells_name(&cells_cache,&cells_cell,
        (const uint8_t *)0x02000000,0x400000,&cells_pattern);
}
void cells_test_rect(void)
{
    unsigned i;for(i=0;i<18;i++)cells_names[i]=0xa5a5a5a5u;
    cells_return=punisher_cells_rect(&cells_cache,&cells_video,cells_regs,cells_layer,
        cells_col,cells_row,4,3,(int)cells_front,mapper,0,(const uint8_t *)0x02000000,
        0x400000,cells_names,6);
}
void cells_test_guards(void)
{
    PunisherCell c={0,0,0x7fff,8,0,0,0};uint32_t pattern=0xa5a5a5a5u;
    cells_guards=0;
    if(punisher_cells_init(&cells_cache,2,0x10000))return;
    if(punisher_cells_name(&cells_cache,&c,(const uint8_t *)0x02000000,0x400000,&pattern))return;
    c.offset=4;
    if(punisher_cells_name(&cells_cache,&c,(const uint8_t *)0x02000000,0x400000,&pattern)==-2)cells_guards++;
    if(cells_cache.count==2&&cells_cache.misses==1)cells_guards++;
    c.mask=0x8000;
    if(punisher_cells_name(&cells_cache,&c,(const uint8_t *)0x02000000,0x400000,&pattern)==-1)cells_guards++;
    c.mask=0x7fff;c.palette=96;
    if(punisher_cells_name(&cells_cache,&c,(const uint8_t *)0x02000000,0x400000,&pattern)==-1)cells_guards++;
    c.palette=0;c.offset=0x3ffffc;
    if(punisher_cells_name(&cells_cache,&c,(const uint8_t *)0x02000000,0x400000,&pattern)==-1)cells_guards++;
    if(punisher_cells_init(&cells_cache,2048,0x7ffe0)==-1)cells_guards++;
    if(punisher_cell_read(&cells_video,cells_regs,3,0,0,0,mapper,0,&c)==-1)cells_guards++;
    if(punisher_cells_rect(&cells_cache,&cells_video,cells_regs,0,0,0,4,3,0,mapper,0,
       (const uint8_t *)0x02000000,0x400000,cells_names,3)==-1)cells_guards++;
    cells_regs[32+0x14/2]=cells_regs[32+0x16/2]=cells_regs[32+8/2]=cells_regs[32+10/2]=0x8000;
    if(punisher_cell_read(&cells_video,cells_regs,0,0,0,1,mapper,0,&c)==-3)cells_guards++;
}
