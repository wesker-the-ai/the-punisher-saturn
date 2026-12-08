#ifndef PUNISHER_TASK_CYCLE_H
#define PUNISHER_TASK_CYCLE_H
#include "punisher_task_call.h"
typedef void (*PunisherCycleDispatch)(uint32_t pc);
/* Bounded cooperative cycle for the observed slots, including active gameplay state 8. Caller must
 * bind the translator's r14 to cpu. Starts at logical scheduler 924 and ends
 * at 94A, including original RAM context frames. Does not scan slots or tick
 * IRQs, handle NEW tasks, or support preemption inside the cycle. */
int punisher_task_cycle(uint8_t *ram,PunisherCpuState *cpu,unsigned slot,
    PunisherCycleDispatch dispatch,uint32_t *logical_pc,volatile uint32_t *fault);
#endif
