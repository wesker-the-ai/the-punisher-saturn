#include "punisher_task_call.h"
#include "punisher_decimal.h"
#include "cpsdash_video_ram.h"
register PunisherCpuState *R __asm__("r14");
PunisherCpuState player_cpu;
uint8_t RAMB[65536],ROMB[1],*OPB,*PAGE[256];
CpsDashVideoRam player_video;
uint32_t punisher_lift_return_pc;
volatile uint32_t player_fault,player_dispatch;
uint32_t player_entry,player_chain;
volatile uint8_t player_pages_used[256];
uint32_t IOR8(uint32_t a){player_fault=a?a:1;return 0;}
uint32_t IOR16(uint32_t a){return IOR8(a);}
uint32_t IOR32(uint32_t a){return IOR8(a);}
void IOW8(uint32_t a,uint32_t v){(void)v;player_fault=a?a:1;}
void IOW16(uint32_t a,uint32_t v){IOW8(a,v);}
void IOW32(uint32_t a,uint32_t v){IOW8(a,v);}
void f_badjump(uint32_t a){if(!player_fault)player_fault=a?a:1;}
void f_unhandled(uint32_t a){f_badjump(a);}
uint32_t f_abcd(uint32_t d,uint32_t s,int *x){return punisher_abcd(d,s,x);}
uint32_t f_sbcd(uint32_t d,uint32_t s,int *x){return punisher_sbcd(d,s,x);}
uint32_t f_roxl(uint32_t v,int n,int width,int *x)
{ uint32_t b,mask;int right=width<0;if(right)width=-width;mask=width==32?~0u:(1u<<width)-1;v&=mask;while(n-->0){if(right){b=v&1;v=(v>>1)|((uint32_t)(*x!=0)<<(width-1));}else{b=v>>(width-1);v=((v<<1)|(uint32_t)(*x!=0))&mask;}*x=(int)b;}return v; }
#ifdef PUNISHER_SCHEDULER_STEP
#include "punisher_scheduler_step.h"
uint32_t player_scheduler_sr;
#endif
#ifdef PUNISHER_TASK_ROUND
#include "punisher_task_round.h"
uint32_t player_round_mask;
#endif
#ifdef PUNISHER_TASK_CYCLE
#include "punisher_task_cycle.h"
uint32_t player_cycle_slot;
#endif
extern void f_dispatch(uint32_t);
void player_test_run(void){unsigned i;R=&player_cpu;player_fault=player_dispatch=0;for(i=0;i<256;i++)player_pages_used[i]=0;punisher_lift_return_pc=0;
#ifdef PUNISHER_SCHEDULER_STEP
{uint16_t sr=(uint16_t)player_scheduler_sr;int result;punisher_lift_return_pc=player_entry;result=punisher_scheduler_step(RAMB,&player_cpu,f_dispatch,&punisher_lift_return_pc,&sr,&player_fault,&player_round_mask);player_scheduler_sr=sr;if(result&&!player_fault)player_fault=0xed000000u|((uint32_t)-result&65535);}
#elif defined(PUNISHER_TASK_ROUND)
{int result=punisher_task_round(RAMB,&player_cpu,f_dispatch,&punisher_lift_return_pc,&player_fault,&player_round_mask);if(result&&!player_fault)player_fault=0xee000000u|((uint32_t)-result&65535);}
#elif defined(PUNISHER_TASK_CYCLE)
{int result=punisher_task_cycle(RAMB,&player_cpu,player_cycle_slot,f_dispatch,&punisher_lift_return_pc,&player_fault);if(result&&!player_fault)player_fault=0xef000000u|((uint32_t)-result&65535);}
#else
f_dispatch(player_entry?player_entry:0x17216);
#endif

if(player_chain&&!player_fault){
static const uint32_t entries[3]={0x8fbb0,0x9620a,0x14c2e};
static const uint32_t returns[4]={0x7d54,0x7d5a,0x7d60,0x7d66};
for(i=0;i<3;i++){
uint32_t sp,j;if(punisher_lift_return_pc!=returns[i]){player_fault=returns[i];return;}
R->a[7]-=4;sp=R->a[7]&65535;
for(j=0;j<4;j++)RAMB[(sp+j)&65535]=(uint8_t)(returns[i+1]>>(24-8*j));
f_dispatch(entries[i]);if(player_fault)return;
}
}
}
