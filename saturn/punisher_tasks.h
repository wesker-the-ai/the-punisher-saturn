#ifndef PUNISHER_TASKS_H
#define PUNISHER_TASKS_H
#include <stdint.h>

enum { PUNISHER_TASK_COUNT=16, PUNISHER_TASK_BYTES=0x20, PUNISHER_TASK_BASE=0x4e00 };
enum { PUNISHER_TASK_FREE=0, PUNISHER_TASK_WAIT=1, PUNISHER_TASK_READY=4,
       PUNISHER_TASK_RUNNING=8, PUNISHER_TASK_NEW=12, PUNISHER_TASK_HELD=16 };
typedef struct { uint32_t pc, user_sp; uint16_t sr; } PunisherTaskContext;

/* The original big-endian task records stay in the game's 64 KiB work RAM.
 * These are state transitions, not a coroutine/context-switch implementation. */
int punisher_task_create(uint8_t *ram, unsigned slot, uint32_t pc);
int punisher_task_cancel(uint8_t *ram, unsigned slot);
int punisher_task_hold(uint8_t *ram, unsigned slot);
int punisher_task_wake(uint8_t *ram, unsigned slot, uint16_t timer);
int punisher_task_sleep(uint8_t *ram, unsigned slot, const PunisherTaskContext *state, uint16_t delay);
int punisher_task_yield(uint8_t *ram, unsigned slot, const PunisherTaskContext *state);
void punisher_tasks_tick(uint8_t *ram);
unsigned punisher_task_state(const uint8_t *ram, unsigned slot);
/* 1 runnable/context prepared, 0 not runnable, -1 invalid arguments. */
int punisher_task_resume(uint8_t *ram, unsigned slot, PunisherTaskContext *state);
/* Original scan at 0x8b8: first state >= 4, including HELD. Returns 16
 * at end, -1 for invalid input. No wrap, timer tick or interrupt gate. */
int punisher_tasks_find_dispatch(const uint8_t *ram, unsigned first);
/* Publish the original current-task pointer (FF5004), then prepare context.
 * HELD returns 0 without touching state/context, as the original dispatch does.
 * Unknown states fail before mutation. No SH-2 stack switch occurs here. */
int punisher_task_dispatch(uint8_t *ram, unsigned slot, PunisherTaskContext *state);
#endif
