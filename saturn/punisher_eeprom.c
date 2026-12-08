#include "punisher_eeprom.h"
enum { COMMAND,READ,WRITE,WRITE_ALL,DONE };
enum { NONE,STORE,ERASE,ERASE_ALL,STORE_ALL };
void punisher_eeprom_init(PunisherEeprom *d,const uint8_t *initial)
{
    unsigned i;if(!d)return;
    for(i=0;i<128;i++)d->data[i]=initial?initial[i]:255;
    d->pins=d->shift=0;d->count=d->phase=d->address=d->bit=0;
    d->output=1;d->enabled=d->pending=d->value=0;
}
static void commit(PunisherEeprom *d)
{
    unsigned i;if(!d->enabled)return;
    if(d->pending==STORE)d->data[d->address]=d->value;
    else if(d->pending==ERASE)d->data[d->address]=255;
    else if(d->pending==STORE_ALL||d->pending==ERASE_ALL)
        for(i=0;i<128;i++)d->data[i]=d->pending==STORE_ALL?d->value:255;
}
void punisher_eeprom_write(PunisherEeprom *d,uint16_t pins)
{
    unsigned cs,oldcs,rising,di,op;
    if(!d)return;
    cs=pins&128u;oldcs=d->pins&128u;rising=(pins&64u)&&!(d->pins&64u);di=pins&1u;d->pins=pins;
    if(!cs){
        if(oldcs)commit(d);
        d->phase=COMMAND;d->count=0;d->shift=0;d->pending=NONE;d->output=1;return;
    }
    if(!oldcs){d->phase=COMMAND;d->count=0;d->shift=0;d->pending=NONE;d->output=1;}
    if(!rising)return;
    if(d->phase==READ){
        d->output=(d->data[d->address]>>(7-d->bit))&1u;
        if(++d->bit==8){d->bit=0;d->address=(d->address+1)&127u;}
    } else if(d->phase==WRITE||d->phase==WRITE_ALL){
        d->shift=(uint16_t)((d->shift<<1)|di);
        if(++d->count==8){d->value=(uint8_t)d->shift;d->pending=d->phase==WRITE?STORE:STORE_ALL;d->phase=DONE;d->output=0;}
    } else if(d->phase==COMMAND){
        if(!d->count&&!di)return; /* leading zero clocks */
        d->shift=(uint16_t)((d->shift<<1)|di);
        if(++d->count!=10)return;
        op=(d->shift>>7)&3u;d->address=d->shift&127u;d->count=0;d->shift=0;
        if(op==2){d->phase=READ;d->bit=0;d->output=0;}
        else if(op==1)d->phase=WRITE;
        else if(op==3){d->pending=ERASE;d->phase=DONE;}
        else {
            d->phase=DONE;
            switch(d->address>>5){
            case 0:d->enabled=0;break;
            case 1:d->phase=WRITE_ALL;break;
            case 2:d->pending=ERASE_ALL;break;
            case 3:d->enabled=1;break;
            }
        }
    }
}
uint16_t punisher_eeprom_read(const PunisherEeprom *d){return d?d->output:1;}
