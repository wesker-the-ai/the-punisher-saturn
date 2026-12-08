#ifndef PUNISHER_TASK_CALL_H
#define PUNISHER_TASK_CALL_H
#include "punisher_tasks.h"
#include "punisher_coroutine.h"

/* Layout matches the lifter's Cpu; flags are boolean values. */
typedef struct {
    uint32_t d[8],a[8],ccz,ccn,ccc,ccv,ccx;
} PunisherCpuState;
enum { PUNISHER_CALL_SLEEP=0, PUNISHER_CALL_YIELD=1 };

/* Enter at A06/A3C with the original JSR return address already at logical
 * A7. Save the original 60-byte MOVEM frame in game RAM, then suspend the
 * task record. sr must be materialized by the translator, not guessed.
 * This helper does not switch the native stack. */
int punisher_task_call_save(uint8_t *ram,unsigned slot,PunisherCpuState *cpu,
    uint16_t sr,unsigned kind);
/* After dispatch has marked the task RUNNING, execute the original MOVEM
 * restore and RTS logically. Native C continuation remains on its own stack.
 * Reject any other continuation PC rather than silently restoring it. */
int punisher_task_call_restore(uint8_t *ram,unsigned slot,PunisherCpuState *cpu,
    uint32_t *return_pc,uint16_t *sr);
uint16_t punisher_cpu_ccr(const PunisherCpuState *cpu);
/* Initialize a translated task's native stack and its mandatory r14 Cpu
 * binding together. Unlike generic coroutine_init, this is a lifter entry. */
int punisher_task_coroutine_init(PunisherCoroutine *context,void *stack,size_t bytes,
    PunisherCpuState *cpu,PunisherCoroutineEntry entry,void *argument,
    PunisherCoroutineFinish finish);
/* Native gate for the original 9C4 wrapper, including its A4 save, CCR
 * effects and logical RTS. D0.w is a byte offset into the task table. */
int punisher_task_create_call(uint8_t *ram,PunisherCpuState *cpu,uint32_t *return_pc);
/* Original 9F2 wrapper: preserve A4/X, materialize MOVE.L flags and RTS. */
int punisher_task_cancel_call(uint8_t *ram,PunisherCpuState *cpu,uint32_t *return_pc);
/* On runnable dispatch (return 1), prepare the logical registers including
 * NEW's D0, A1/A4 and cleared CCR. Preserve high words of D0/D1. A return
 * of 0 does not prepare Cpu for execution; held-task scanning stays outside. */
int punisher_task_dispatch_cpu(uint8_t *ram,unsigned slot,PunisherCpuState *cpu);
#endif
