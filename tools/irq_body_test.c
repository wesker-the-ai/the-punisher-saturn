/* Test bus verifies input/status latches and verifies every ordered hardware write.
 * It does not replay game RAM or implement Saturn device drivers. */
#define IOR8 unused_player_ior8
#define IOR16 unused_player_ior16
#define IOR32 unused_player_ior32
#define IOW8 unused_player_iow8
#define IOW16 unused_player_iow16
#define IOW32 unused_player_iow32
#define player_test_run unused_player_test_run
#include "player_test.c"
#undef player_test_run
#include "cpsdash_irq_io.h"
#include "cpsdash_object_latch.h"
#include "cpsdash_scroll.h"
#undef IOR8
#undef IOR16
#undef IOR32
#undef IOW8
#undef IOW16
#undef IOW32
typedef struct { uint32_t kind,width,address,value; } IrqBusEvent;
IrqBusEvent irq_bus_events[2048];
uint32_t irq_verify_bus=1,irq_bus_reads_total,irq_bus_writes_total;
uint32_t irq_bus_count,irq_bus_cursor,irq_inputs[4],irq_io_preserve;
CpsDashIrqIo irq_io;
CpsDashPaletteLatch irq_palette;
CpsDashObjectLatch irq_objects;
uint32_t irq_enable_objects;
uint32_t irq_enable_palette,irq_enable_register_seed;
uint8_t irq_register_seed[128];
uint32_t irq_enable_scroll,irq_scroll_y;
const uint8_t *irq_scroll_gfx;
uint16_t irq_background[384];
uint8_t irq_front[384];
static uint32_t scroll_mapper(void *p,uint16_t code){(void)p;return code;}
uint32_t irq_output_words[64],irq_output_valid[64],irq_coin_output,irq_sound_words[32],irq_sound_valid[32];
static uint32_t bus(unsigned kind,unsigned width,uint32_t address,uint32_t value)
{
    IrqBusEvent *event;
    if(kind==1)irq_bus_reads_total++;else irq_bus_writes_total++;
    if(!irq_verify_bus)return value;
    if(irq_bus_cursor>=irq_bus_count||irq_bus_cursor>=2048){
        if(!player_fault)player_fault=0xf0000001u;return 0;
    }
    event=&irq_bus_events[irq_bus_cursor++];
    if(event->kind!=kind||event->width!=width||event->address!=address||
       event->value!=value){
        if(!player_fault)player_fault=0xf0000002u;return 0;
    }
    return event->value;
}
uint32_t IOR8(uint32_t a){uint8_t v=0;if(cpsdash_irq_io_read8(&irq_io,a,&v)&&!player_fault)player_fault=a;return bus(1,8,a,v);}
uint32_t IOR16(uint32_t a){uint16_t v=0;if(cpsdash_irq_io_read16(&irq_io,a,&v)&&!player_fault)player_fault=a;return bus(1,16,a,v);}
uint32_t IOR32(uint32_t a){if(!player_fault)player_fault=a;return 0;}
void IOW8(uint32_t a,uint32_t v){bus(2,8,a,v&255);if(cpsdash_irq_io_write8(&irq_io,a,(uint8_t)v)&&!player_fault)player_fault=a;}
void IOW16(uint32_t a,uint32_t v){bus(2,16,a,v&65535);if(cpsdash_irq_io_write16(&irq_io,a,(uint16_t)v)&&!player_fault)player_fault=a;}
void IOW32(uint32_t a,uint32_t v){(void)v;if(!player_fault)player_fault=a;}
void player_test_run(void)
{
    unsigned i;uint16_t value;
    if(irq_io_preserve)cpsdash_irq_io_latch(&irq_io,(uint8_t)irq_inputs[0],(uint16_t)irq_inputs[1],(uint8_t)irq_inputs[2],(uint8_t)irq_inputs[3]);
    else cpsdash_irq_io_init(&irq_io,(uint8_t)irq_inputs[0],(uint16_t)irq_inputs[1],(uint8_t)irq_inputs[2],(uint8_t)irq_inputs[3]);
    if(!irq_io_preserve&&irq_enable_register_seed&&cpsdash_irq_io_seed_registers(&irq_io,irq_register_seed,128)){player_fault=0xf0000010u;return;}
    if(irq_enable_palette){
        if(!irq_io_preserve)cpsdash_palette_latch_init(&irq_palette);
        if(cpsdash_irq_io_bind_palette(&irq_io,&irq_palette,&player_video)){player_fault=0xf0000011u;return;}
    }
    /* CPS object buffering precedes execution of the next IRQ body. */
    if(irq_enable_objects){
        if(!irq_io_preserve)cpsdash_object_latch_init(&irq_objects);
        if(cpsdash_irq_io_register(&irq_io,0x800100u,&value)!=1||
           cpsdash_object_latch_capture(&irq_objects,&player_video,value)){
            player_fault=0xf0000012u;return;
        }
    }
    unused_player_test_run();
    if(irq_enable_scroll&&!player_fault&&cpsdash_background_line(&player_video,
        irq_io.registers,irq_scroll_y,scroll_mapper,0,irq_scroll_gfx,0x400000,
        irq_background,irq_front))player_fault=0xf0000013u;
    for(i=0;i<64;i++){value=0;irq_output_valid[i]=cpsdash_irq_io_register(&irq_io,0x800100u+i*2,&value)==1;irq_output_words[i]=value;}
    irq_coin_output=irq_io.coin_control;
    for(i=0;i<32;i++){irq_sound_words[i]=irq_io.qsound_mailbox[i];irq_sound_valid[i]=(irq_io.qsound_written>>i)&1;}
}
