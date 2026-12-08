#include "punisher_tasks.h"

static uint16_t get16(const uint8_t *p) { return (uint16_t)((p[0]<<8)|p[1]); }
static uint32_t get32(const uint8_t *p) { return ((uint32_t)get16(p)<<16)|get16(p+2); }
static void put16(uint8_t *p,uint16_t v) { p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v; }
static void put32(uint8_t *p,uint32_t v) { put16(p,(uint16_t)(v>>16));put16(p+2,(uint16_t)v); }
static uint8_t *record(uint8_t *ram,unsigned slot)
{
    return ram && slot<PUNISHER_TASK_COUNT ? ram+PUNISHER_TASK_BASE+slot*PUNISHER_TASK_BYTES : 0;
}
static void save_context(uint8_t *p,const PunisherTaskContext *state)
{
    put16(p+4,state->sr);put32(p+6,state->pc);put32(p+10,state->user_sp);
}
/* Original trap #0, handler 0x9ce: replace state/delay and entry PC only. */
int punisher_task_create(uint8_t *ram,unsigned slot,uint32_t pc)
{
    uint8_t *p=record(ram,slot);if(!p)return -1;
    put16(p,PUNISHER_TASK_NEW);put16(p+2,0);put32(p+6,pc);return 0;
}
/* Original trap #2, handler 0x9fa: stale fields are intentionally preserved. */
int punisher_task_cancel(uint8_t *ram,unsigned slot)
{
    uint8_t *p=record(ram,slot);if(!p)return -1;
    put16(p,PUNISHER_TASK_FREE);return 0;
}
/* Original trap #5, handler 0xa6c. */
int punisher_task_hold(uint8_t *ram,unsigned slot)
{
    uint8_t *p=record(ram,slot);if(!p)return -1;
    put16(p,PUNISHER_TASK_HELD);put16(p+2,0);return 0;
}
/* Original trap #6, handler 0xa82. A nonzero timer does not imply WAIT. */
int punisher_task_wake(uint8_t *ram,unsigned slot,uint16_t timer)
{
    uint8_t *p=record(ram,slot);if(!p)return -1;
    put16(p,PUNISHER_TASK_READY);put16(p+2,timer);return 0;
}
/* Original trap #3, handler 0xa12. Zero means HELD, not a one-frame sleep. */
int punisher_task_sleep(uint8_t *ram,unsigned slot,const PunisherTaskContext *state,uint16_t delay)
{
    uint8_t *p=record(ram,slot);if(!p||!state)return -1;
    put16(p,delay?PUNISHER_TASK_WAIT:PUNISHER_TASK_HELD);put16(p+2,delay);
    save_context(p,state);return 0;
}
/* Original trap #4, handler 0xa48. Existing delay is not overwritten. */
int punisher_task_yield(uint8_t *ram,unsigned slot,const PunisherTaskContext *state)
{
    uint8_t *p=record(ram,slot);if(!p||!state)return -1;
    put16(p,PUNISHER_TASK_READY);save_context(p,state);return 0;
}
/* Timer body shared by the IRQ and the main loop. The caller owns the gates. */
void punisher_tasks_tick(uint8_t *ram)
{
    unsigned i;if(!ram)return;
    for(i=0;i<PUNISHER_TASK_COUNT;i++) {
        uint8_t *p=record(ram,i);
        if(get16(p)==PUNISHER_TASK_WAIT) {
            uint16_t left=(uint16_t)(get16(p+2)-1);put16(p+2,left);
            if(!left)put16(p,PUNISHER_TASK_READY);
        }
    }
}
unsigned punisher_task_state(const uint8_t *ram,unsigned slot)
{
    return ram && slot<PUNISHER_TASK_COUNT ? get16(ram+PUNISHER_TASK_BASE+slot*PUNISHER_TASK_BYTES) : 0xffffu;
}
/* Dispatch table at 0x936: READY -> 0x954, RUNNING -> 0x95a, NEW -> 0x96a.
 * The source loop counter is 15-slot, so its stack table is indexed in reverse. */
int punisher_task_resume(uint8_t *ram,unsigned slot,PunisherTaskContext *state)
{
    uint8_t *p=record(ram,slot);unsigned status;
    if(!p||!state)return -1;
    status=get16(p);
    if(status!=PUNISHER_TASK_READY && status!=PUNISHER_TASK_RUNNING && status!=PUNISHER_TASK_NEW)return 0;
    state->pc=get32(p+6);
    if(status==PUNISHER_TASK_NEW) {
        state->sr=0;
        state->user_sp=0x00ff514au+slot*0xa0u;
    } else {
        state->sr=get16(p+4);
        state->user_sp=get32(p+10);
    }
    put16(p,PUNISHER_TASK_RUNNING);
    return 1;
}

int punisher_tasks_find_dispatch(const uint8_t *ram,unsigned first)
{
    unsigned i;
    if(!ram || first>PUNISHER_TASK_COUNT)return -1;
    for(i=first;i<PUNISHER_TASK_COUNT;i++)
        if(punisher_task_state(ram,i)>=PUNISHER_TASK_READY)return (int)i;
    return PUNISHER_TASK_COUNT;
}

int punisher_task_dispatch(uint8_t *ram,unsigned slot,PunisherTaskContext *state)
{
    unsigned status;
    if(!ram || slot>=PUNISHER_TASK_COUNT || !state)return -1;
    status=punisher_task_state(ram,slot);
    if(status!=PUNISHER_TASK_READY && status!=PUNISHER_TASK_RUNNING &&
       status!=PUNISHER_TASK_NEW && status!=PUNISHER_TASK_HELD)return -1;
    /* LEA absolute short FF4E00 sign-extends to FFFF4E00 on the 68000.
     * Preserve that representation in the game's pointer field. */
    put32(ram+0x5004,0xffff4e00u+slot*PUNISHER_TASK_BYTES);
    if(status==PUNISHER_TASK_HELD)return 0;
    return punisher_task_resume(ram,slot,state);
}
