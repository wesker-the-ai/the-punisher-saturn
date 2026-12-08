#ifndef PUNISHER_GAME_RUNTIME_H
#define PUNISHER_GAME_RUNTIME_H
#include "punisher_task_call.h"
#include "cpsdash_irq_io.h"
#include "cpsdash_object_latch.h"
extern PunisherCpuState player_cpu;
extern uint8_t RAMB[65536],*PAGE[256],runtime_rom_high[65536];
extern uint8_t runtime_rom_low[16][65536];
extern CpsDashVideoRam player_video;
extern CpsDashIrqIo game_io;
extern CpsDashPaletteLatch game_palette;
extern CpsDashObjectLatch game_objects;
extern uint32_t game_pc,game_sr,game_round_mask,game_ticks;
extern volatile uint32_t player_fault,player_dispatch;
int game_runtime_begin(const uint8_t regs[128]);
int game_runtime_step(uint16_t players);
/* Unbounded step with live inputs (PUNISHER_FREE_RUN builds only). */
int game_runtime_step_free(uint8_t system,uint16_t players);
#endif
