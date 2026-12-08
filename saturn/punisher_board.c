#include "punisher_board.h"
void punisher_board_init(PunisherBoard *b,uint8_t *page_f1,const uint8_t *eeprom)
{
    unsigned i;
    punisher_eeprom_init(&b->eeprom,eeprom);
    b->players=0xffffu;b->system=0xffffu;b->coin_control=0;b->dips[0]=b->dips[1]=b->dips[2]=0xff;
    for(i=0;i<64;i++)b->registers[i]=0;
    b->page_f1=page_f1;b->unknown_reads=b->unknown_writes=b->last_unknown=0;
    for(i=0x8000;i<0xa000;i++)page_f1[i]=0xff;
    page_f1[0x9fff]=0x77;
}
uint32_t punisher_board_read16(PunisherBoard *b,uint32_t a)
{
    a&=0xfffffeu;
    if(a==0x800000u)return b->players;
    if(a==0x800018u)return b->system;
    if(a==0x80001au||a==0x80001cu||a==0x80001eu)return ((uint32_t)b->dips[(a-0x80001au)/2]<<8)|0xffu;
    if(a==0x80014eu)return 0x0c00u;
    if(a>=0xf18000u&&a<0xf1a000u){
        if(a==0xf1801eu)return 0xffffu;
        if(a==0xf19ffeu)return 0xff77u;
        return 0xff00u|b->page_f1[(a&0xffffu)+1];
    }
    if(a==0xf1c006u)return punisher_eeprom_read(&b->eeprom);
    b->unknown_reads++;b->last_unknown=a;return 0xffffu;
}
void punisher_board_write(PunisherBoard *b,uint32_t a,uint32_t v,unsigned bytes)
{
    a&=0xffffffu;
    if(a>=0x800100u&&a<0x800180u&&bytes==2&&!(a&1)){b->registers[(a-0x800100u)/2]=(uint16_t)v;return;}
    if(a==0x800030u&&bytes==1){b->coin_control=(uint8_t)v;return;}
    if(a>=0xf18000u&&a<0xf1a000u){
        if(bytes==2){b->page_f1[a&0xffffu]=(uint8_t)(v>>8);b->page_f1[(a&0xffffu)+1]=(uint8_t)v;}
        else b->page_f1[a&0xffffu]=(uint8_t)v;
        return;
    }
    if((a&~1u)==0xf1c006u){if(bytes==2||(a&1))punisher_eeprom_write(&b->eeprom,(uint16_t)(v&0xff));return;}
    b->unknown_writes++;b->last_unknown=a;
}
