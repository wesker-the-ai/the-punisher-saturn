#ifndef CPSDASH_IRQ_IO_H
#define CPSDASH_IRQ_IO_H
#include "punisher_inputs.h"
#include "cpsdash_palette_latch.h"
/* Observed IRQ ports only. Register outputs still need a Saturn renderer. */
typedef struct {
    PunisherInputs inputs;
    uint16_t registers[64];
    uint32_t written[2];
    uint8_t video_status,coin_control,qsound_ready,qsound_mailbox[32];
    uint32_t qsound_written;
    uint8_t registers_seeded;
    CpsDashPaletteLatch *palette;
    const CpsDashVideoRam *video;
} CpsDashIrqIo;
void cpsdash_irq_io_init(CpsDashIrqIo *io,uint8_t system,uint16_t players,uint8_t video_status,uint8_t qsound_ready);
void cpsdash_irq_io_latch(CpsDashIrqIo *io,uint8_t system,uint16_t players,uint8_t video_status,uint8_t qsound_ready);
int cpsdash_irq_io_read8(const CpsDashIrqIo *io,uint32_t address,uint8_t *value);
int cpsdash_irq_io_read16(const CpsDashIrqIo *io,uint32_t address,uint16_t *value);
int cpsdash_irq_io_write8(CpsDashIrqIo *io,uint32_t address,uint8_t value);
int cpsdash_irq_io_write16(CpsDashIrqIo *io,uint32_t address,uint16_t value);
/* Seed initial write-only hardware registers from 64 big-endian words. */
int cpsdash_irq_io_seed_registers(CpsDashIrqIo *io,const uint8_t *registers,size_t bytes);
int cpsdash_irq_io_bind_palette(CpsDashIrqIo *io,CpsDashPaletteLatch *palette,const CpsDashVideoRam *video);
/* -1 invalid, 0 neither seeded nor written, 1 valid current register. */
int cpsdash_irq_io_register(const CpsDashIrqIo *io,uint32_t address,uint16_t *value);
#endif
