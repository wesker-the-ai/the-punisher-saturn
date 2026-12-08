#define cache_test cache_prepare
#include "cache_test.c"
#undef cache_test
#include "punisher_present.h"
PunisherPresenter present_state;
volatile uint32_t present_events,present_errors,present_rejections;
volatile int present_return,present_retry;
volatile int present_interval,present_mode;
void vdp1_sync_interval_set(int8_t interval){present_interval=interval;}
void vdp1_sync_mode_set(vdp_sync_mode_t mode){present_mode=mode;}
static void event(unsigned n){present_events=present_events*10u+n;}
void vdp1_sync_wait(void){event(1);}
void vdp1_sync_cmdt_put(const vdp1_cmdt_t *cmd,uint16_t count,uint16_t index)
{
    unsigned i,j;PunisherUpload u[2];unsigned n=punisher_cache_uploads(&cache_state,u);
    if(present_events!=1||index)present_errors++;
    for(i=0;i<n;i++)for(j=0;j<u[i].bytes/2u;j++)
        if(((volatile uint16_t *)(uintptr_t)u[i].destination)[j]!=((const uint16_t *)u[i].source)[j])present_errors++;
    for(i=0;i<count*16u;i++)((volatile uint16_t *)0x25c00000u)[i]=((const uint16_t *)cmd)[i];
    event(2);
}
void vdp1_sync_put_wait(void){event(3);}
void vdp1_sync_render(void){event(4);}
void vdp1_sync(void){event(5);}
#define REJECT(p,c,f,list,cap) do { \
    if(punisher_present_submit(p,c,f,list,cap)!=-1||present_events)present_errors++; \
    present_rejections++; } while(0)
void cache_test(void)
{
    unsigned saved;cache_prepare();punisher_present_init(&present_state);present_state.bank=cache_bank;
    present_events=0;present_errors=0;present_rejections=0;
    REJECT(0,&cache_state,&cache_frame_result,cache_commands.list,515);
    REJECT(&present_state,0,&cache_frame_result,cache_commands.list,515);
    REJECT(&present_state,&cache_state,0,cache_commands.list,515);
    REJECT(&present_state,&cache_state,&cache_frame_result,0,515);
    REJECT(&present_state,&cache_state,&cache_frame_result,cache_commands.list,2);
    REJECT(&present_state,&cache_state,&cache_frame_result,(vdp1_cmdt_t *)((uint8_t *)cache_commands.list+2),515);
    present_state.initialized=0;
    REJECT(&present_state,&cache_state,&cache_frame_result,cache_commands.list,515);
    present_state.initialized=1;present_state.bank=2;
    REJECT(&present_state,&cache_state,&cache_frame_result,cache_commands.list,515);
    present_state.bank=cache_bank;
    saved=cache_frame_result.draw.commands;cache_frame_result.draw.commands=2049;
    REJECT(&present_state,&cache_state,&cache_frame_result,cache_commands.list,4096);
    cache_frame_result.draw.commands=saved;
    present_return=punisher_present_submit(&present_state,&cache_state,&cache_frame_result,cache_commands.list,515);
    present_retry=punisher_present_submit(&present_state,&cache_state,&cache_frame_result,cache_commands.list,515);
}
