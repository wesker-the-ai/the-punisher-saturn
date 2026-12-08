#include "punisher_inputs.h"
void punisher_inputs_latch(PunisherInputs *inputs,uint8_t system,uint16_t players)
{
    if(inputs){inputs->system=system;inputs->players=players;}
}
int punisher_inputs_read8(const PunisherInputs *inputs,uint32_t address,uint8_t *value)
{
    if(!inputs||!value)return -1;
    switch(address&0xffffffu){
    case 0x800018:*value=inputs->system;return 0;
    case 0x800000:*value=(uint8_t)(inputs->players>>8);return 0;
    case 0x800001:*value=(uint8_t)inputs->players;return 0;
    default:return -1;
    }
}
int punisher_inputs_read16(const PunisherInputs *inputs,uint32_t address,uint16_t *value)
{
    if(!inputs||!value||(address&0xffffffu)!=0x800000)return -1;
    *value=inputs->players;return 0;
}
