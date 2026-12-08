/* Bounded normal-play runtime, initialized from the single verified seed. */
#include "game_runtime.h"
#include "punisher_scheduler_step.h"
#include "punisher_decimal.h"
register PunisherCpuState *R __asm__("r14");
PunisherCpuState player_cpu;
uint8_t RAMB[65536] __attribute__((aligned(32)));
uint8_t *PAGE[256],ROMB[1],*OPB;
uint8_t runtime_rom_low[16][65536] __attribute__((section(".game_rom_low"),aligned(32)));
uint8_t runtime_rom_high[65536] __attribute__((aligned(32)));
CpsDashVideoRam player_video __attribute__((aligned(32)));
CpsDashIrqIo game_io;
CpsDashPaletteLatch game_palette;
CpsDashObjectLatch game_objects;
uint32_t punisher_lift_return_pc,game_pc,game_sr,game_round_mask,game_ticks;
volatile uint32_t player_fault,player_dispatch;
volatile uint8_t player_pages_used[256];
extern void f_dispatch(uint32_t);
extern void game_runtime_halt(void) __attribute__((noreturn));
void game_runtime_missing_page(unsigned page)
{player_fault=0xdf000000u|page;game_runtime_halt();}
void f_badjump(uint32_t a){if(!player_fault)player_fault=a?a:1;}
void f_unhandled(uint32_t a){f_badjump(a);}
uint32_t f_abcd(uint32_t d,uint32_t s,int *x){return punisher_abcd(d,s,x);}
uint32_t f_sbcd(uint32_t d,uint32_t s,int *x){return punisher_sbcd(d,s,x);}
uint32_t f_roxl(uint32_t v,int n,int width,int *x)
{
    uint32_t b,mask;int right=width<0;if(right)width=-width;
    mask=width==32?~0u:(1u<<width)-1;v&=mask;
    while(n-->0){if(right){b=v&1;v=(v>>1)|((uint32_t)(*x!=0)<<(width-1));}
      else{b=v>>(width-1);v=((v<<1)|(uint32_t)(*x!=0))&mask;}*x=(int)b;}
    return v;
}
uint32_t IOR8(uint32_t a){uint8_t v=0;if(cpsdash_irq_io_read8(&game_io,a,&v))f_badjump(a);return v;}
uint32_t IOR16(uint32_t a){uint16_t v=0;if(cpsdash_irq_io_read16(&game_io,a,&v))f_badjump(a);return v;}
uint32_t IOR32(uint32_t a){f_badjump(a);return 0;}
void IOW8(uint32_t a,uint32_t v){if(cpsdash_irq_io_write8(&game_io,a,(uint8_t)v))f_badjump(a);}
void IOW16(uint32_t a,uint32_t v){if(cpsdash_irq_io_write16(&game_io,a,(uint16_t)v))f_badjump(a);}
void IOW32(uint32_t a,uint32_t v){(void)v;f_badjump(a);}
int game_runtime_begin(const uint8_t regs[128])
{
    player_fault=player_dispatch=0;game_ticks=0;
    cpsdash_irq_io_init(&game_io,255,65535,255,255);
    cpsdash_palette_latch_init(&game_palette);cpsdash_object_latch_init(&game_objects);
    if(cpsdash_irq_io_seed_registers(&game_io,regs,128)||
       cpsdash_irq_io_bind_palette(&game_io,&game_palette,&player_video))return -1;
    return 0;
}
int game_runtime_step(uint16_t players)
{
    uint16_t object_register,sr=(uint16_t)game_sr;int rc;
    R=&player_cpu;if(player_fault||game_ticks>=32)return -1;
    cpsdash_irq_io_latch(&game_io,255,players,255,255);
    if(cpsdash_irq_io_register(&game_io,0x800100,&object_register)!=1||
       cpsdash_object_latch_capture(&game_objects,&player_video,object_register))return -2;
    punisher_lift_return_pc=game_pc;
    rc=punisher_scheduler_step(RAMB,&player_cpu,f_dispatch,&punisher_lift_return_pc,&sr,&player_fault,&game_round_mask);
    if(rc||player_fault)return -3;
    game_pc=punisher_lift_return_pc;game_sr=sr;game_ticks++;
    if(game_pc!=0x8ce||game_sr!=0x2000||game_round_mask!=0xf134)return -4;
    return 0;
}
#ifdef PUNISHER_FREE_RUN
/* Same step without the 32-tick bound or the fixed task-mask gate: tasks may
 * start and end under live input. Any path outside the translated code
 * still reports a fault instead of continuing. */
int game_runtime_step_free(uint8_t system,uint16_t players)
{
    uint16_t object_register,sr=(uint16_t)game_sr;int rc;
    R=&player_cpu;if(player_fault)return -1;
    cpsdash_irq_io_latch(&game_io,system,players,255,255);
    if(cpsdash_irq_io_register(&game_io,0x800100,&object_register)!=1||
       cpsdash_object_latch_capture(&game_objects,&player_video,object_register))return -2;
    punisher_lift_return_pc=game_pc;
    rc=punisher_scheduler_step(RAMB,&player_cpu,f_dispatch,&punisher_lift_return_pc,&sr,&player_fault,&game_round_mask);
    if(player_fault)return -3;
    if(rc)return -16+rc;
    game_pc=punisher_lift_return_pc;game_sr=sr;game_ticks++;
    if(game_pc!=0x8ce||game_sr!=0x2000)return -4;
    return 0;
}
#endif
