#ifndef PUNISHER_LIVE_RUNTIME_H
#define PUNISHER_LIVE_RUNTIME_H
#include "punisher_task_call.h"
extern uint8_t RAMB[];
extern volatile uint32_t live_fault,live_graphics,live_cycles,live_waits;
extern const uint32_t live_expected_hashes[];
int punisher_live_run(void);
int live_present(void);
void live_idle_tick(void);
#endif
