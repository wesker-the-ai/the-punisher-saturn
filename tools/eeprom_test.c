#include "punisher_eeprom.h"
volatile unsigned eeprom_test_result,eeprom_test_cases;
static PunisherEeprom test_device;
static void bit(unsigned b){punisher_eeprom_write(&test_device,(uint16_t)(128|b));punisher_eeprom_write(&test_device,(uint16_t)(192|b));punisher_eeprom_write(&test_device,(uint16_t)(128|b));}
static void command(unsigned c){int i;punisher_eeprom_write(&test_device,128);for(i=10;i>=0;i--)bit((c>>i)&1);}
static unsigned byte(void){unsigned i,v=0;for(i=0;i<8;i++){bit(0);v=(v<<1)|punisher_eeprom_read(&test_device);}return v;}
static unsigned read(unsigned a){unsigned v;command(0x300|a);v=byte();punisher_eeprom_write(&test_device,0);return v;}
static void store(unsigned a,unsigned v){int i;command(0x280|a);for(i=7;i>=0;i--)bit((v>>i)&1);for(i=0;i<8;i++)bit(0);punisher_eeprom_write(&test_device,0);}
void eeprom_test(void)
{
    uint8_t seed[128];unsigned i,v;eeprom_test_cases=0;eeprom_test_result=0;
    for(i=0;i<128;i++)seed[i]=(uint8_t)((i*37)^0xa5);
    punisher_eeprom_init(&test_device,seed);
    for(i=0;i<128;i++){if(read(i)!=seed[i])goto bad;eeprom_test_cases++;}
    store(7,0x12);if(read(7)!=seed[7])goto bad;eeprom_test_cases++;
    command(0x260);punisher_eeprom_write(&test_device,0);
    for(i=0;i<128;i++){v=(i*11)^0x5a;store(i,v);if(read(i)!=(v&255))goto bad;eeprom_test_cases++;}
    for(i=0;i<128;i++){command(0x380|i);punisher_eeprom_write(&test_device,0);if(read(i)!=255)goto bad;eeprom_test_cases++;}
    command(0x200);punisher_eeprom_write(&test_device,0);store(0,0);if(read(0)!=255)goto bad;eeprom_test_cases++;
    command(0x260);punisher_eeprom_write(&test_device,0);command(0x280);bit(0);bit(0);punisher_eeprom_write(&test_device,0);if(read(0)!=255)goto bad;eeprom_test_cases++;
    store(127,0x5a);store(0,0xa5);command(0x37f);if(byte()!=0x5a)goto bad;eeprom_test_cases++;if(byte()!=0xa5)goto bad;eeprom_test_cases++;punisher_eeprom_write(&test_device,0);
    eeprom_test_result=0x600d;return;
bad:eeprom_test_result=0xbad;
}
