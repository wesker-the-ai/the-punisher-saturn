#ifndef PUNISHER_SCHEDULER_STEP_H
#define PUNISHER_SCHEDULER_STEP_H
#include "punisher_task_round.h"
/* Cooperative kernel boundary: deliver IRQ2, execute the translated IRQ body,
 * restore its context, then scan and execute the ready tasks. The caller owns
 * VBlank timing and I/O latches and must bind r14 to cpu. Supported old PCs are
 * the read-only scan tails 8C6/8CA and the idle boundary 8CE, with SR=2000.
 * This is not a general preemptive interrupt implementation. */
int punisher_scheduler_step(uint8_t *ram,PunisherCpuState *cpu,
    PunisherCycleDispatch dispatch,uint32_t *pc,uint16_t *sr,
    volatile uint32_t *fault,uint32_t *executed_mask);
#endif
