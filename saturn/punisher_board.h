#ifndef PUNISHER_BOARD_H
#define PUNISHER_BOARD_H
#include <stdint.h>
#include "punisher_eeprom.h"
/* Board I/O the 68000 program sees, as observed in MAME 0.289:
 *   800000        player inputs (word, active low)
 *   800018        system inputs in the high byte (active low)
 *   80001A-80001E reads FFFF
 *   800030        coin control (byte, write only)
 *   800100-80017E video registers (words, write only), 80014E reads 0C00
 *   F18000-F19FFF RAM shared with the sound CPU, odd bytes; high byte reads FF
 *   F1C006        serial EEPROM
 * There is no sound CPU here: it is modelled as always ready (F1801F reads
 * FF) and alive (F19FFF reads 77), which is what MAME returned in every
 * recorded read. The shared RAM itself lives in the page given at init so
 * that accesses through address registers reach the same bytes. */
typedef struct {
    PunisherEeprom eeprom;
    uint16_t players,system,registers[64];
    uint8_t coin_control;
    uint8_t dips[3];             /* DIP switches A, B, C as the board reads them (80001A, 1C, 1E; a bit at 0 is a switch on). FF: MAME's defaults. Switch C bit 5 at 0: sound in the demonstration */
    uint8_t *page_f1;            /* 64 KiB mapped at F10000 */
    uint32_t unknown_reads,unknown_writes,last_unknown;
} PunisherBoard;
void punisher_board_init(PunisherBoard *board,uint8_t *page_f1,const uint8_t *eeprom);
/* Word at an even address. */
uint32_t punisher_board_read16(PunisherBoard *board,uint32_t address);
/* bytes is 1 or 2; a word write takes an even address. */
void punisher_board_write(PunisherBoard *board,uint32_t address,uint32_t value,unsigned bytes);
#endif
