#include "cpsdash_irq_io.h"
#include "punisher_cache.h"
#include <string.h>
CpsDashIrqIo test_io;
CpsDashPaletteLatch test_palette;
CpsDashVideoRam test_video;
uint8_t test_register_seed[128],test_raw[6144];
uint16_t test_colors[3072];
uint32_t test_fault,test_guards;
void *memcpy(void *d,const void *s,size_t n){uint8_t *a=d;const uint8_t *b=s;while(n--)*a++=*b++;return d;}
void *memset(void *d,int v,size_t n){uint8_t *a=d;while(n--)*a++=(uint8_t)v;return d;}
static void colors(void)
{
    unsigned i;for(i=0;i<3072;i++)test_colors[i]=punisher_palette_rgb555((uint16_t)(((unsigned)test_palette.bytes[i*2]<<8)|test_palette.bytes[i*2+1]));
}
void palette_test_init(void)
{
    unsigned i;uint16_t v=0;test_fault=test_guards=0;
    cpsdash_irq_io_init(&test_io,255,65535,255,255);
    cpsdash_palette_latch_init(&test_palette);
    if(cpsdash_irq_io_seed_registers(&test_io,test_register_seed,128)||
       cpsdash_irq_io_bind_palette(&test_io,&test_palette,&test_video)){test_fault=1;return;}
    for(i=0;i<64;i++)if(cpsdash_irq_io_register(&test_io,0x800100+i*2,&v)!=1||
       v!=(uint16_t)(((unsigned)test_register_seed[i*2]<<8)|test_register_seed[i*2+1]))test_fault=2;
    colors();
}
void palette_test_write(void){memcpy(test_video.bytes+0x14000,test_raw,6144);colors();}
void palette_test_trigger(void)
{
    if(cpsdash_irq_io_write16(&test_io,0x80014c,0x3f)||
       cpsdash_irq_io_write16(&test_io,0x80010a,0x9140))test_fault=3;
    colors();
}
void palette_test_guards(void)
{
    if(!cpsdash_irq_io_write16(&test_io,0x80014c,0x1f)&&
       cpsdash_irq_io_write16(&test_io,0x80010a,0x9140)==-1)test_guards++;
    if(!cpsdash_irq_io_write16(&test_io,0x80014c,0x3f)&&
       cpsdash_irq_io_write16(&test_io,0x80010a,0x9141)==-1)test_guards++;
}
