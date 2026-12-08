/* Private integration payload. The 67A2 hook stops at an explicit boundary;
 * it does not implement the next game routine. */
#include "punisher_task_call.h"
#include "punisher_coroutine.h"
register PunisherCpuState *R __asm__("r14");
PunisherCpuState abi_cpu;
uint8_t RAMB[65536],abi_paused_ram[65536],ROMB[1],*OPB,*PAGE[256];
uint32_t punisher_lift_return_pc;
volatile uint32_t abi_fault,abi_done,abi_boundary,abi_result;
static PunisherCoroutine scheduler,worker;
static uint8_t stack[2048] __attribute__((aligned(8)));
extern void f_6770(void);
uint32_t IOR8(uint32_t a){(void)a;abi_fault++;return 0;}
uint32_t IOR16(uint32_t a){return IOR8(a);}
uint32_t IOR32(uint32_t a){return IOR8(a);}
void IOW8(uint32_t a,uint32_t v){(void)a;(void)v;abi_fault++;}
void IOW16(uint32_t a,uint32_t v){IOW8(a,v);}
void IOW32(uint32_t a,uint32_t v){IOW8(a,v);}
void f_badjump(uint32_t a){abi_fault=a?a:1;}
void f_unhandled(uint32_t a){abi_fault=a?a:1;}
void f_dispatch(uint32_t pc);
extern void f_160(void);
void f_dispatch(uint32_t pc){if(pc==0x160)f_160();else f_badjump(pc);}
void f_67a2(void){abi_boundary++;}
void f_a06(void)
{
    uint32_t pc;uint16_t sr=punisher_cpu_ccr(R);
    if(punisher_task_call_save(RAMB,1,R,sr,PUNISHER_CALL_SLEEP)) {abi_fault=1;return;}
    punisher_coroutine_switch(&worker,&scheduler);
    if(punisher_task_call_restore(RAMB,1,R,&pc,&sr)) {abi_fault=2;return;}
    punisher_lift_return_pc=pc;
}
static void entry(void *arg){(void)arg;f_6770();}
static void done(void)
{
    abi_done=1;punisher_coroutine_switch(&worker,&scheduler);
    for(;;){}
}
void first_task_test(void)
{
    unsigned i;PunisherTaskContext state;
    R=&abi_cpu;abi_fault=abi_done=abi_boundary=abi_result=0;
    for(i=0;i<65536;i++)RAMB[i]=0;
    for(i=0;i<8;i++)R->d[i]=R->a[i]=0;
    R->ccz=R->ccn=R->ccc=R->ccv=R->ccx=0;
    PAGE[255]=RAMB;
    if(punisher_task_create(RAMB,1,0x6770) ||
       punisher_task_coroutine_init(&worker,stack,sizeof stack,R,entry,0,done) ||
       punisher_task_dispatch(RAMB,1,&state)!=1) {abi_result=0xbad;return;}
    R->a[7]=state.user_sp;
    punisher_coroutine_switch(&scheduler,&worker);
    for(i=0;i<65536;i++)abi_paused_ram[i]=RAMB[i];
    if(abi_fault || abi_done || abi_boundary || punisher_task_state(RAMB,1)!=1) {abi_result=0xbad;return;}
    punisher_tasks_tick(RAMB);
    if(punisher_task_dispatch(RAMB,1,&state)!=1) {abi_result=0xbad;return;}
    for(i=0;i<8;i++){R->d[i]=0xdeadbeef;R->a[i]=0xfeedface;}
    R->ccz=R->ccn=R->ccc=R->ccv=R->ccx=99;
    punisher_coroutine_switch(&scheduler,&worker);
    abi_result=(!abi_fault && abi_done==1 && abi_boundary==1)?0x600d:0xbad;
}
