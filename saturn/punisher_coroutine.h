#ifndef PUNISHER_COROUTINE_H
#define PUNISHER_COROUTINE_H
#include <stdint.h>
#include <stddef.h>

/* SH-2 ABI callee-saved registers, native pointers only. Never store this
 * structure in the original 68000 task records or use a logical USP as SP. */
typedef struct { uint32_t r[8]; uint32_t pr; } PunisherCoroutine;
typedef void (*PunisherCoroutineEntry)(void *);
typedef void (*PunisherCoroutineFinish)(void);

/* Stack and contexts must remain alive until the coroutine is discarded.
 * finish must switch away and never return. No preemption/IRQ support. */
int punisher_coroutine_init(PunisherCoroutine *context, void *stack, size_t bytes,
    PunisherCoroutineEntry entry, void *argument, PunisherCoroutineFinish finish);
void punisher_coroutine_switch(PunisherCoroutine *from, const PunisherCoroutine *to);
#endif
