#include <yaul.h>
#include "punisher_bg_banks.h"
PunisherBgBanks bg_banks;
PunisherCellCache bg_cache;
CpsDashPaletteLatch bg_palette;
uint32_t bg_maps[4][4096],bg_lines[224];
uint8_t bg_vram[0x80000],bg_cram[0x1000];
uint32_t bg_bank,bg_seed,bg_ticket,bg_commit_ticket,bg_phase,bg_copies,bg_fail_at;
uint32_t bg_stores,bg_safe,bg_selects,bg_selected,bg_fault,bg_commit_stores;
int bg_return;
void *memcpy(void *d,const void *s,size_t n){uint8_t *a=d;const uint8_t *b=s;while(n--)*a++=*b++;return d;}
void *memset(void *d,int v,size_t n){uint8_t *a=d;while(n--)*a++=(uint8_t)v;return d;}
static int copy(void *context,uint32_t address,uint16_t value)
{
    uint32_t offset=address-0x25e00000u,bank=offset>>18,local=offset&0x3ffffu;
    (void)context;
    if(bg_phase!=1||(address&1)||offset>=0x80000||bank!=bg_bank||bank==bg_banks.active||
       !(local<bg_cache.count*32u||(local>=0x20000&&local<0x30000)||
         (local>=0x10000&&local<0x10380)||local==0x107fe)){
        bg_fault=1;return -1;
    }
    if(bg_fail_at&&bg_copies==bg_fail_at)return -1;
    bg_vram[offset]=(uint8_t)(value>>8);bg_vram[offset+1]=(uint8_t)value;bg_copies++;return 0;
}
static void wait_safe(void *context)
{(void)context;if(bg_phase)bg_fault=2;bg_phase=2;bg_safe++;bg_commit_stores=0;}
static void store(void *context,uint32_t address,uint16_t value)
{
    uint32_t offset=address-0x25f00000u;(void)context;
    if(bg_phase!=2||(address&1)||offset>=0xc00){bg_fault=3;return;}
    bg_cram[offset]=(uint8_t)(value>>8);bg_cram[offset+1]=(uint8_t)value;
    bg_stores++;bg_commit_stores++;
}
static void select_bank(void *context,unsigned bank)
{(void)context;if(bg_phase!=2||bg_commit_stores!=1536)bg_fault=4;bg_phase=3;bg_selected=bank;bg_selects++;}
void bg_test_init(void)
{
    unsigned i;punisher_bg_init(&bg_banks);
    for(i=0;i<sizeof(bg_vram);i++)bg_vram[i]=0xa5;
    for(i=0;i<sizeof(bg_cram);i++)bg_cram[i]=0xa5;
    bg_fault=bg_safe=bg_stores=bg_selects=bg_fail_at=bg_phase=0;bg_selected=2;
}
void bg_test_prepare(void)
{
    unsigned i,j;bg_return=punisher_cells_init(&bg_cache,2048,bg_bank*0x40000u);
    bg_cache.count=3;
    for(i=1;i<3;i++)for(j=0;j<32;j++)bg_cache.pixels[i][j]=(uint8_t)(i*23+j*7+bg_seed);
    for(i=0;i<4;i++)for(j=0;j<4096;j++)bg_maps[i][j]=VDP2_SCRN_PND_CONFIG_8(1,
        bg_cache.char_base+(j%3)*32,((j+i)%96)*32,(j>>1)&1,j&1,0,0);
    for(i=0;i<224;i++)bg_lines[i]=((i*17u-100u)<<16)|i;
}
void bg_test_stage(void)
{bg_phase=1;bg_copies=0;bg_return=punisher_bg_stage(&bg_banks,bg_bank,&bg_cache,bg_maps,bg_lines,&bg_palette,copy,0,&bg_ticket);bg_phase=0;}
void bg_test_cancel(void){bg_return=punisher_bg_cancel(&bg_banks,bg_commit_ticket);}
void bg_test_commit(void)
{bg_return=punisher_bg_commit(&bg_banks,bg_commit_ticket,wait_safe,store,select_bank,0);bg_phase=0;}
