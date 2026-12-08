#ifndef PUNISHER_INPUTS_H
#define PUNISHER_INPUTS_H
#include <stdint.h>
/* Raw active-low board latches consumed by C3A. Pad mapping is separate. */
typedef struct { uint16_t players;uint8_t system; } PunisherInputs;
void punisher_inputs_latch(PunisherInputs *inputs,uint8_t system,uint16_t players);
int punisher_inputs_read8(const PunisherInputs *inputs,uint32_t address,uint8_t *value);
int punisher_inputs_read16(const PunisherInputs *inputs,uint32_t address,uint16_t *value);
#endif
