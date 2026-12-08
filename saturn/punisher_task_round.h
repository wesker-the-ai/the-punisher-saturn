#ifndef PUNISHER_TASK_ROUND_H
#define PUNISHER_TASK_ROUND_H
#include "punisher_task_cycle.h"
/* Observed cooperative scan 888 -> 8CE. Reads each original task record;
 * no caller-provided schedule or CPU reload between selected tasks.
 * READY/RUNNING use task_cycle's bounded continuations. NEW/HELD and a
 * restart request fail explicitly. IRQ delivery remains outside this call. */
int punisher_task_round(uint8_t *ram,PunisherCpuState *cpu,
    PunisherCycleDispatch dispatch,uint32_t *pc,volatile uint32_t *fault,
    uint32_t *executed_mask);
#endif
