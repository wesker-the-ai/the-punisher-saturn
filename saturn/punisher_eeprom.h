#ifndef PUNISHER_EEPROM_H
#define PUNISHER_EEPROM_H
#include <stdint.h>
/* 93C46 x8 logical serial device. DI=bit0, CLK=bit6, CS=bit7 on F1C006.
 * Writes commit when CS falls; programming delay is currently zero.
 * Storage import/export is the caller's responsibility, not file I/O here. */
typedef struct {
    uint8_t data[128];
    uint16_t pins,shift;
    uint8_t count,phase,address,bit,output,enabled,pending,value;
} PunisherEeprom;
void punisher_eeprom_init(PunisherEeprom *device,const uint8_t *initial);
void punisher_eeprom_write(PunisherEeprom *device,uint16_t pins);
uint16_t punisher_eeprom_read(const PunisherEeprom *device);
#endif
