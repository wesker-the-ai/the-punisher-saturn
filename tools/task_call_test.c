/* Two synthetic tasks exercise original logical register frames plus native
 * stack switching. No arcade function is substituted by this fixture. */
#include "punisher_task_call.h"
#include "punisher_coroutine.h"
PunisherCpuState call_cpu;
uint8_t call_ram[65536];
volatile uint32_t call_result,call_finished;
static PunisherCoroutine scheduler,workers[2];
static uint8_t stacks[2][1024] __attribute__((aligned(8)));
static unsigned current;
static void put32(uint8_t *p,uint32_t value)
{
    p[0]=(uint8_t)(value>>24);p[1]=(uint8_t)(value>>16);
    p[2]=(uint8_t)(value>>8);p[3]=(uint8_t)value;
}
static void done(void)
{
    call_finished|=1u<<current;
    punisher_task_cancel(call_ram,current);
    punisher_coroutine_switch(&workers[current],&scheduler);
    for(;;) {}
}
static void worker(void *arg)
{
    unsigned id=(unsigned)(uintptr_t)arg,i,j;
    for(i=0;i<3;i++) {
        uint32_t expected[16],pc=0;uint16_t sr=0;
        uint16_t saved_sr=(uint16_t)((i*11+id*7)&31);
        unsigned kind=i&1;
        for(j=0;j<8;j++) {
            call_cpu.d[j]=expected[j]=0x12340000u+id*0x1000+i*0x100+j;
            call_cpu.a[j]=expected[8+j]=0xabcd0000u+id*0x1000+i*0x100+j;
        }
        call_cpu.d[0]=expected[0]=1;
        call_cpu.a[5]=expected[13]=0xffff8000u;
        call_cpu.a[7]=expected[15]=0xff6000u+id*0x100;
        put32(call_ram+(call_cpu.a[7]&65535),0x6800u+id*2);
        if(punisher_task_call_save(call_ram,id,&call_cpu,saved_sr,kind)) {call_result=0xbad;return;}
        punisher_coroutine_switch(&workers[id],&scheduler);
        if(punisher_task_call_restore(call_ram,id,&call_cpu,&pc,&sr) ||
           pc!=0x6800u+id*2 || sr!=saved_sr || punisher_cpu_ccr(&call_cpu)!=saved_sr) {
            call_result=0xbad;return;
        }
        expected[15]+=4; /* The original RTS consumes its return address. */
        for(j=0;j<8;j++)if(call_cpu.d[j]!=expected[j] || call_cpu.a[j]!=expected[8+j]) {
            call_result=0xbad;return;
        }
    }
}
void task_call_test(void)
{
    unsigned i,id,j;PunisherTaskContext state;
    call_result=0;call_finished=0;
    for(j=0;j<65536;j++)call_ram[j]=0;
    for(id=0;id<2;id++) {
        if(punisher_coroutine_init(&workers[id],stacks[id],sizeof stacks[id],worker,
            (void *)(uintptr_t)id,done)) {call_result=0xbad;return;}
        punisher_task_create(call_ram,id,0x6770);
    }
    for(i=0;i<4;i++) {
        punisher_tasks_tick(call_ram);
        for(id=0;id<2;id++) {
            /* Poison the shared logical CPU before every resume. */
            for(j=0;j<8;j++){call_cpu.d[j]=0xdeadbeef;call_cpu.a[j]=0xfeedface;}
            call_cpu.ccz=call_cpu.ccn=call_cpu.ccc=call_cpu.ccv=call_cpu.ccx=99;
            if(punisher_task_dispatch(call_ram,id,&state)!=1) {call_result=0xbad;return;}
            current=id;punisher_coroutine_switch(&scheduler,&workers[id]);
        }
    }
    if(call_result || call_finished!=3 || punisher_task_state(call_ram,0)!=0 ||
        punisher_task_state(call_ram,1)!=0) {call_result=0xbad;return;}
    call_result=0x600d;
}
