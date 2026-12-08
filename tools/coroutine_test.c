/* Host p-code test payload compiled to SH-2; not a Saturn game entry. */
#include "punisher_coroutine.h"
PunisherCoroutine scheduler,workers[2];
static uint8_t stacks[2][1024] __attribute__((aligned(8)));
volatile uint32_t coroutine_result,trace_count,trace[16],finished;
static unsigned current;
static void done(void)
{
    finished|=1u<<current;
    punisher_coroutine_switch(&workers[current],&scheduler);
    for(;;) {}
}
static void worker(void *arg)
{
    unsigned id=(unsigned)(uintptr_t)arg,i;
    volatile uint32_t local=0x12340000u+id;
    for(i=0;i<3;i++) {
        trace[trace_count++]=(id<<16)|i;
        local+=17;
        punisher_coroutine_switch(&workers[id],&scheduler);
        if(local!=0x12340000u+id+(i+1)*17)coroutine_result=0xbad;
    }
}
void coroutine_test(void)
{
    unsigned i,id;
    coroutine_result=0;trace_count=0;finished=0;
    for(id=0;id<2;id++)
        if(punisher_coroutine_init(&workers[id],stacks[id],sizeof stacks[id],worker,
            (void *)(uintptr_t)id,done)) {coroutine_result=0xbad;return;}
    for(i=0;i<4;i++)for(id=0;id<2;id++) {
        current=id;
        punisher_coroutine_switch(&scheduler,&workers[id]);
    }
    if(coroutine_result || trace_count!=6 || finished!=3) {coroutine_result=0xbad;return;}
    for(i=0;i<6;i++)if(trace[i]!=(((i%2)<<16)|(i/2))) {
        coroutine_result=0xbad;return;
    }
    coroutine_result=0x600d;
}
