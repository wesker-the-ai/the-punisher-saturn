/* The whole statically translated program, from the 68000 reset vector, on
 * the native task kernel with one SH-2 stack per task.
 *
 * Variants (macros):
 *   none             logic only, no video: the comparison with the PC free run
 *   PUNISHER_VIDEO   picture through punisher_video.c and punisher_screen.c,
 *                    graphics from the packed store in the cartridge
 *   PUNISHER_SNAP=N  with video, not paced: every N interrupts (those with
 *                    (interrupt+82)%N==0) the picture is held on screen and
 *                    announced in boot_diag[12..13], for the emulator harness
 *   PUNISHER_PACED   one interrupt per Saturn vertical blank and live pads
 *                    (A attack, B jump, C coin, Start); otherwise as below
 *
 * Logic-only boot test: the whole statically translated program, from the
 * 68000 reset vector, on the native task kernel with one SH-2 stack per
 * task. No video, sound or pad: the board model answers with idle inputs,
 * and one interrupt is served each time the scanner has gone through the
 * 16 task slots (the same policy as the PC free run, tools/host --free).
 *
 * At every interrupt it stores a hash of work RAM + graphics RAM, so the
 * run can be compared with the PC free run of the same sources.
 *
 * Memory: translated code in the 4 MiB cartridge (cached address), program
 * ROM pages 0-15 in low work RAM and 16-23 at the end of the cartridge. */
#include <yaul.h>
#include <string.h>
#include "punisher_cpu.h"
#include "punisher_board.h"
#include "punisher_coroutine.h"
#include "punisher_decimal.h"
#ifdef PUNISHER_SOUND
#include "punisher_sound.h"
#ifdef PUNISHER_LOADING
#include "punisher_loading_data.h"   /* tools/loading_screen.py; its folder comes with build_boot.py --loading */
#if __has_include("punisher_wait_data.h")
#include "punisher_wait_data.h"      /* the same with --text "PLEASE WAIT" --name wait: loads in the middle of things */
#define PUNISHER_WAIT_SIGN
#endif
#endif
#endif
#ifdef PUNISHER_VIDEO
#include "punisher_video.h"
#include "punisher_screen.h"
#include "punisher_gfx_store.h"
#endif

register Cpu *R __asm__("r14");
#define cpu (*R)
static Cpu cpu_state;
u8 RAMB[65536] __attribute__((aligned(32)));
u8 *PAGE[256],ROMB[1],*OPB;
u32 punisher_lift_return_pc;
static u8 GFX[0x30000] __attribute__((aligned(32)));
/* Two pages that are hardly ever touched live in the cartridge, between the translated code and the
 * packed graphics (load checks the room): high RAM is for what runs most. */
#define CART_SPARE 0x1a6000u   /* the packed graphics (0x1BA000 with the 512-byte pack) begin at 0x1C6000 */
#define JUNK ((u8 *)(uintptr_t)(0x02400000u+CART_SPARE))
#define PAGE_F1 ((u8 *)(uintptr_t)(0x02400000u+CART_SPARE+0x10000u))
#define STORE_CACHE_BYTES 40960u   /* 80 decoded blocks (it was 128): the rest of the room is the second picture latch */
static u8 rom_low[16][65536] __attribute__((section(".game_rom_low"),aligned(32)));
static PunisherBoard board;
static u8 sector[2048] __attribute__((aligned(32)));
#include "punisher_lang.h"
static u8 region_file[PUNISHER_REGION_FILE_BYTES];static u32 region_lba;   /* REGION.BIN of the disc (tools/region_table.py), if it has one */
#define CART_CODE 0x02400000u
#define CART_ROM_OFFSET 0x380000u
#ifdef BOOT_NO_HASH
#define HASHES 1u
#elif !defined(HASHES)
#define HASHES 8192u
#endif
#ifndef TASK_STACK
#define TASK_STACK 4096u     /* idle run: 416 bytes in use (avance 65); starting a game needs more (avance 72) */
#endif
/* [0] magic, [1] 1 loading 2 running 3 stopped, [2] interrupts served,
 * [3] stop text, [4] stop value, [5] load stage or error,
 * [6] least free bytes seen on a task stack, [7] tasks created,
 * [8] unknown board reads, [9] unknown board writes, [10] last unknown address,
 * [11] vertical blanks counted by the Saturn since the program started,
 * [12] interrupt whose picture is held on screen, [13] pictures held so far,
 * [14] pictures the plan refused, [15] its last error, [16] graphics blocks
 * decoded, [17] most Saturn vertical blanks between two interrupts,
 * [18] players word, [19] system word.
 * Paced build, times in timer counts (224 per millisecond): [20] time spent
 * preparing pictures, total, [21] the longest one, [22] interrupts served
 * more than 1 ms after their vertical blank (a task was still running),
 * [23] vertical blanks that found the previous interrupt still unserved,
 * [24] time in the picture plan alone, [25] time reading the pads,
 * [26..31] with PUNISHER_VIDEO_PROFILE: line table, scroll 1, 2, 3, colours, objects,
 * [32] time waiting for a vertical blank with nothing to do, [33] vertical
 * blanks lost after a picture that decoded graphics, [34] lost after one
 * that did not, [35] pictures that decoded graphics, [36] time inside the
 * game's tasks (its logic), total, [37] the longest between two interrupts,
 * [38..42] interrupts by that time: under 4, 8, 12, 16 ms, more, [43]
 * interrupts whose logic plus interrupt service took more than a frame
 * (16.67 ms), [44] time serving interrupts (the game's routine and the
 * picture), total, [45] task entries, [46] time from the end of an
 * interrupt to the end of the first scan of the sixteen tasks, total,
 * [47] to the end of the first scan in which no task ran, [48] interrupts
 * that reached such a scan before the next one, [49] scans.
 * PUNISHER_SLAVE: [20] is the master's part (pads and latch), [24] and [21]
 * the time from handing a picture to the slave until it is on screen,
 * [50] pictures not made because the slave was busy, [51] pictures made. */
volatile u32 boot_diag[52]={0x50423635};
/* SH-2 exceptions (illegal instruction 4, illegal slot 6, address error 9; +16 on the slave): the stubs below take the
 * PC the processor stacked. The slave only leaves it here; the master shows it at its next interrupt. */
volatile u32 slave_fault[2];
static void fault_report(u32 pc,u32 kind) __attribute__((noreturn));
void fault_c(u32 pc,u32 kind);
extern void fault_m4(void),fault_m6(void),fault_m9(void),fault_s4(void),fault_s6(void),fault_s9(void);
__asm__(".text\n.align 2\n"
    ".global _fault_m4\n_fault_m4: bra 1f\n mov #4,r5\n"
    ".global _fault_m6\n_fault_m6: bra 1f\n mov #6,r5\n"
    ".global _fault_m9\n_fault_m9: bra 1f\n mov #9,r5\n"
    ".global _fault_s4\n_fault_s4: bra 1f\n mov #20,r5\n"
    ".global _fault_s6\n_fault_s6: bra 1f\n mov #22,r5\n"
    ".global _fault_s9\n_fault_s9: bra 1f\n mov #25,r5\n"
    "1: mov.l @r15,r4\n mov.l 2f,r0\n jmp @r0\n nop\n.align 2\n2: .long _fault_c\n");
volatile u32 boot_hash[HASHES];
#ifdef PUNISHER_BENCH
static u32 __attribute__((noinline)) bench(const volatile u32 *data,u32 n){u32 s=0;do{s+=data[n&63];s^=s>>3;}while(--n);return s;}
#endif
extern u8 __cart_code_end[];

static void boot_fail(const char *text,u32 value) __attribute__((noreturn));
#ifdef PUNISHER_VIDEO
static int screen_ready;
#endif
static void boot_fail(const char *text,u32 value)
{
    boot_diag[3]=(u32)(uintptr_t)text;boot_diag[4]=value;boot_diag[1]=3;
#ifdef PUNISHER_VIDEO
    /* On screen: first letter of the reason (62 badjump, 75 unhandled, 53
     * SH-2 exception, 74 task...), its value, interrupts served. */
    if(screen_ready){uint32_t rows[3];rows[0]=(u8)text[0];rows[1]=value;rows[2]=boot_diag[2];punisher_screen_report(rows,3);}
#endif
    for(;;)__asm__ volatile("nop");
}
void f_badjump(u32 a){boot_fail("badjump",a);}
void f_unhandled(u32 a){boot_fail("unhandled",a);}
void f_sysreg(void){boot_fail("sysreg",0);}
u32 f_abcd(u32 d,u32 s,int *x){return punisher_abcd(d,s,x);}
u32 f_sbcd(u32 d,u32 s,int *x){return punisher_sbcd(d,s,x);}
u32 f_roxl(u32 v,int n,int width,int *x)
{
    u32 b,mask;int right=width<0;if(right)width=-width;
    mask=width==32?~0u:(1u<<width)-1;v&=mask;
    while(n-->0){if(right){b=v&1;v=(v>>1)|((u32)(*x!=0)<<(width-1));}
      else{b=v>>(width-1);v=((v<<1)|(u32)(*x!=0))&mask;}*x=(int)b;}
    return v;
}
u32 f_divu(u32 n,u32 d,int *ov){d&=0xffff;if(!d)boot_fail("divide by zero",0);{u32 q=n/d;if(q>0xffff){*ov=1;return n;}return ((n%d)<<16)|q;}}
u32 f_divs(u32 n,u32 d,int *ov)
{
    int dv=(s16)d,nn=(int)n,q,r;
    if(!dv)boot_fail("divide by zero",0);
    if(nn==(int)0x80000000&&dv==-1){*ov=1;return n;}
    q=nn/dv;r=nn%dv;
    if(q>32767||q<-32768){*ov=1;return n;}
    return ((u32)(r&0xffff)<<16)|(u32)(q&0xffff);
}
/* ---- board I/O ---- */
u32 IOR8(u32 a){u32 w=punisher_board_read16(&board,a);return (a&1)?w&0xff:(w>>8)&0xff;}
u32 IOR16(u32 a){return punisher_board_read16(&board,a)&0xffff;}
u32 IOR32(u32 a){u32 h=punisher_board_read16(&board,a);return h<<16|(punisher_board_read16(&board,a+2)&0xffff);}
#ifdef PUNISHER_SOUND
/* The last byte of a sound packet (F1801F) hands the packet over. */
void IOW8(u32 a,u32 v){punisher_board_write(&board,a,v,1);if((a&0xffffffu)==0xf1801fu)punisher_sound_packet(PAGE_F1+0x8000);}
/* Translated code writes the shared RAM directly: tools/build_boot.py adds this call after that write. */
void punisher_sound_sent(void){punisher_sound_packet(PAGE_F1+0x8000);}
#else
void IOW8(u32 a,u32 v){punisher_board_write(&board,a,v,1);}
#endif
#ifdef PUNISHER_VIDEO
/* The board copies the palette when the game writes its base register; the
 * page control says which of the six pages (as MAME's cps1_build_palette). */
static PunisherVideo video;static u8 object_latch[0x800];
static void palette_base(u32 a,u32 v)
{
    u32 start,at;unsigned page,control=board.registers[0x4c/2];
    if((a&0xffffffu)!=0x80010au)return;
    start=at=(((v&0xffffu)<<8)&0x3ffffu)&~0x3ffu;
    for(page=0;page<6;page++){
        if(control&(1u<<page)){
            if(at<=0x30000u-0x400u)punisher_video_palette(&video,GFX+at,page);
            at+=0x400;
        }else if(at!=start)at+=0x400;
    }
}
#else
#define palette_base(a,v) ((void)0)
#endif
void IOW16(u32 a,u32 v){punisher_board_write(&board,a,v,2);palette_base(a,v);}
void IOW32(u32 a,u32 v){punisher_board_write(&board,a,v>>16,2);palette_base(a,v>>16);punisher_board_write(&board,a+2,v,2);palette_base(a+2,v);}

/* ---- native task kernel (shared source) ---- */
#include "punisher_kernel_mem.h"
#undef SR            /* libyaul names a register SR; here it is the 68000's */
static u32 SR=0x2700,usp,ssp;static int cur_slot=-1;
static PunisherCoroutine kernel_co,task_co[16];
static u8 task_stack[16][TASK_STACK] __attribute__((aligned(8)));
static volatile int irq_pending;static int kernel_started;
static void k_task_main(int slot);
static void k_irq(u32 pc);
static void task_entry(void *p){k_task_main((int)(uintptr_t)p);}
static void task_finish(void){boot_fail("task routine returned",0);}
static void co_create(int slot)
{
    memset(task_stack[slot],0xa5,TASK_STACK);
    if(punisher_coroutine_init(&task_co[slot],task_stack[slot],TASK_STACK,task_entry,(void *)(uintptr_t)slot,task_finish))
        boot_fail("coroutine init",(u32)slot);
    task_co[slot].r[6]=(u32)(uintptr_t)R;      /* r14: the 68000 state pointer */
    boot_diag[7]++;
}
static void boot_hook(void);
#define K(pc) ((void)0)
#define K_FAIL(text,value) boot_fail(text,value)
#define K_W16SR(a,word) w16(a,word)
#define K_COPY16SR(to,from) w16(to,r16(from))
#define K_CO_CREATE(slot) co_create(slot)
#ifdef PUNISHER_PACED
/* Per task slot: time inside it, entries, the longest single entry (harness reads them by name). */
volatile u32 slot_ticks[16],slot_entries[16],slot_longest[16];
static u32 task_ticks,logic_last;static u16 irq_end;static u8 scans_since_irq,idle_seen;
/* PUNISHER_SLOW=N (tests): every task entry and every picture plan takes N/8 longer, to see in an emulator what a slower machine does. */
#ifdef PUNISHER_SLOW
#define SLOW_DOWN(since) do{u16 took_=(u16)(cpu_frt_count_get()-(since)),from_=cpu_frt_count_get();u32 more_=(u32)took_*PUNISHER_SLOW/8u;while((u16)(cpu_frt_count_get()-from_)<more_&&more_<60000u){}}while(0)
#else
#define SLOW_DOWN(since) ((void)0)
#endif
#define K_CO_ENTER(slot) do{u16 t_=cpu_frt_count_get();punisher_coroutine_switch(&kernel_co,&task_co[slot]);SLOW_DOWN(t_);t_=(u16)(cpu_frt_count_get()-t_);task_ticks+=t_;boot_diag[45]++;slot_ticks[slot]+=t_;slot_entries[slot]++;if(t_>slot_longest[slot])slot_longest[slot]=t_;}while(0)
#else
#define K_CO_ENTER(slot) punisher_coroutine_switch(&kernel_co,&task_co[slot])
#endif
#define K_CO_LEAVE() punisher_coroutine_switch(&task_co[cur_slot],&kernel_co)
#define K_CO_DELETE(slot) ((void)0)
#define K_COLD(slot,pc) boot_fail("task resumed where its native stack is not",pc)
#define K_TOP_RETURN() ((void)0)
#define K_KERNEL_BEGIN() do{if(kernel_started)boot_fail("kernel entered twice",0);kernel_started=1;}while(0)
#ifdef PUNISHER_PACED
/* The vertical blank of the Saturn raises the interrupt; it is served where
 * the original opens interrupts between two tasks, or at a STOP. */
#define K_PASS(ran) do{boot_diag[49]++;if(!scans_since_irq){scans_since_irq=1;boot_diag[46]+=(u16)(cpu_frt_count_get()-irq_end);}if(!(ran)&&!idle_seen){idle_seen=1;boot_diag[47]+=(u16)(cpu_frt_count_get()-irq_end);boot_diag[48]++;}}while(0)
static int blank_gate(void);
static u8 sound_set_keep;               /* the set of effects loaded is the one a game from the menu begins with: it stays until the game has its stage */
static u8 area_hide;                    /* the game runs unseen toward the area chosen in the stage select: its interrupts do not wait for the vertical blank */
#define K_STOP(next) do{u16 idle_=cpu_frt_count_get();do{while(!irq_pending&&!area_hide){}irq_pending=0;}while(!blank_gate());boot_diag[32]+=(u16)(cpu_frt_count_get()-idle_);k_irq(next);}while(0)
#else
#define K_PASS(ran) (irq_pending=1)
#define K_STOP(next) k_irq(next)
#endif
#ifdef PUNISHER_PACED
/* The interrupt waits until the scanner has gone through the sixteen tasks once since the last one
 * (scans_since_irq). The original restarts the scan at the first task after every interrupt (0x8b2):
 * when the logic of a frame takes longer than a frame on the Saturn, serving every vertical blank at
 * once would leave the last tasks (fades, captions) without a turn for ever. So an overloaded frame
 * makes the whole game late, as one interrupt per scan does in the comparison builds. */
#define K_WINDOW(pc) do{if((irq_pending||area_hide)&&scans_since_irq&&(irq_pending=0,blank_gate())){u16 t_=cpu_frt_count_get();k_irq(pc);t_=(u16)(cpu_frt_count_get()-t_);boot_diag[44]+=t_;if(logic_last+t_>3733u)boot_diag[43]++;irq_end=cpu_frt_count_get();scans_since_irq=idle_seen=0;}}while(0)
#else
#define K_WINDOW(pc) do{if(irq_pending){irq_pending=0;k_irq(pc);}}while(0)
#endif
#define K_IRQ_HOOK() boot_hook()
#include "punisher_kernel_body.h"
typedef u32 HashWord __attribute__((may_alias));
#ifdef PUNISHER_VIDEO
static PunisherVideoFrame picture;static PunisherGfxStore store;
/* In high RAM: in the cartridge (tried, 32 KiB) every picture took longer and the game lost steps (bus waits). */
static u8 store_cache[STORE_CACHE_BYTES] __attribute__((aligned(32))),store_slot[8192];   /* 64 KiB of decoded blocks; at most 8192 blocks */
static const u8 *store_pack;static u32 store_block;
static const u8 *graphics(void *context,uint32_t offset){(void)context;return punisher_gfx_store_get(&store,offset);}
static volatile u16 blank_time;
static void wait_blanks(u32 n){u32 until=boot_diag[11]+n;while(boot_diag[11]<until){}}
#ifdef PUNISHER_PACED
static smpc_peripheral_digital_t pad[2];
#ifdef PUNISHER_MENU
/* PUNISHER_MENU: the home version. Start in the attract mode opens Play Game / Options (punisher_menu.c) over a
 * still of the title screen; the game stands still meanwhile. The game is set to FREE PLAY: a game is started,
 * joined or continued with Start alone. With the CREDITS setting at 1..9 it takes coins instead, and the program
 * puts one in for a player each time he begins, joins or continues, that many times each. The buttons of the three actions are a setting. */
#include "punisher_menu.h"
#include "punisher_hudfit.h"
#include "punisher_menu_data.h"         /* punisher_menu_scene: build_boot.py --menu */
#include "punisher_test_data.h"         /* the codes of the sound test: build_boot.py --menu --sound */
static PunisherSettings settings;
/* The two hidden things of the options pages (punisher_menu.h), each opened by its gesture.
 * ARCADE, on or off, never kept: the game takes coins whatever CREDITS says, L and R of either pad are its two coin
 * slots, its credits are its own (shared; its INSERT COIN and CREDITS signs are shown as they are) and Play Game puts
 * in the first coin. coins_booted: whether the game that is running was started to take coins.
 * The stage select: open until power off; for good (stage_select_kept, saved in SYSTEM MEMORY at once, with no SAVE)
 * when a game begun with Play Game on HARDEST, with credits and without the arcade mode, reaches the ending. */
/* FREE PLAY: a value of CREDITS only by its hidden way (L and R held, right of 9) and never kept, until a game like
 * that one on EXTRA HARD or HARDEST reaches the ending (free_play_kept). hardest_run: 1 EXTRA HARD, 2 HARDEST.
 * unlock_wanted, unlock_notice: what an ending has just opened (2 the stage select, 4 free play), to be saved and to
 * be told once the game is over. */
static u8 arcade_on,coins_booted,stage_select_open,stage_select_kept,free_play_kept,hardest_run,unlock_wanted,unlock_notice;static u16 notice_left;
#define COINS(s) (arcade_on||(s).credits!=0)
void punisher_ending_hook(void){if(hardest_run&&RAMB[0x5b40u]){unlock_wanted=(u8)((hardest_run>=2u&&!stage_select_kept?2u:0u)|(free_play_kept?0u:4u));hardest_run=0;}}   /* at 116f8, in the ending (build_boot.py) */
#define SIDE(i) ((i)^settings.swap)     /* which player of the game a pad plays: the first one is The Punisher, the second Nick Fury */
/* Stage select: called by the translated code where a new game has just set its stage to 0 (build_boot.py). */
static u8 start_stage;                  /* stage byte + 1 for the next game that begins; 0: the first stage */
void punisher_stage_hook(void){if(start_stage&&RAMB[0x5b40u]){RAMB[0x5bb9u]=(u8)(start_stage-1u);start_stage=0;}}   /* at 7c76, after the game's own test switch (7c64..7c72) has had its say: in free play that switch is on */
/* Start at an area (analysis/avance_101.md). The game has no entry at an area: it is taken there from the beginning
 * of the stage, unseen and unheard behind NOW LOADING, by ending each area before it at once. While an area is asked:
 *   - before play (state 4) the wave manager (FF7656, step FF765F) is stopped, so that the first enemies do not appear;
 *   - on the first interrupt of play in an area before the one asked, the wave manager and the camera limits are set
 *     as a recorded game had them when that area ended (punisher_area_data.h, tools/area_table.py), the players and
 *     the camera are put where they were then, and the stage director (FF7716) is put on the step that ends the area;
 *   - the translated code (build_boot.py --menu) does not wait for the players to stand (7da2) or to reach the way
 *     out (10790, 107ae, 107cc), and its timed waits end at once (10742, 10758) except in the last change.
 * Four changes of area have no fade (punisher_area_slide): there the camera and the players are put as they were
 * when the change ended. The picture comes back when the area asked is reached (with the fade in of the change), or
 * when play begins in it after a change without fade. */
#define PUNISHER_AREA_ATTR __attribute__((section(".cart_data"),aligned(4)))
#include "punisher_area_data.h"
static u8 start_area,area_stage;        /* the area asked (0: none) and its stage byte */
static u8 start_held;
int punisher_area_force(void){return start_area&&RAMB[0x5b40u]&&RAMB[0x5bb9u]==area_stage;}
int punisher_area_hurry(void){return punisher_area_force()&&!RAMB[0x5aceu]&&RAMB[0x5acfu]==0xcu&&RAMB[0x5f96u]+1u<start_area;}
static void area_hide_begin(void);static void area_hide_end(void);
static void area_put(unsigned p,unsigned x,unsigned y,unsigned z)
{
    u8 *o=&RAMB[0x8e88u+p*0x100u];
    o[0]=(u8)(x>>8);o[1]=(u8)x;o[2]=o[3]=0;o[4]=(u8)(z>>8);o[5]=(u8)z;o[6]=o[7]=0;o[8]=(u8)(y>>8);o[9]=(u8)y;o[10]=o[11]=0;
}
static int area_slides(unsigned stage,unsigned area)
{
    unsigned k;
    for(k=0;k<sizeof punisher_area_slide/sizeof punisher_area_slide[0];k++)if(punisher_area_slide[k][0]==stage&&punisher_area_slide[k][1]==area)return (int)k;
    return -1;
}
static void area_poll(void)             /* every interrupt of the game, before its handler */
{
    static u32 since;unsigned state=RAMB[0x5acfu],area=RAMB[0x5f96u],i,p,settle=0;int k;
    if(!start_area)return;
    if(!RAMB[0x5b40u]||RAMB[0x5bb9u]!=area_stage){if(area_hide){start_area=0;area_hide_end();}return;}   /* not that stage (yet) */
    if(RAMB[0x5aceu])return;
    if(state==4u&&!area_hide)area_hide_begin();
    if(state==4u&&RAMB[0x765eu]==0&&RAMB[0x765fu]==2)RAMB[0x765fu]=4;
    if(area>=start_area){
        if(area_hide&&(state==8u||area_slides(area_stage,start_area-1u)<0))area_hide_end();
        if(state==8u)start_area=0;
        since=k_irqs;return;
    }
    if(state!=8u){since=k_irqs;return;}
    area&=3u;
    for(i=0;i<sizeof punisher_area_settle/sizeof punisher_area_settle[0];i++)if(punisher_area_settle[i][0]==area_stage&&punisher_area_settle[i][1]==area)settle=punisher_area_settle[i][2];
    if(k_irqs-since<1u+settle)return;
    for(i=0;i<32u;i++)RAMB[0x7656u+i]=punisher_area_wave[area_stage][area][i];
    for(i=0;i<6u;i++)RAMB[0x73b4u+i]=punisher_area_wave[area_stage][area][32u+i];
    k=area_slides(area_stage,area);
    if(k>=0){
        for(i=0;i<512u;i++)RAMB[0x7340u+i]=punisher_area_camera[k][i];
        for(p=0;p<2u;p++)if(RAMB[0x8e68u+p*0x100u]){area_put(p,punisher_area_place[k][0]-p*0x30u,punisher_area_place[k][1],punisher_area_place[k][4]);RAMB[0x8e87u+p*0x100u]=(u8)punisher_area_place[k][2];}
    }else if(punisher_area_from[area_stage][area][0]){
        const unsigned short *f=punisher_area_from[area_stage][area];
        for(i=0;i<512u;i++)RAMB[0x7340u+i]=punisher_area_cam0[punisher_area_cam0_at[area_stage][area]][i];
        for(p=0;p<2u;p++)if(RAMB[0x8e68u+p*0x100u])area_put(p,f[0]-p*0x30u,f[1],f[2]);
    }
    for(i=0;i<2u;i++){RAMB[0x735eu+i]=0;RAMB[0x741eu+i]=0;}   /* as 106ca: both scroll objects draw their whole maps again */
    for(i=0,settle=0;i<sizeof punisher_area_settle/sizeof punisher_area_settle[0];i++)if(punisher_area_settle[i][0]==area_stage&&punisher_area_settle[i][1]==area+1u)settle=1;
    if(area+1u<start_area&&!settle)RAMB[0x765fu]=4;           /* not the last one: no enemies to bring along */
    RAMB[0x771eu]=0;RAMB[0x771fu]=punisher_area_step[area_stage][area];RAMB[0x7718u]=0;
    since=k_irqs;
}
static unsigned pad_button(unsigned i,unsigned n)
{
    return n==0?pad[i].pressed.button.a:n==1?pad[i].pressed.button.b:n==2?pad[i].pressed.button.c:
        n==3?pad[i].pressed.button.x:n==4?pad[i].pressed.button.y:pad[i].pressed.button.z;
}
#endif
#ifndef SIDE
#define SIDE(i) (i)
#endif
static void read_pads(void)
{
    unsigned i;u16 players=0xffffu;u8 system=0xffu;
    smpc_peripheral_process();
    smpc_peripheral_digital_port(1,&pad[0]);smpc_peripheral_digital_port(2,&pad[1]);
    for(i=0;i<2;i++){
        unsigned bits=0;
        if(!pad[i].connected)continue;
        /* Player byte, active low: right, left, down, up, button 1, button 2. */
        if(pad[i].pressed.button.right)bits|=1;
        if(pad[i].pressed.button.left)bits|=2;
        if(pad[i].pressed.button.down)bits|=4;
        if(pad[i].pressed.button.up)bits|=8;
#ifdef PUNISHER_MENU
        if(pad_button(i,settings.button[PUNISHER_ACTION_ATTACK]))bits|=16;
        if(pad_button(i,settings.button[PUNISHER_ACTION_JUMP]))bits|=32;
        if(pad_button(i,settings.button[PUNISHER_ACTION_SPECIAL]))bits|=48;
        players&=(u16)~(bits<<(SIDE(i)*8));
        /* System byte, active low: coin 1, coin 2, service, -, start 1, start 2. No coin button (menu_gate), but for the arcade mode: L and R. */
        if(arcade_on){if(pad[i].pressed.button.l)system&=(u8)~0x01u;if(pad[i].pressed.button.r)system&=(u8)~0x02u;}
#else
        if(pad[i].pressed.button.a)bits|=16;
        if(pad[i].pressed.button.b)bits|=32;
        players&=(u16)~(bits<<(i*8));
        /* System byte, active low: coin 1, coin 2, service, -, start 1, start 2. */
        if(pad[i].pressed.button.c)system&=(u8)~(0x01u<<i);
#endif
        if(pad[i].pressed.button.start)system&=(u8)~(0x10u<<SIDE(i));
    }
    board.players=players;board.system=(u16)((system<<8)|0xffu);
    boot_diag[18]=players;boot_diag[19]=board.system;
}
/* Pause and reset, things of the Saturn version, outside the game:
 *   Inside a level (the game's state word FF5ACE is 8, or 12 in its scripted
 *   stretches; 0, 4 and 16 are attract and player select, the level's opening and
 *   its end: measured on the recorded games, analysis/avance_82.md), Start of a
 *   player who is playing (first byte of the player record = 1)
 *   stops the game's interrupts, and with them the game, until a Start again.
 *   That Start never reaches the game. A player who is not playing keeps
 *   Start for the game (join, continue).
 *   A+B+C+Start starts the game again from its reset. */
#define PLAYER_RECORD(i) RAMB[0x8e68u+(i)*0x100u]
#define IN_LEVEL() (RAMB[0x5aceu]==0&&(RAMB[0x5acfu]==8||RAMB[0x5acfu]==12))
#define PAUSES(i) (RAMB[0x5b40u]&&PLAYER_RECORD(i)==1&&IN_LEVEL())   /* in a game (FF5B40): the demonstrations of the attract mode have players in a stage too, and there Start begins a game */
static PunisherCoroutine main_co,game_co;
static u8 paused,start_held;
/* A restart nobody sees (A+B+C+Start, or settings the game only reads at its reset): while boot_mask is set the game
 * runs from its reset without pictures and without the pads, behind the menu or behind PLEASE WAIT, until its attract
 * mode begins (it asks for its first music) or a game has begun. mask_sign: the sign is on screen, the picture plan
 * starts again when the mask ends. menu_wanted: the menu opens at once after the restart. */
static u8 boot_mask,mask_sign,menu_wanted;
volatile u32 pause_diag[4];             /* pauses, resets, sets of effects loaded, the last one */
#ifdef PUNISHER_MENU
static u8 menu_on;
#define MENU_OPEN menu_on
#else
#define MENU_OPEN 0
#endif
#ifdef PUNISHER_SOUND
#define SOUND_SETS 12u
#define TEST_SET 8u                      /* from here on: the banks of the menu's sound test (SNTn.BIN, SNUn.BIN), every effect in the order of the codes */
static u32 sound_lba[SOUND_SETS],sound_bytes[SOUND_SETS];static u8 sound_sets,sound_set_now;
static u32 sound_lba_ja[SOUND_SETS],sound_bytes_ja[SOUND_SETS];static u8 sound_ja,sound_set_ja;   /* SNJn.BIN: the sets with the Japanese voices (LANGUAGE); sound_ja: wanted, sound_set_ja: loaded */
#ifdef PUNISHER_SLAVE
static volatile u8 slave_busy;
#endif
static int sound_set_read(unsigned n,u8 *buffer,u32 room);
static u8 stage_begins;                  /* the next load is the one between the player select screen and the stage */
/* Another set of effects, between levels: the game stands still meanwhile, behind the loading screen.
 * The block cache of the graphics is the buffer, so the store and the picture plan start again after it. */
static void sound_set_change(unsigned n)
{
    int rc;
#ifdef PUNISHER_SLAVE
    while(slave_busy){}
#endif
    if(!stage_begins)punisher_sound_hold();
#ifdef PUNISHER_LOADING
    /* NOW LOADING between stages; PLEASE WAIT, in the corner, for the loads in the middle of things (a game begins, the sound test). */
#ifdef PUNISHER_WAIT_SIGN
    if(!stage_begins&&(!sound_set_now||!n||n>=TEST_SET||sound_set_now>=TEST_SET||MENU_OPEN))punisher_screen_loading(punisher_wait_cells,PUNISHER_WAIT_COLUMNS,punisher_wait_colours,1);else
#endif
    punisher_screen_loading(punisher_loading_cells,PUNISHER_LOADING_COLUMNS,punisher_loading_colours,0);
#endif
    if(stage_begins){                   /* with the option PLAYER SELECT off, the sound of whoever came in is still going: it ends first */
        u32 since=boot_diag[11];
        while(punisher_sound_sounding()&&boot_diag[11]-since<90u){}
        stage_begins=0;punisher_sound_hold();
    }
    rc=sound_set_read(n,store_cache,STORE_CACHE_BYTES);
    if(rc)boot_fail("set of effects",(u32)rc);
    if(punisher_gfx_store_init(&store,store_pack,store_cache,STORE_CACHE_BYTES/store_block,store_slot)||
       punisher_video_init(&video,punisher_screen_vram2(),punisher_screen_cram(),punisher_screen_textures(),
        punisher_screen_cluts(),PUNISHER_SCREEN_SPRITE_TILES,graphics,0))boot_fail("after the set of effects",n);
    cpu_cache_purge();
    mask_sign=0;punisher_sound_loaded(n);punisher_sound_resume();
    pause_diag[2]++;pause_diag[3]=n;
}
/* The set the game needs now: playing (FF5B40) and stage FF5BB9 0..5 -> set stage+1; stage 7 (bonus) -> set 3, the
 * one that is there already when the bonus comes after its stage; anything else (attract, demonstration, after the ending) -> set 0. Measured on whole games
 * (tools/sound_sets.py applies the same rule). A new value counts once four interrupts have seen it.
 * A game from the menu begins with the effects of its player select screen (select_effects); those of its stage come when that
 * screen is over and the game is given the stage (punisher_stage_hook): it is black and silent for a while there. */
static void sound_set_follow(void)
{
    static u8 candidate,seen;unsigned stage=RAMB[0x5bb9u],set=0,begins=0;
    if(sound_sets<2)return;
#ifdef PUNISHER_MENU
    if(sound_set_keep){
        if(!RAMB[0x5b40u]||start_stage)return;
        sound_set_keep=0;begins=1;
    }
#endif
    if(RAMB[0x5b40u]){if(stage<=5u)set=stage+1u;else if(stage==7u)set=3u;}
    if(set>=sound_sets||!sound_lba[set])set=sound_set_now;
    if(set==sound_set_now){seen=0;return;}
    if(begins){seen=0;stage_begins=1;sound_set_change(set);return;}
    if(set!=candidate||!seen){candidate=(u8)set;seen=1;return;}
    if(++seen>=4u){seen=0;sound_set_change(set);}
}
#endif
#ifdef PUNISHER_MENU
static int menu_gate(unsigned start_edge);static u8 menu_on,auto_on;
static void pause_sign(void);
#ifdef PUNISHER_AUTOPLAY
static u8 autoplay_seen[2];
#endif
#endif
/* Once per vertical blank, where an interrupt is about to be served. 0: the game does not get it. */
static int blank_gate(void)
{
    unsigned i,start=0,edge;
#ifdef PUNISHER_MENU
    if(area_hide){                      /* no pads: the attack button now and then, which ends the opening scenes sooner */
        static u8 beat;
        board.players=(u16)(((beat++&15u)<4u)?0xefefu:0xffffu);board.system=0xffffu;return 1;
    }
#endif
    read_pads();
#ifdef PUNISHER_SOUND
    if(!paused&&!MENU_OPEN)sound_set_follow();   /* the menu's sound test loads the sets it needs */
#endif
    for(i=0;i<2;i++){
        if(!pad[i].connected)continue;
        if(pad[i].pressed.button.a&&pad[i].pressed.button.b&&pad[i].pressed.button.c&&pad[i].pressed.button.start){
            pause_diag[1]++;
#ifdef PUNISHER_MENU
            boot_mask=1;mask_sign=0;menu_wanted=1;auto_on=0;start_stage=start_area=0;sound_set_keep=0;   /* to the menu, the game starting again behind it */
#endif
            punisher_coroutine_switch(&game_co,&main_co);   /* never comes back */
        }
        if(pad[i].pressed.button.start)start|=1u<<SIDE(i);   /* by player of the game from here on */
    }
    edge=start&~start_held;start_held=(u8)start;
#ifdef PUNISHER_MENU
    if(!paused){int r=menu_gate(edge);if(r>=0)return r;}
#endif
    for(i=0;i<2;i++)if(PAUSES(i))board.system|=(u16)(0x1000u<<i);    /* Start of a playing player: not for the game */
    if(paused){
        if(!edge)return 0;
        paused=0;
#ifdef PUNISHER_SOUND
        punisher_sound_pause(0);
#endif
        return 1;
    }
    for(i=0;i<2;i++)if(((edge>>i)&1u)&&PAUSES(i)){
        paused=1;pause_diag[0]++;
#ifdef PUNISHER_SOUND
        punisher_sound_pause(1);
#endif
#ifdef PUNISHER_MENU
        pause_sign();
#endif
        return 0;
    }
    return 1;
}
#endif
#ifdef PUNISHER_SLAVE
/* PUNISHER_SLAVE: the second SH-2 prepares the picture. At the interrupt the
 * master copies what the picture needs (punisher_video_latch) and goes on
 * with the game; the slave runs the plan on that copy and tells the master,
 * which puts the picture on screen from its interrupt. Paced build: if the
 * slave is still busy with the picture before, this one is not made (the
 * game does not wait for the picture). Otherwise the master waits, so that
 * every picture is made and comparisons stay exact.
 * Each processor has its own cache: what one writes the other reads through
 * the uncached address, or after emptying its cache. */
#define UNCACHED(type,object) ((type *)(0x20000000u|(uintptr_t)&(object)))
/* Two latches: while the slave makes the picture of one, the master can leave the next one waiting in the other, and the
 * slave goes on with it as soon as it ends (slave_done). A picture that takes a little more than a frame then costs
 * that little, not a whole picture. */
static PunisherVideoLatch latches[2];static PunisherVideoLatch *volatile latch_now=latches;static volatile u8 slave_queued;
#define latch (*latch_now)
static volatile u8 slave_busy;static volatile int slave_rc;static u16 slave_began;
#ifdef PUNISHER_MENU
static u8 credits_left[2];             /* with the CREDITS setting: what each player has left */
#endif
#ifndef SLOW_DOWN
#define SLOW_DOWN(since) ((void)0)
#endif
#ifdef PUNISHER_MENU
/* The signs and the status display are changed in the latch by the slave, before it makes the picture: the master only
 * says so and gives the cells outside the screen, read at its interrupt. */
static struct{u8 fit,edges;u32 left[2*PUNISHER_HUDFIT_ROWS],right[2*PUNISHER_HUDFIT_ROWS];}latch_side[2];static void latch_fix(void);
#define latch_fit (latch_side[latch_now-latches].fit)
#define latch_edges (latch_side[latch_now-latches].edges)
#define fit_left (latch_side[latch_now-latches].left)
#define fit_right (latch_side[latch_now-latches].right)
#endif
static void slave_job(void)
{
    u16 slow_from=cpu_frt_count_get();(void)slow_from;
    cpu_cache_purge();                  /* the latch and the plan state are read fresh */
#if defined(PUNISHER_FAULT_TEST)&&PUNISHER_FAULT_TEST==2
    {static unsigned jobs;if(++jobs==600)__asm__ volatile(".word 0xfffd");}   /* tests: an illegal instruction on the slave */
#endif
#ifdef PUNISHER_MENU
    if(latch_fit)latch_fix();
#endif
    *UNCACHED(volatile int,slave_rc)=punisher_video_update_latched(&video,&latch,&picture);
    SLOW_DOWN(slow_from);
    cpu_dual_master_notify();
}
static void slave_done(void)            /* master, from its interrupt (all interrupts masked) */
{
    int rc=*UNCACHED(volatile int,slave_rc);u16 took=(u16)(cpu_frt_count_get()-slave_began);
    if(boot_diag[1]!=3){
        punisher_screen_colours(UNCACHED(volatile uint32_t,video.cram_dirty[0]));
        /* The sprite list too: written by the slave (punisher_screen_sprites) it costs the master as much in bus waits. */
        if(!rc)punisher_screen_present(UNCACHED(const PunisherVideoFrame,picture));
        else{boot_diag[14]++;boot_diag[15]=(u32)rc;}
    }
    boot_diag[24]+=took;if(took>boot_diag[21])boot_diag[21]=took;
    if(slave_queued){               /* the next picture was left waiting: on with it */
        slave_queued=0;latch_now=&latches[(latch_now-latches)^1];slave_began=cpu_frt_count_get();cpu_dual_slave_notify();
    }else slave_busy=0;
}
static void slave_start(const u8 *objects)
{
    punisher_video_latch(&video,GFX,board.registers,objects,&latch);
#ifdef PUNISHER_MENU
    latch_edges=(u8)(punisher_video_scroll1_edges(GFX,board.registers,fit_left,fit_right,PUNISHER_HUDFIT_ROWS));latch_fit=1;
#endif
    slave_began=cpu_frt_count_get();slave_busy=1;cpu_dual_slave_notify();
}
/* The slave is busy: the picture of this moment is latched in the other latch and waits for it. */
static void slave_queue(const u8 *objects)
{
    unsigned other=(unsigned)(latch_now-latches)^1u;u8 mask;
    punisher_video_latch(&video,GFX,board.registers,objects,&latches[other]);
#ifdef PUNISHER_MENU
    latch_side[other].edges=(u8)(punisher_video_scroll1_edges(GFX,board.registers,latch_side[other].left,latch_side[other].right,PUNISHER_HUDFIT_ROWS));latch_side[other].fit=1;
#endif
    mask=cpu_intc_mask_get();cpu_intc_mask_set(15);          /* slave_done runs from an interrupt */
    if(slave_busy)slave_queued=1;
    else{latch_now=&latches[other];slave_began=cpu_frt_count_get();slave_busy=1;cpu_dual_slave_notify();}
    cpu_intc_mask_set(mask);
}
#ifdef PUNISHER_MENU
static void latch_fix(void)             /* slave */
{
    /* One quick pass over the tile codes says which signs can be there at all: nearly always none. */
    unsigned seen=0;enum { SEEN_FREE=1,SEEN_CLEAR=2,SEEN_COIN=4,SEEN_CREDITS=8,SEEN_INSERT=16,SEEN_Y=32,SEEN_P=64 };
    if(!latch.map_valid[0]||latch.map_first[1]-latch.map_first[0]<PUNISHER_HUDFIT_COLUMNS*PUNISHER_HUDFIT_ROWS)return;
    {const u16 *code=(const u16 *)(latch.entries+latch.map_first[0]),*end=code+2u*PUNISHER_HUDFIT_COLUMNS*PUNISHER_HUDFIT_ROWS;
     for(;code<end;code+=2){
        unsigned c=*code;
        if(c<0x42u||c==0x160u)continue;                /* blanks, digits, the energy bars */
        if(c==0x105u||c=='F')seen|=SEEN_FREE;else if(c==0xdc4u)seen|=SEEN_CLEAR;else if(c==0x108u)seen|=SEEN_COIN;else if(c=='C')seen|=SEEN_CREDITS;else if(c==0xda0u||c==0xda1u)seen|=SEEN_INSERT;else if(c==0xde0u)seen|=SEEN_Y;else if(c==0xdaeu)seen|=SEEN_P;
     }}
    if(seen&SEEN_CLEAR)punisher_clear_fit(latch.entries+latch.map_first[0]);
    if(seen&SEEN_Y)punisher_profile_fit(latch.entries+latch.map_first[0],settings.swap);
    if(!settings.credits&&(seen&SEEN_FREE)){
        /* Free play is the home version's way: where the game writes FREE PLAY the picture says PRESS START, from the
         * same cell if the two after it are blank, else from the one before (a centred sign). The game's tall font
         * (two rows of cells, the lower one 0x10 further on; punisher_menu.c) or its 8x8 one (code = ASCII). */
        static const u16 was[2][9]={{0x105,0x181,0x104,0x104,0,0x10f,0x10b,0x100,0x188},{'F','R','E','E',0,'P','L','A','Y'}};
        static const u16 now[2][11]={{0x10f,0x181,0x104,0x182,0x182,0,0x182,0x183,0x100,0x181,0x183},{'P','R','E','S','S',0,'S','T','A','R','T'}};
        u32 *row=latch.entries+latch.map_first[0];unsigned y,x,k,font;
        for(y=0;y<PUNISHER_HUDFIT_ROWS;y++,row+=PUNISHER_HUDFIT_COLUMNS)for(x=0;x+9u<=PUNISHER_HUDFIT_COLUMNS;x++)for(font=0;font<2u;font++){
            unsigned at=x,space,half;u32 attr,gap[2];
            if((row[x]>>16)!=was[font][0])continue;      /* nearly always: this runs on every cell of every picture */
            space=row[x+4]>>16;attr=row[x]&0xffffu;
            if(!font&&y+1u>=PUNISHER_HUDFIT_ROWS)continue;
            for(k=0;k<9u&&(k==4u||(row[x+k]>>16)==was[font][k]);k++){}
            if(k<9u)continue;
            if(x+11u>PUNISHER_HUDFIT_COLUMNS||(row[x+9]>>16)!=space||(row[x+10]>>16)!=space){if(!x)continue;at=x-1u;}
            if(at+11u>PUNISHER_HUDFIT_COLUMNS)continue;
            gap[0]=row[x+4];gap[1]=row[x+4+PUNISHER_HUDFIT_COLUMNS];
            for(half=0;half<(font?1u:2u);half++)for(k=0;k<11u;k++)
                row[at+k+half*PUNISHER_HUDFIT_COLUMNS]=now[font][k]?((u32)(now[font][k]+half*0x10u)<<16)|attr:gap[half];
            x=at+10u;break;
        }
    }
    if(settings.credits&&!arcade_on&&(seen&(SEEN_COIN|SEEN_CREDITS|SEEN_INSERT))){
        /* With credits the game always has none of its own and writes INSERT COIN (tall font) in the place of a player
         * who is not playing: PRESS START instead while that player has credits left. */
        static const u16 was[11]={0x108,0x10d,0x182,0x104,0x181,0x183,0,0x102,0x10e,0x108,0x10d},now[11]={0x10f,0x181,0x104,0x182,0x182,0,0x182,0x183,0x100,0x181,0x183};
        u32 *row=latch.entries+latch.map_first[0];unsigned y,x,k,half;
        for(y=0;y+1u<PUNISHER_HUDFIT_ROWS;y++,row+=PUNISHER_HUDFIT_COLUMNS)for(x=0;x+11u<=PUNISHER_HUDFIT_COLUMNS;x++){
            u32 attr,gap[2];unsigned left;
            if((row[x]>>16)!=was[0])continue;
            attr=row[x]&0xffffu;left=credits_left[x>=PUNISHER_HUDFIT_COLUMNS/2u-5u];
            for(k=0;k<11u&&(k==6u||(row[x+k]>>16)==was[k]);k++){}
            if(k<11u)continue;
            gap[0]=row[x+6];gap[1]=row[x+6+PUNISHER_HUDFIT_COLUMNS];   /* without credits left: nothing, a home game does not ask for coins */
            for(half=0;half<2u;half++)for(k=0;k<11u;k++)row[x+k+half*PUNISHER_HUDFIT_COLUMNS]=(left&&now[k])?((u32)(now[k]+half*0x10u)<<16)|attr:gap[half];
            x+=10u;
        }
        /* The player select screen. Its CREDITS:n (8x8 font; a digit's code is its value) is the game's own count,
         * always 0 here: the second player's own instead, and the same sign 22 cells to the left for the first
         * player's. Outside a game the sign is blanked. Its big sign over the portrait of whoever is not playing
         * (16x16 letters, two cells wide, A at D80, eight letters to a row of tiles, lower halves 0x10 on), INSERT
         * COIN / FOR nP, becomes PRESS / nP START, as the game writes it in free play, while he has credits. */
        row=latch.entries+latch.map_first[0];
        for(y=0;y<PUNISHER_HUDFIT_ROWS;y++,row+=PUNISHER_HUDFIT_COLUMNS)for(x=22;x+9u<=PUNISHER_HUDFIT_COLUMNS;x++){
            static const char sign[]="CREDITS:";u32 blank;
            if((row[x]>>16)!='C')continue;
            blank=row[x-1u];
            for(k=0;k<8u&&(row[x+k]>>16)==(u8)sign[k];k++){}
            if(k<8u||(row[x+8]>>16)>9u)continue;
            if(!RAMB[0x5b40u]){for(k=0;k<9u;k++)row[x+k]=blank;break;}
            for(k=0;k<9u;k++)row[x-22u+k]=row[x+k];
            row[x+8]=(row[x+8]&0xffffu)|((u32)credits_left[1]<<16);row[x-22u+8u]=(row[x+8]&0xffffu)|((u32)credits_left[0]<<16);
            break;
        }
    }
    if(seen&(SEEN_INSERT|SEEN_P)){
        /* The player select screen's big sign over the portrait of whoever is not playing, INSERT COIN / FOR nP or
         * PRESS / nP START: whole inside the picture and with the player as Pn (punisher_hudfit.c). With credits of
         * the program's own, PRESS / Pn START while he has any left, else nothing. */
        unsigned mode[2],i;
        for(i=0;i<2u;i++)mode[i]=settings.credits&&!arcade_on?(credits_left[i]?PUNISHER_SIGN_PRESS:PUNISHER_SIGN_BLANK):PUNISHER_SIGN_KEEP;
        punisher_select_fit(latch.entries+latch.map_first[0],mode[0],mode[1],settings.swap);
    }
    if(latch.map_valid[0]&&latch.map_first[1]-latch.map_first[0]>=PUNISHER_HUDFIT_COLUMNS*PUNISHER_HUDFIT_ROWS){
        if(latch_edges)punisher_hud_fit(latch.entries+latch.map_first[0],fit_left,fit_right);   /* the status display, whole on 352 pixels */
    }
}
#endif
#define STORE(field) (*UNCACHED(volatile u32,store.field))
#ifdef PUNISHER_MENU
/* ---- SYSTEM MEMORY: the settings and the game's score table in the console's own memory ----
 * The game keeps its fifty best scores in RAM only (routine 6936 fills them from ROM at every reset): the order,
 * fifty pointers at FF7896; the entries at FF795E, eight bytes each (score in BCD, three letters, which character);
 * the best score at FF5B92. They are copied out before the game's memory is cleared and put back when 6936 has run
 * (punisher_scores_hook, called at its RTS), so they also survive A+B+C+Start and a change of settings. */
#include <bup.h>
typedef struct{u8 magic[4];PunisherSettings settings;u8 scores;u8 top[4],order[200],table[400];u32 sum;}MemoryFile;
#include "punisher_lang.h"
static void bios_language_read(void);
static u8 bios_language;     /* PUNISHER_LANG_*: from the language set in the console (bios_language_read) */
static u8 bios_region=PUNISHER_REGION_WORLD,bios_value;   /* and the region that goes with it (Japanese: Japan, English: USA, Spanish: Hispanic, any other: none), if the disc has it; the console's own number */
static MemoryFile memory_file,memory_read;static bup_t memory_bup;static u8 memory_ready,scores_kept,scores_wait,settings_known;
static u32 memory_sum(const MemoryFile *f){const u8 *p=(const u8 *)f;u32 s=0x50554e31u;unsigned i;for(i=0;i<offsetof(MemoryFile,sum);i++)s=(s<<1|s>>31)+p[i];return s;}
static int scores_capture(void)
{
    unsigned i;
    if(scores_wait)return scores_kept;      /* loaded, and the game has not taken them yet */
    for(i=0;i<50u;i++){
        unsigned at=(unsigned)RAMB[0x7898u+4u*i]<<8|RAMB[0x7899u+4u*i];
        if(RAMB[0x7896u+4u*i]!=0xffu||RAMB[0x7897u+4u*i]!=0xffu||at<0x795eu||at>0x7ae6u||((at-0x795eu)&7u))return scores_kept;
    }
    memcpy(memory_file.top,RAMB+0x5b92u,4);memcpy(memory_file.order,RAMB+0x7896u,200);memcpy(memory_file.table,RAMB+0x795eu,400);
    scores_kept=1;return 1;
}
void punisher_scores_hook(void)
{
#ifdef PUNISHER_SCORE_TEST              /* tests: a table that is not the game's own, to see it kept, saved and loaded */
    if(!scores_kept&&scores_capture()){memory_file.table[4]='S';memory_file.table[5]='A';memory_file.table[6]='T';}
#endif
    if(scores_kept){memcpy(RAMB+0x5b92u,memory_file.top,4);memcpy(RAMB+0x7896u,memory_file.order,200);memcpy(RAMB+0x795eu,memory_file.table,400);}
    scores_wait=0;
}
static int memory_open(void)
{
    static bup_devices_t devices;
    if(!memory_ready){bup_init(&memory_bup,&devices);memory_ready=1;}
    return 1;       /* what the library says of the devices is not used (its record does not match the BIOS's 16-bit one): the calls answer BUP_NON */
}
/* What the menu says of it: 1 OK, 2 NO DATA, 3 NO SPACE, 4 FAILED, 5 NO MEMORY. */
static unsigned memory_write(MemoryFile *file);
static unsigned memory_save(const PunisherSettings *s)
{
    if(!memory_open())return 5;
    memcpy(memory_file.magic,"PUN3",4);memory_file.settings=*s;if(!memory_file.settings.credits&&!free_play_kept)memory_file.settings.credits=4;memory_file.scores=(u8)((scores_capture()?1u:0u)|(stage_select_kept?2u:0u)|(free_play_kept?4u:0u));memory_file.sum=memory_sum(&memory_file);   /* scores: bit 0 the table is there, bit 1 the stage select is open for good, bit 2 free play is */
    return memory_write(&memory_file);
}
static unsigned memory_write(MemoryFile *file)
{
    bup_directory_t dir;bup_date_t date;bup_status_t st;
    memset(&dir,0,sizeof dir);memcpy(dir.filename,"THEPUNISHER",11);memcpy(dir.comment,"SETTINGS",8);dir.language=BUP_LANG_ENGLISH;
    memset(&date,0,sizeof date);date.year=46;date.month=12;date.day=7;dir.date=bup_date_set(&date);
    dir.data_size=sizeof *file;
    st=bup_write(BUP_DEVICE_INTERNAL,&dir,file,BUP_WRITE_MODE_OVERWRITE);
    if(st==BUP_OK)st=bup_verify(BUP_DEVICE_INTERNAL,"THEPUNISHER",file);
    return st==BUP_OK?1u:st==BUP_NOT_ENOUGH_MEMORY?3u:st==BUP_NON?5u:4u;
}
static unsigned memory_load(PunisherSettings *s)
{
    bup_status_t st;const PunisherSettings *in=&memory_read.settings;unsigned i;
    if(!memory_open())return 5;
    st=bup_read(BUP_DEVICE_INTERNAL,"THEPUNISHER",&memory_read);
    if(st==BUP_NOT_FOUND)return 2;
    if(st!=BUP_OK||(memcmp(memory_read.magic,"PUN2",4)&&memcmp(memory_read.magic,"PUN3",4))||memory_read.sum!=memory_sum(&memory_read))return 4;
    if(memory_read.magic[3]=='2'){   /* a file of before REGION: the settings were one byte shorter, the scores mark where the region is now */
        memory_read.scores=memory_read.settings.region;memory_read.settings.region=PUNISHER_REGION_WORLD;memory_read.magic[3]='3';memory_read.sum=memory_sum(&memory_read);
    }
    if(in->difficulty>7u||in->lives>3u||in->extend>3u||in->player_select>1u||in->credits>9u||in->swap>1u)return 4;
    for(i=0;i<PUNISHER_ACTIONS;i++)if(in->button[i]>=PUNISHER_MENU_BUTTONS)return 4;
    *s=*in;s->voices&=1u;if(!s->credits&&!(memory_read.scores&4u))s->credits=4;   /* FREE PLAY is a hidden setting, not kept until it is unlocked (a file of before may have it) */
    {unsigned k,found=0;for(k=0;k<punisher_region_count(region_file);k++)if(punisher_region_id(region_file,k)==s->region)found=1;if(!found)s->region=PUNISHER_REGION_WORLD;}   /* a region this disc does not have */
    if(memory_read.scores&2u)stage_select_kept=stage_select_open=1;
    if(memory_read.scores&4u)free_play_kept=1;
    if(memory_read.scores&1u){memory_file=memory_read;scores_kept=1;scores_wait=1;}
    return 1;
}
/* The stage select (2) or free play (4) open for good: into the file there is, which stays as it is otherwise, or into a new one with the
 * settings in use. */
static void memory_unlock(unsigned what)
{
    if(what&2u)stage_select_kept=stage_select_open=1;
    if(what&4u)free_play_kept=1;
    if(!memory_open())return;
    if(bup_read(BUP_DEVICE_INTERNAL,"THEPUNISHER",&memory_read)==BUP_OK&&!memcmp(memory_read.magic,"PUN3",4)&&memory_read.sum==memory_sum(&memory_read)){
        memory_read.scores|=(u8)(what&6u);memory_read.sum=memory_sum(&memory_read);memory_write(&memory_read);
    }else memory_save(&settings);
}
static PunisherMenu menu;
static void menu_regions(void){unsigned k;menu.regions=(u8)punisher_region_count(region_file);if(menu.regions>4u)menu.regions=4;for(k=0;k<menu.regions;k++)menu.region_id[k]=(u8)punisher_region_id(region_file,k);}
static u16 menu_held;static u8 menu_pad,auto_player,auto_coins,auto_extra,sound_tested,note_left;static u16 sound_tested_at;static int auto_time;
/* Paused: PAUSE where the TIME sign is, as in the Mega Drive version; nothing if the sign is not on screen. The picture
 * is made again from the last latch with the sign's eight scroll 1 cells changed; the game's memory is not touched and
 * its next interrupt latches the map again. */
#include "punisher_pause_data.h"
static void pause_sign(void)
{
    u32 *cells;unsigned count,up,down,i;
    while(slave_busy){}
    if(!latch.map_valid[0])return;
    cells=UNCACHED(u32,latch.entries[0])+latch.map_first[0];count=(unsigned)(latch.map_first[1]-latch.map_first[0]);   /* as the slave left them */
    for(up=0;up+3<count;up++)if((cells[up]>>16)==0x16cu&&(cells[up+1]>>16)==0x16du&&(cells[up+2]>>16)==0x16eu&&(cells[up+3]>>16)==0x16fu)break;
    for(down=0;down+3<count;down++)if((cells[down]>>16)==0x17cu&&(cells[down+1]>>16)==0x17du&&(cells[down+2]>>16)==0x17eu&&(cells[down+3]>>16)==0x17fu)break;
    if(up+3>=count||down+3>=count)return;
    punisher_video_extra=punisher_pause_tiles;
    for(i=0;i<4;i++){
        cells[up+i]=(cells[up+i]&0xffffu)|((u32)(PUNISHER_VIDEO_EXTRA+i)<<16);
        cells[down+i]=(cells[down+i]&0xffffu)|((u32)(PUNISHER_VIDEO_EXTRA+4u+i)<<16);
    }
    latch_fit=0;
    slave_began=cpu_frt_count_get();slave_busy=1;cpu_dual_slave_notify();
}
/* Start at an area: the game goes on behind NOW LOADING, silent, as fast as it can. */
static void area_hide_begin(void)
{
    while(slave_busy){}
#ifdef PUNISHER_SOUND
    punisher_sound_skip(1);
#endif
#ifdef PUNISHER_LOADING
    punisher_screen_loading(punisher_loading_cells,PUNISHER_LOADING_COLUMNS,punisher_loading_colours,0);
#endif
    area_hide=1;
}
static void area_hide_end(void)
{
    area_hide=0;start_held=3;
    while(slave_busy){}
    if(punisher_video_init(&video,punisher_screen_vram2(),punisher_screen_cram(),punisher_screen_textures(),
        punisher_screen_cluts(),PUNISHER_SCREEN_SPRITE_TILES,graphics,0))boot_fail("after the start at an area",0);
    cpu_cache_purge();
#ifdef PUNISHER_SOUND
    punisher_sound_skip(0);
#endif
}
/* The menu's picture: the still of the title screen as a latch, with the menu's text in its scroll 1 cells. */
/* The scenes are kept as runs of equal 32-bit words (build_boot.py scene_pack): count, kind, then one word repeated
 * (kind 1) or count words (kind 0). */
static void scene_unpack(const u8 *from,u8 *to,u32 bytes)
{
    u8 *end=to+bytes;
    while(to<end){
        unsigned count=(unsigned)((from[0]<<8)|from[1]),run=from[3];
        from+=4;
        if(run){for(;count&&to<end;count--,to+=4)memcpy(to,from,4);from+=4;}
        else{u32 n=count*4u;if(n>(u32)(end-to))n=(u32)(end-to);memcpy(to,from,n);to+=n;from+=count*4u;}
    }
}
static void menu_picture(void)
{
    _Static_assert(PUNISHER_MENU_SCENE_BYTES==sizeof latch,"scene made for another latch");
    while(slave_busy){}
    scene_unpack(punisher_menu_scene,(u8 *)&latch,sizeof latch);
    punisher_menu_draw(&menu,latch.entries+latch.map_first[0],44,28,latch.entries[latch.map_first[0]+27u*44u+43u]);
    latch_fit=0;
    slave_began=cpu_frt_count_get();slave_busy=1;cpu_dual_slave_notify();
}
#ifdef PUNISHER_SELECT_SCENE
/* Play Game with PLAYER SELECT on, as in the Mega Drive version: the game's player select screen with nobody in yet
 * (a still: both portraits, PRESS nP START on each) and its music, until someone presses Start; he is who begins.
 * The game then shows the same screen with him in. With the pads exchanged (PLAYER 1: NICK FURY) so are the numbers. */
static u8 select_on,arcade_coins;   /* arcade_coins: put in with L and R on that screen in the arcade mode */
static void select_picture(void)
{
    _Static_assert(PUNISHER_SELECT_SCENE_BYTES==sizeof latch,"scene made for another latch");
    while(slave_busy){}
    scene_unpack(punisher_select_scene,(u8 *)&latch,sizeof latch);
    {
        /* The signs: Pn for nP. In the arcade mode INSERT COIN / FOR Pn until a coin is in (L or R), and the count. */
        u32 *cells=latch.entries+latch.map_first[0];unsigned mode=arcade_on?(arcade_coins?PUNISHER_SIGN_PRESS:PUNISHER_SIGN_INSERT):PUNISHER_SIGN_KEEP;
        punisher_select_fit(cells,mode,mode,menu.settings.swap);
        if(arcade_on){
            static const char sign[]="CREDITS:";unsigned k;u32 *to=cells+27u*PUNISHER_HUDFIT_COLUMNS+30u;   /* where the game writes it (8x8 font; a digit's code is its value) */
            for(k=0;k<8u;k++)to[k]=(u32)(u8)sign[k]<<16;
            to[8]=(u32)arcade_coins<<16;
        }
    }
    latch_fit=0;
    slave_began=cpu_frt_count_get();slave_busy=1;cpu_dual_slave_notify();
}
#else
enum{select_on=0,arcade_coins=0};
#endif
/* A sound of the menu's own (the gestures): whatever the sound test had sounding stops; if the set of effects loaded
 * does not have it, the first one that does is loaded first (as the sound test does). */
#ifdef PUNISHER_SOUND
/* The effect at a place of the sound test's list, loaded if it is not: its bank of the sound test (three hold them
 * all, in the order of the list, so going through it loads twice at most); without banks, the first set that has it.
 * test: for the sound test itself, which does not take it from a stage's set left by SOUND SET (another quality). */
static void sound_wanted(unsigned i,int test)
{
    unsigned n=0;
#ifdef PUNISHER_TEST_BANKS
    if(sound_set_now>=TEST_SET){if(punisher_test_bank[i]+TEST_SET==sound_set_now)return;}
    else if(((punisher_test_sets[i]>>sound_set_now)&1u)&&!(test&&sound_set_now))return;
    if(sound_lba[TEST_SET+punisher_test_bank[i]]){sound_set_change(TEST_SET+punisher_test_bank[i]);return;}
    if(sound_set_now>=TEST_SET)return;
#else
    if((punisher_test_sets[i]>>sound_set_now)&1u)return;
#endif
    while(n<sound_sets&&!((punisher_test_sets[i]>>n)&1u))n++;
    if(n<sound_sets&&sound_lba[n])sound_set_change(n);
}
static void menu_sound(unsigned code)
{
    unsigned i;
    if(sound_tested){sound_tested=0;punisher_sound_quiet();}
    for(i=0;i<PUNISHER_TEST_SOUNDS&&punisher_test_sound[i]!=code;i++){}
    if(i<PUNISHER_TEST_SOUNDS)sound_wanted(i,0);
    punisher_sound_test(code);
}
/* The effects a game from the menu begins with. The sound of whoever comes in, his voice and the coin are in the menu's
 * set and in that of STAGE 1: this one goes in at once if that is the stage, so that nothing is loaded afterwards; for
 * the others it is the menu's, there already as a rule, and the stage's comes after the player select screen. */
static void select_effects(void)
{
    unsigned set=menu.stage&&sound_set_now!=1u?0u:1u;
    if(set<sound_sets&&sound_lba[set]&&set!=sound_set_now)sound_set_change(set);
    sound_set_keep=1;
}
#else
#define menu_sound(code) ((void)0)
#endif
/* 0: the menu is open, no interrupt for the game. -1: the game goes on (with the coin and Start this puts in). */
static u16 menu_idle;
static int menu_gate(unsigned start_edge)
{
    unsigned i,keys=0,pressed;
    for(i=0;i<2;i++){
        unsigned k=0;
        if(!pad[i].connected)continue;
        if(pad[i].pressed.button.up)k|=PUNISHER_MENU_UP;
        if(pad[i].pressed.button.down)k|=PUNISHER_MENU_DOWN;
        if(pad[i].pressed.button.left)k|=PUNISHER_MENU_LEFT;
        if(pad[i].pressed.button.right)k|=PUNISHER_MENU_RIGHT;
        if(pad[i].pressed.button.start||pad[i].pressed.button.a||pad[i].pressed.button.c)k|=PUNISHER_MENU_OK;
        if(pad[i].pressed.button.a)k|=PUNISHER_MENU_A;
        if(pad[i].pressed.button.x)k|=PUNISHER_MENU_X;
        if(pad[i].pressed.button.y)k|=PUNISHER_MENU_Y;
        if(pad[i].pressed.button.b)k|=PUNISHER_MENU_BACK;
        if(pad[i].pressed.button.l)k|=PUNISHER_MENU_PAGE_LEFT;
        if(pad[i].pressed.button.r)k|=PUNISHER_MENU_PAGE_RIGHT;
        if((k&PUNISHER_MENU_OK)&&!(menu_held&PUNISHER_MENU_OK))menu_pad=(u8)i;
        keys|=k;
    }
    pressed=keys&~menu_held;menu_held=(u16)keys;
    if(unlock_wanted){unsigned what=unlock_wanted;unlock_wanted=0;unlock_notice|=(u8)what;while(slave_busy){}memory_unlock(what);}   /* the ending of a whole game on EXTRA HARD or HARDEST */
#ifdef PUNISHER_UNLOCK_TEST                /* tests: as if that ending had come, a few seconds into the first stage played */
    {static u16 seen;if(RAMB[0x5b40u]&&IN_LEVEL()&&seen<600u&&++seen==600u){hardest_run=PUNISHER_UNLOCK_TEST;punisher_ending_hook();}}   /* --define PUNISHER_UNLOCK_TEST=1 (EXTRA HARD) or 2 (HARDEST) */
#endif
#ifdef PUNISHER_ENDING_TEST                /* tests: ten seconds into the last area of the LAST STAGE (Stage Select is open), the stage is over: the ending */
    {static u16 there;stage_select_open=1;if(RAMB[0x5b40u]&&IN_LEVEL()&&RAMB[0x5bb9u]==5u&&RAMB[0x5f96u]==4u&&RAMB[0x5acfu]==8u&&there<600u&&++there==600u){RAMB[0x5aceu]=0;RAMB[0x5acfu]=0x10u;}}
#endif
    if(menu_wanted){                    /* after A+B+C+Start: straight to the menu */
        punisher_menu_open(&menu,&settings,stage_select_open);menu_regions();menu.row=(u8)(menu_wanted-1u);menu_wanted=0;menu_on=1;menu_idle=0;
#ifdef PUNISHER_SOUND
        menu.music=punisher_test_music;menu.musics=PUNISHER_TEST_MUSICS;menu.sound=punisher_test_sound;menu.sounds=PUNISHER_TEST_SOUNDS;menu.sound_sets=punisher_test_sets;menu.sets=sound_sets<8u?sound_sets:7u;
#endif
        menu_held=(u16)(keys|PUNISHER_MENU_OK);pressed=0;
#ifdef PUNISHER_SOUND
        punisher_sound_menu(1,0);
#endif
        menu.arcade=arcade_on;menu.free_play=free_play_kept;menu_picture();
    }
    if(boot_mask){
        int game=RAMB[0x5b40u]!=0;
#ifdef PUNISHER_SOUND
        if(game||punisher_sound_music_asked()){
#else
        if(game){
#endif
            boot_mask=0;
            if(mask_sign){              /* the sign took cells and names of the plan's: it starts again */
                mask_sign=0;while(slave_busy){}
                if(punisher_video_init(&video,punisher_screen_vram2(),punisher_screen_cram(),punisher_screen_textures(),
                    punisher_screen_cluts(),PUNISHER_SCREEN_SPRITE_TILES,graphics,0))boot_fail("after the hidden restart",0);
                cpu_cache_purge();
            }
#ifdef PUNISHER_SOUND
            if(menu_on&&!select_on&&!sound_tested)punisher_sound_pause(1);
#endif
        }
    }
    if(menu_on){
        int r;u16 menu_at=(u16)(menu.screen<<8|menu.row);
        if(menu.unlocked){              /* the notice of what the ending opened: as long as its tune and a little more, then Play Game / Options */
            menu_idle=0;pressed=0;
        }
        menu.arcade=arcade_on;menu.free_play=free_play_kept;
#ifdef PUNISHER_SELECT_SCENE
        if(select_on){
            r=PUNISHER_MENU_STAY;
            if(arcade_on&&(pressed&(PUNISHER_MENU_PAGE_LEFT|PUNISHER_MENU_PAGE_RIGHT))&&arcade_coins<9u){   /* a coin */
                arcade_coins++;
#ifdef PUNISHER_SOUND
                punisher_sound_test(0x001cu);
#endif
                select_picture();
            }
            if((pressed&PUNISHER_MENU_OK)&&(!arcade_on||arcade_coins)){select_on=0;r=PUNISHER_MENU_PLAY;
#ifdef PUNISHER_SOUND
                if(menu.settings.player_select)punisher_sound_keep(0x00a1u);   /* without its own screen (the arcade mode always shows this one) the game does not ask for it */
#endif
            }else if((pressed&PUNISHER_MENU_BACK)||++menu_idle>3600u){     /* back to the menu */
                select_on=0;menu_idle=0;sound_set_keep=0;
#ifdef PUNISHER_SOUND
                punisher_sound_quiet();punisher_sound_pause(1);
#endif
                menu_picture();
            }
            if(keys)menu_idle=0;
            pressed=0;
        }else{
            r=punisher_menu_step(&menu,pressed,keys);
            if(r==PUNISHER_MENU_PLAY&&(menu.settings.player_select||arcade_on)){   /* the arcade mode: always, it is where the coins go in */
                select_on=1;arcade_coins=0;menu_idle=0;r=PUNISHER_MENU_STAY;pressed=0;
#ifdef PUNISHER_SOUND
                select_effects();       /* now, so that no load stops the music */
                sound_tested=0;punisher_sound_test(0x00a1u);          /* the music of the player select screen */
#endif
                select_picture();
            }
        }
#else
        r=punisher_menu_step(&menu,pressed,keys);
#endif
        if(menu.unlocked&&!--notice_left){
            menu.unlocked=0;pressed=1;
#ifdef PUNISHER_SOUND
            punisher_sound_quiet();punisher_sound_pause(1);
#endif
        }
        if((u16)(menu.screen<<8|menu.row)!=menu_at)pressed|=1u;   /* a page turned as L or R was let go: nothing pressed, and another picture */
        if(r==PUNISHER_MENU_ARCADE){
            arcade_on^=1u;menu.arcade=arcade_on;menu.free_play=free_play_kept;menu.arcade_note=(u8)(arcade_on?1u:2u);note_left=180;   /* the sign: three seconds, or until the options are left */
            menu_sound(arcade_on?0x001cu:0x0020u);                              /* a coin; The Punisher's last scream */
            r=PUNISHER_MENU_STAY;pressed=1;
        }else if(r==PUNISHER_MENU_STAGES){stage_select_open=1;menu_sound(0x00b1u);r=PUNISHER_MENU_STAY;pressed=1;}   /* his voice in the special move */
        if(menu.arcade_note&&(!menu.screen||!--note_left)){menu.arcade_note=0;pressed|=1u;}
        if(!select_on&&!menu.screen&&r==PUNISHER_MENU_STAY&&(menu.changed||coins_booted!=(u8)COINS(menu.settings))){
            /* Back on Play Game / Options with a setting the game only reads at its reset: it starts again now, behind the menu. */
            settings=menu.settings;boot_mask=1;mask_sign=0;menu_wanted=2;auto_on=0;start_area=0;sound_set_keep=0;pause_diag[1]++;   /* 2: the cursor stays on Options */
            while(slave_busy){}
            punisher_coroutine_switch(&game_co,&main_co);   /* never comes back */
        }
        if(select_on){}
        else if(keys||menu.screen)menu_idle=0;
        else if(++menu_idle>3600u&&r==PUNISHER_MENU_STAY)r=PUNISHER_MENU_CLOSE;   /* a minute on Play Game / Options: back to the attract mode */
#ifdef PUNISHER_SOUND
        /* The sound test stops when the cursor leaves its row (another row, another page, out of the options). */
        /* VOICES changed and the cursor off its row: the other set of effects now, so that the sound test has them. */
        if(!select_on&&menu.settings.voices!=sound_ja){
            static u8 pending;static u16 at;u16 now=(u16)(menu.screen<<8|menu.row);
            if(!pending){pending=1;at=now;}
            else if(now!=at){
                pending=0;sound_ja=menu.settings.voices;
                if(sound_tested){sound_tested=0;punisher_sound_quiet();}
                if(sound_set_ja!=(u8)(sound_ja&&sound_lba_ja[sound_set_now]))sound_set_change(sound_set_now);
                pressed=1;
            }
        }
        if(sound_tested&&!select_on&&sound_tested_at!=(u16)(menu.screen<<8|menu.row)){sound_tested=0;punisher_sound_quiet();}
        if(r==PUNISHER_MENU_SOUND){     /* an effect that is not in the set loaded: the first set that has it, behind the loading screen */
            if(menu.play_sound){
                if(!menu.sound_set)sound_wanted(menu.play_sound-1u,1);
                else if(sound_set_now!=menu.sound_set-1u&&sound_lba[menu.sound_set-1u])sound_set_change(menu.sound_set-1u);   /* SOUND SET: from that set, as it sounds in that stage */
            }
            punisher_sound_test(menu.play);sound_tested=1;sound_tested_at=(u16)(menu.screen<<8|menu.row);r=PUNISHER_MENU_STAY;pressed=1;
        }
#endif
        if(r==PUNISHER_MENU_MEMORY){
            if(menu.memory_load){
                menu.memory_note=(u8)memory_load(&menu.settings);
                if(menu.memory_note==1u)menu.changed=1;
                if(stage_select_open)menu.stage_select=1;   /* the game starts again with them, behind the menu, once back on Play Game / Options */
            }else menu.memory_note=(u8)memory_save(&menu.settings);
            r=PUNISHER_MENU_STAY;pressed=1;
        }
        if(r==PUNISHER_MENU_STAY){
            if(pressed)menu_picture();
            if(!boot_mask)return 0;
            board.players=0xffffu;board.system=0xffffu;return -1;   /* the game goes on starting behind the menu, without the pads */
        }
        if(coins_booted!=(u8)COINS(menu.settings))menu.changed=1;   /* free play or coins: the game reads it at power on */
        settings=menu.settings;menu_on=0;start_held=3;
        while(slave_busy){}
        video.raw_valid=0;              /* every colour of the game again with its next picture */
#ifdef PUNISHER_SOUND
        punisher_sound_pause(0);punisher_sound_menu(0,r==PUNISHER_MENU_PLAY);
        if(sound_tested){sound_tested=0;punisher_sound_quiet();}
        if(sound_ja!=settings.voices&&!menu.changed&&!boot_mask){   /* VOICES: the other set of effects (a restart loads it itself) */
            sound_ja=settings.voices;
            if(sound_set_ja!=(u8)(sound_ja&&sound_lba_ja[sound_set_now]))sound_set_change(sound_set_now);
        }
#endif
        if(r==PUNISHER_MENU_PLAY){auto_on=1;auto_time=0;auto_coins=0;auto_extra=(u8)(arcade_on&&arcade_coins?arcade_coins-1u:0u);auto_player=(u8)SIDE(menu_pad);start_stage=(u8)(menu.stage+1u);start_area=(u8)(menu.stage<6u&&menu.area<punisher_area_count[menu.stage]?menu.area:0u);area_stage=menu.stage;credits_left[0]=credits_left[1]=settings.credits;if(credits_left[auto_player])credits_left[auto_player]--;
            hardest_run=(u8)(!menu.screen&&settings.credits&&!arcade_on?(settings.difficulty==7u?2u:settings.difficulty==6u?1u:0u):0u);}   /* Play Game itself, not the stage select page */
#ifdef PUNISHER_SOUND
        if(r==PUNISHER_MENU_PLAY)select_effects();   /* without the player select screen; with it they are there already */
#endif
        if(boot_mask||menu.changed){    /* the game is starting again, or has to (it reads them at its reset): behind the sign */
            while(slave_busy){}
#ifdef PUNISHER_WAIT_SIGN
            punisher_screen_loading(punisher_wait_cells,PUNISHER_WAIT_COLUMNS,punisher_wait_colours,1);mask_sign=1;
#elif defined(PUNISHER_LOADING)
            punisher_screen_loading(punisher_loading_cells,PUNISHER_LOADING_COLUMNS,punisher_loading_colours,0);mask_sign=1;
#endif
        }
        if(menu.changed){pause_diag[1]++;boot_mask=1;auto_time=-240;punisher_coroutine_switch(&game_co,&main_co);}   /* never comes back */
        return 0;
    }
    if(boot_mask){board.players=0xffffu;board.system=0xffffu;}   /* no pads for a game that is starting again unseen: only the program's own coin and Start below */
    if(!auto_on&&!boot_mask&&!RAMB[0x5b40u]&&(start_edge||unlock_notice)){   /* attract mode; or the game that reached the ending is over */
        punisher_menu_open(&menu,&settings,stage_select_open);menu_regions();menu_on=1;menu_idle=0;
#ifdef PUNISHER_SOUND
        menu.music=punisher_test_music;menu.musics=PUNISHER_TEST_MUSICS;menu.sound=punisher_test_sound;menu.sounds=PUNISHER_TEST_SOUNDS;menu.sound_sets=punisher_test_sets;menu.sets=sound_sets<8u?sound_sets:7u;
#endif
        menu_held=(u16)(keys|PUNISHER_MENU_OK);
#ifdef PUNISHER_SOUND
        punisher_sound_pause(1);punisher_sound_menu(1,0);
#endif
        if(unlock_notice){
            menu.unlocked=unlock_notice;unlock_notice=0;notice_left=450;   /* the stage clear tune is 5.8 s */
#ifdef PUNISHER_SOUND
            sound_tested=0;punisher_sound_test(0x0010u);
#endif
        }
        menu.arcade=arcade_on;menu.free_play=free_play_kept;menu_picture();
        return 0;
    }
#ifdef PUNISHER_AUTOPLAY                /* measuring: whoever stops playing continues at once, without end */
    if(!auto_on&&RAMB[0x5b40u])for(i=0;i<2;i++)if(autoplay_seen[i]&&PLAYER_RECORD(i)!=1){auto_on=2;auto_time=0;auto_player=(u8)i;}
    for(i=0;i<2;i++)if(PLAYER_RECORD(i)==1)autoplay_seen[i]=1;
#endif
    /* With credits (not free play) each player has his own: Start of one who is not playing, while he has any left,
     * is a coin and Start from the program. Without credits left his Start does nothing. */
    if(settings.credits&&!arcade_on&&!auto_on&&RAMB[0x5b40u])for(i=0;i<2;i++)if(((start_edge>>i)&1u)&&PLAYER_RECORD(i)!=1&&credits_left[i]){
        auto_on=2;auto_time=0;auto_player=(u8)i;auto_coins=1;credits_left[i]--;
    }
    /* Play Game. Free play: Start for that player, once the game is ready for it (after a restart it sets itself up
     * first), until it has him playing. With credits: first his coin, again every while until the game has taken
     * it (FF5B40); then Start. */
    if(auto_on==1){
        if(!COINS(settings)){if(++auto_time>0){auto_on=2;auto_time=0;}}
        else if(RAMB[0x5b40u]){auto_on=2;auto_time=0;auto_coins=auto_extra;auto_extra=0;}   /* the arcade mode: the rest of the coins put in on the player select screen */
        else{if(auto_time>=0&&auto_time%180<6)board.system&=(u16)~0x0100u;if(++auto_time>3600)auto_on=0;}
    }
    if(auto_on==2){
        unsigned t=(unsigned)auto_time++;
        if((RAMB[0x5b40u]&&PLAYER_RECORD(auto_player)==1)||t>1800u)auto_on=0;   /* in a game: the demonstrations of the attract mode have players too */
        else{
            if(t<16u*auto_coins){if((t&15u)<6u)board.system&=(u16)~0x0100u;}   /* a coin every 16 frames, then Start */
            else if(((t-16u*auto_coins)&31u)>=20u&&((t-16u*auto_coins)&31u)<24u)board.system&=(u16)~(0x1000u<<auto_player);
        }
    }
    return -1;
}
#endif
#else
#define STORE(field) (store.field)
#endif
static void video_hook(void)
{
    static u32 last_blank,decoded_before,decoded_last;u32 at=(((u32)board.registers[0]<<8)&0x3ffffu)&~0x7ffu,blanks=boot_diag[11];int rc,behind;
    if(at>0x30000u-0x800u)at=0x30000u-0x800u;
    if(k_irqs&&blanks-last_blank>boot_diag[17])boot_diag[17]=blanks-last_blank;
    if(k_irqs&&blanks-last_blank>1)boot_diag[decoded_last?33:34]+=blanks-last_blank-1;
    decoded_before=STORE(misses);
    behind=k_irqs&&blanks-last_blank>1;          /* a vertical blank went by without its interrupt: the game is late */
    last_blank=blanks;
#ifdef PUNISHER_PACED
    {u16 began=cpu_frt_count_get();
     if((u16)(began-blank_time)>224u)boot_diag[22]++;
    /* The list goes on screen one frame after the registers (punisher_screen.h):
     * that is the board's own lag, so the list is taken as it is now. */
#ifdef PUNISHER_SLAVE
    rc=0;
    if(boot_mask||area_hide){}else if(slave_busy){
        /* The picture before is not ready. This one waits its turn if the game is on time; if the game itself is late
         * it is left out, as the master's part of a picture (latch, colours, list) would make it later still. */
#ifndef PUNISHER_QUEUE_LATE
#define PUNISHER_QUEUE_LATE 700u    /* FRT counts after the blank (3,3 ms); 0: never wait, as before the second latch */
#endif
        if(slave_queued||behind||(u16)(began-blank_time)>=PUNISHER_QUEUE_LATE)boot_diag[50]++;else{slave_queue(GFX+at);boot_diag[51]++;}
    }else{slave_start(GFX+at);boot_diag[51]++;}
#else
    {u16 t=cpu_frt_count_get();
    rc=punisher_video_update(&video,GFX,board.registers,GFX+at,0,&picture);
    boot_diag[24]+=(u16)(cpu_frt_count_get()-t);}
    if(!rc)punisher_screen_present(&picture);
    punisher_screen_colours(video.cram_dirty);
#endif
    began=(u16)(cpu_frt_count_get()-began);boot_diag[20]+=began;
    {u32 logic=task_ticks;task_ticks=0;
     boot_diag[36]+=logic;if(logic>boot_diag[37])boot_diag[37]=logic;
     boot_diag[38+(logic<896?0:logic<1792?1:logic<2688?2:logic<3584?3:4)]++;
     logic_last=logic;}
#ifndef PUNISHER_SLAVE
    if(began>boot_diag[21])boot_diag[21]=began;
#endif
    }
#elif defined(PUNISHER_SLAVE)
    slave_start(object_latch);
    memcpy(object_latch,GFX+at,0x800);
    while(slave_busy){}
    rc=(int)boot_diag[15];
#else
    rc=punisher_video_update(&video,GFX,board.registers,object_latch,0,&picture);
    memcpy(object_latch,GFX+at,0x800);
    if(!rc)punisher_screen_present(&picture);
    punisher_screen_colours(video.cram_dirty);
#endif
#ifndef PUNISHER_SLAVE
    if(rc){boot_diag[14]++;boot_diag[15]=(u32)rc;}
#endif
    boot_diag[16]=STORE(misses);decoded_last=STORE(misses)!=decoded_before;boot_diag[35]+=decoded_last;
    if(STORE(failures))boot_fail("graphics block did not decode",STORE(failures));
#ifdef PUNISHER_SNAP
    if((k_irqs+82u)%PUNISHER_SNAP==0){
        /* Still picture: registers, list and frame buffer all settle. */
        wait_blanks(4);boot_diag[12]=k_irqs;boot_diag[15]=(u32)rc;boot_diag[13]++;wait_blanks(3);
    }
#endif
}
#else
#define video_hook() ((void)0)
#endif
static void boot_hook(void)
{
#ifdef PUNISHER_TEST_PAD
    /* Fixed pad schedule by interrupt number, the same as the PC free run
     * with --free-pad (coin, start, then right): compares a started game. */
    {u16 players=0xffffu,system=0xffffu;
     if(k_irqs>=510&&k_irqs<=516)system&=(u16)~0x0100u;
     if(k_irqs>=610&&k_irqs<=616)system&=(u16)~0x1000u;
     if(k_irqs>=900)players&=(u16)~0x0001u;
     board.players=players;board.system=system;}
#endif
#ifdef PUNISHER_MENU
    area_poll();
#endif
    video_hook();
#ifndef BOOT_NO_HASH   /* BOOT_NO_HASH: timing runs, nothing to compare */
    u32 h=2166136261u;unsigned i;const HashWord *p=(const HashWord *)RAMB;
    for(i=0;i<0x4000;i++)h=(h^p[i])*16777619u;
    p=(const HashWord *)GFX;
    for(i=0;i<0xc000;i++)h=(h^p[i])*16777619u;
    if(k_irqs<HASHES)boot_hash[k_irqs]=h;
#endif
#ifdef PUNISHER_POKE_TEST                  /* tests: with PUNISHER_TEST_PAD, stage 1 gives way to the ending of a game without a continue */
    if(k_irqs==1300u){RAMB[0x5bb9u]=5u;RAMB[0x5aceu]=0;RAMB[0x5acfu]=0x10u;}
    if(k_irqs==2900u)RAMB[0x5ff6u]=3u;
#endif
    boot_diag[2]=k_irqs+1;
    if(*UNCACHED(volatile u32,slave_fault[1]))fault_report(slave_fault[0],slave_fault[1]);
#if defined(PUNISHER_FAULT_TEST)&&PUNISHER_FAULT_TEST==1
    if(k_irqs==600)__asm__ volatile(".word 0xfffd");   /* tests: an illegal instruction on the master */
#endif
    boot_diag[8]=board.unknown_reads;boot_diag[9]=board.unknown_writes;boot_diag[10]=board.last_unknown;
    /* The lowest bytes of every native stack must still hold their fill: a
     * stack that reached them has run into its neighbour. */
    {unsigned slot;for(slot=0;slot<16;slot++)if(k_live[slot]&&(*(const u32 *)task_stack[slot]!=0xa5a5a5a5u))boot_fail("task stack overflow, slot",slot);}
    /* One stack every four interrupts (all sixteen in about a second), and
     * only as far as the least free seen so far: this is diagnosis and must
     * not cost a frame. */
    if(!(k_irqs&3)){
        unsigned slot=(k_irqs>>2)&15,least=boot_diag[6];
        if(k_live[slot]){
            const u32 *p=(const u32 *)task_stack[slot];unsigned n=0,words=least>>2;
            while(n<words&&p[n]==0xa5a5a5a5u)n++;
            if(n<words){
                n<<=2;while(task_stack[slot][n]==0xa5)n++;
                boot_diag[6]=least=n;
                if(least<512)boot_fail("task stack nearly full",least);
            }
        }
    }
}

/* ---- loading ---- */
static u32 be16(const u8 *p){return ((u32)p[0]<<8)|p[1];}
static u32 be32(const u8 *p){return (be16(p)<<16)|be16(p+2);}
static u32 rom_lba,code_lba,code_bytes,pack_lba,pack_bytes,nocart_lba;
/* Sets of effects: SND.BIN alone, or SND0.BIN.. (tools/sound_pack.py --sets), one image of SCSP RAM each. */
#ifndef SOUND_SETS
#define SOUND_SETS 12u
#define TEST_SET 8u                      /* from here on: the banks of the menu's sound test (SNTn.BIN, SNUn.BIN), every effect in the order of the codes */
#endif
static u32 sound_lba[SOUND_SETS],sound_bytes[SOUND_SETS];static u8 sound_sets,sound_set_now;
static u32 sound_lba_ja[SOUND_SETS],sound_bytes_ja[SOUND_SETS];static u8 sound_ja,sound_set_ja;   /* SNJn.BIN: the sets with the Japanese voices (LANGUAGE); sound_ja: wanted, sound_set_ja: loaded */
volatile u32 cd_retries;                /* data reads asked for again (read from the emulator, or on the fault panel) */
static int read_sector(u32 fad){int rc=cd_block_sector_read(fad,sector);cpu_cache_purge();return rc;}
static int read_bytes(u32 lba,u8 *destination,unsigned bytes)
{
    /* As the library's cd_block_sectors_read, but it never waits for ever: on a console an order given while the
     * drive is still seeking (a music asked for or paused a moment before) may be lost, and then no sector comes.
     * The drive is given time to come to rest first, and the order is given again for what is left when nothing
     * has arrived for three seconds. Emulators answer at once and never get here. */
    u32 sectors=bytes/2048u,done=0,since,spins;unsigned tries=0;cd_block_status_t status;
    if(((uintptr_t)destination&31u)||(bytes&2047u))return -1;
    while(done<sectors){
        for(since=boot_diag[11],spins=0;boot_diag[11]-since<120u&&spins<4000u;spins++){   /* at rest: paused or stopped */
            if(cd_block_cmd_status_get(&status))continue;
            if((status.cd_status&15u)==CD_STATUS_PAUSE||(status.cd_status&15u)==CD_STATUS_STANDBY)break;
        }
        if(cd_block_cmd_selector_reset(0,0)||cd_block_cmd_cd_dev_connection_set(0)||cd_block_cmd_disk_play(0,lba+150u+done,(int32_t)(sectors-done))){
            if(++tries>20u)return -1;
            continue;
        }
        for(since=boot_diag[11],spins=0;done<sectors;){
            u32 ready=(u32)cd_block_cmd_sector_number_get(0);
            if(!ready){
                if(boot_diag[11]-since>180u||++spins>200000u){cd_retries++;break;}   /* the order again, from the first sector missing */
                continue;
            }
            if(ready>sectors-done)ready=sectors-done;
            if(cd_block_transfer_data(0,0,destination+done*2048u,ready*2048u)){cd_retries++;break;}
            done+=ready;since=boot_diag[11];spins=0;
        }
        if(done<sectors&&++tries>20u)return -1;
    }
    cpu_cache_purge();return 0;
}
static int find_files(void)
{
    unsigned root,at;
    if(read_sector(166)||memcmp(sector+1,"CD001",5))return 1;
    root=be32(sector+162);
    if(read_sector(root+150))return 2;
    for(at=0;at<2048&&sector[at];at+=sector[at]){
        unsigned size=sector[at],length=sector[at+32];const u8 *name=sector+at+33;
        if(size<34||size>2048-at)return 3;
        if(length==9&&!memcmp(name,"ROM.BIN;1",9))rom_lba=be32(sector+at+6);
        if(length==10&&!memcmp(name,"CODE.BIN;1",10)){code_lba=be32(sector+at+6);code_bytes=be32(sector+at+14);}
        if(length==12&&!memcmp(name,"REGION.BIN;1",12))region_lba=be32(sector+at+6);
        if(length==12&&!memcmp(name,"NOCART.BIN;1",12))nocart_lba=be32(sector+at+6);
        if(length==9&&!memcmp(name,"GFX.BIN;1",9)){pack_lba=be32(sector+at+6);pack_bytes=be32(sector+at+14);}
        if(length==9&&!memcmp(name,"SND.BIN;1",9)){sound_lba[0]=be32(sector+at+6);sound_bytes[0]=be32(sector+at+14);if(!sound_sets)sound_sets=1;}
        if(length==10&&!memcmp(name,"SNJ",3)&&!memcmp(name+4,".BIN;1",6)&&name[3]>='0'&&name[3]<(u8)('0'+SOUND_SETS)){
            unsigned n=name[3]-'0';sound_lba_ja[n]=be32(sector+at+6);sound_bytes_ja[n]=be32(sector+at+14);
        }
        if(length==10&&(!memcmp(name,"SNT",3)||!memcmp(name,"SNU",3))&&!memcmp(name+4,".BIN;1",6)&&name[3]>='0'&&name[3]<(u8)('0'+SOUND_SETS-TEST_SET)){
            unsigned n=TEST_SET+name[3]-'0';
            if(name[2]=='T'){sound_lba[n]=be32(sector+at+6);sound_bytes[n]=be32(sector+at+14);}else{sound_lba_ja[n]=be32(sector+at+6);sound_bytes_ja[n]=be32(sector+at+14);}
        }
        if(length==10&&!memcmp(name,"SND",3)&&!memcmp(name+4,".BIN;1",6)&&name[3]>='0'&&name[3]<(u8)('0'+SOUND_SETS)){
            unsigned n=name[3]-'0';sound_lba[n]=be32(sector+at+6);sound_bytes[n]=be32(sector+at+14);if(n+1>sound_sets)sound_sets=(u8)(n+1);
        }
    }
#ifdef PUNISHER_VIDEO
    if(!pack_lba)return 5;
#endif
    return !rom_lba||!code_lba?4:0;
}
#ifdef PUNISHER_SOUND
/* One set of effects into SCSP RAM, as its file has it, through uffer (aligned to 32, a multiple of 2048 bytes). */
static int sound_set_read(unsigned n,u8 *buffer,u32 room)
{
    u32 done,lba,bytes;unsigned ja;
    if(n>=SOUND_SETS||!sound_lba[n])return 0x2a;
    ja=sound_ja&&sound_lba_ja[n];lba=ja?sound_lba_ja[n]:sound_lba[n];bytes=ja?sound_bytes_ja[n]:sound_bytes[n];
    if(!bytes||bytes>PUNISHER_SOUND_RAM_BYTES||(bytes&2047u))return 0x2a;
    for(done=0;done<bytes;){
        u32 count=bytes-done;if(count>room)count=room;
        if(read_bytes(lba+done/2048u,buffer,count))return 0x2b;
        punisher_sound_ram(done,buffer,count);done+=count;
    }
    sound_set_now=(u8)n;sound_set_ja=(u8)ja;punisher_sound_voices((int)ja);return 0;
}
#endif
/* The cartridge is written as 16-bit words through its uncached address. */
static int load_to_cart(u32 lba,u32 offset,u32 bytes)
{
    volatile u16 *destination=(volatile u16 *)(uintptr_t)(0x20000000u|(CART_CODE+offset));
    u32 done,i;
    for(done=0;done<bytes;){
        u32 count=bytes-done;if(count>0x30000u)count=0x30000u;
        count=(count+2047u)&~2047u;
        if(read_bytes(lba+done/2048u,GFX,count))return -1;
        for(i=0;i<count/2;i++)destination[done/2+i]=(u16)be16(GFX+i*2);
        done+=count;boot_diag[5]=0x10000u+done/2048u;
    }
    return 0;
}
#ifdef PUNISHER_MENU
/* Without the 4 MB RAM cartridge, or with one that does not keep what is written (Capcom's own games then say it is
 * not inserted correctly): the warning of Capcom's Saturn games, in the console's language, for ever.
 * NOCART.BIN (build_boot.py --nocart; tools/nocart_screen.py): English, Japanese, Spanish, each "not inserted" and
 * "not inserted correctly"; a picture is 16 colours and 352x240 pixels of four bits, 21 sectors. VDP1 draws it as one
 * sprite (colour table at 0x3FFE0 of its memory, picture at 0x40000), VDP2 shows nothing else. They return only if
 * the disc has no such file. */
#define NOCART_BYTES 43008u
static int cart_ram_bad(void)
{
    unsigned pass;u32 i;
    for(pass=0;pass<2u;pass++){
        u32 x=pass?0xffffffffu:0u;
        for(i=0;i<1024u;i++){u32 a=0x22400000u+(i<<12)+((i*52u)&0xffcu);*(volatile u32 *)(uintptr_t)a=(a^0x5aa5c33cu)^x;*(volatile u8 *)(uintptr_t)((a^0x800u)+(i&3u))=(u8)(i^x);}
        for(i=0;i<1024u;i++){
            u32 a=0x22400000u+(i<<12)+((i*52u)&0xffcu);
            if(*(volatile u32 *)(uintptr_t)a!=((a^0x5aa5c33cu)^x)||*(volatile u8 *)(uintptr_t)((a^0x800u)+(i&3u))!=(u8)(i^x))return 1;
        }
    }
    return 0;
}
static void cart_warning(int bad)
{
    volatile u16 *table=(volatile u16 *)0x25c3ffe0u;volatile u32 *t=(volatile u32 *)0x25c00000u;vdp1_env_t env;unsigned i;
    unsigned picture=(bios_value==5u?2u:bios_value==3u?4u:0u)+(bad?1u:0u);
    if(!nocart_lba||read_bytes(nocart_lba+picture*(NOCART_BYTES/2048u),GFX,NOCART_BYTES))return;
    vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);vdp2_sync();vdp2_sync_wait();
    for(i=0;i<(32u+352u*240u/2u)/2u;i++)table[i]=(u16)((GFX[2u*i]<<8)|GFX[2u*i+1u]);
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_B,VDP2_TVMD_VERT_240);
    vdp1_env_default_init(&env);env.erase_color=RGB1555(1,0,0,0);env.erase_points[1].x=352;env.erase_points[1].y=240;vdp1_env_set(&env);
    for(i=0;i<40u;i++)t[i]=0;
    t[0]=0x0009u<<16;t[5]=(351u<<16)|239u;                              /* system clip */
    t[8]=0x0008u<<16;t[13]=(351u<<16)|239u;                             /* user clip */
    t[16]=0x000au<<16;                                                  /* local coordinates 0,0 */
    t[25]=((u32)0x00c8u<<16)|(0x3ffe0u>>3);                             /* normal sprite, 16 colours by table, colour 0 drawn too */
    t[26]=((0x40000u>>3)<<16)|((352u/8u)<<8)|240u;
    t[32]=0x8000u<<16;                                                  /* end */
    *(volatile u16 *)0x25d00004u=2;                                     /* PTMR: draw at every frame change */
    vdp2_regs_get()->spctl=0x0020;*(volatile u16 *)0x25f800e0u=0x0020;  /* sprite type 0, RGB pixels too */
    for(i=0;i<8u;i++)vdp2_sprite_priority_set(i,7);
    vdp2_tvmd_display_set();
    for(;;){vdp2_sync();vdp2_sync_wait();}
}
#else
#define cart_ram_bad() 0
#define cart_warning(bad) ((void)0)
#endif
/* SAROO (an SD card loader in the cartridge slot) gives its RAM cartridge in SDRAM, which cannot answer in time with the
 * A-bus timing of Sega's documents (ASR0 0x23301FF0, set by dram_cart_init): now and then a read comes late and wrong, and
 * code run from the cartridge breaks (an SH-2 exception at the start, issue #1). SAROO starts every game with ASR0 at
 * 0x38803880 (its firmware, game_load.c) and patches the commercial ones so that they keep it. ASR0 cannot be read back
 * (write-only), so SAROO is known by its own register, which answers "SR" at 0x25807000 (its FPGA, SSMaster.v); then
 * that value is put back after dram_cart_init. Without SAROO the read is answered by the CD block's chip select (no
 * register there) and nothing else changes: Sega's cartridge keeps Sega's timing. */
volatile u32 saroo_found;
/* What CODE.BIN, ROM.BIN and GFX.BIN must give once in memory, written into A.BIN by build_boot.py ("SUM1" in the first
 * word then; a build without it checks nothing). A load that does not give it is read again, up to three times: a sector
 * read wrong or a cartridge write lost (SAROO reads were seen to fail now and then, issue #1). */
volatile u32 load_sums[4]={0x53554d30u,0,0,0};
volatile u32 load_retries;
static u32 sum_words(const volatile u32 *p,u32 bytes,u32 s){u32 n=bytes>>2;while(n--){s=((s<<1)|(s>>31))+*p++;}return s;}
static u32 cart_sum(u32 offset,u32 bytes,u32 s){return sum_words((const volatile u32 *)(uintptr_t)(0x20000000u|(CART_CODE+offset)),(bytes+3u)&~3u,s);}
#define LOAD_CHECK(n,value) (load_sums[0]!=0x53554d31u||(value)==load_sums[n])
/* The fault panel: 53 (S), the PC, interrupts served, the exception (above), and whether the translated code in the
 * cartridge still sums as loaded (0 yes, 1 no, 2 not known). */
static void fault_report(u32 pc,u32 kind)
{
    u32 check=load_sums[0]==0x53554d31u&&code_bytes?(cart_sum(0,code_bytes,0)!=load_sums[1]):2u;
    boot_diag[3]=(u32)(uintptr_t)"SH-2 exception";boot_diag[4]=pc;boot_diag[1]=3;
#ifdef PUNISHER_VIDEO
    if(screen_ready){uint32_t rows[5];rows[0]='S';rows[1]=pc;rows[2]=boot_diag[2];rows[3]=kind;rows[4]=check;punisher_screen_report(rows,5);}
#endif
    for(;;)__asm__ volatile("nop");
}
void fault_c(u32 pc,u32 kind)
{
    if(kind>=16u){*UNCACHED(volatile u32,slave_fault[0])=pc;*UNCACHED(volatile u32,slave_fault[1])=kind;for(;;)__asm__ volatile("nop");}
    fault_report(pc,kind);
}
static int load_all(void)
{
    unsigned i;
    if(*(volatile u16 *)0x25807000u==0x5253u&&*(volatile u16 *)0x25807000u==0x5253u)saroo_found=0x38803880u;
#ifdef PUNISHER_SAROO_TEST
    saroo_found=0x38803880u;            /* tests: the SAROO path in an emulator, which has no SAROO */
#endif
    dram_cart_init();
    if(saroo_found)*(volatile u32 *)0x25fe00b0u=saroo_found;
    if(dram_cart_id_get()!=DRAM_CART_ID_4MIB||dram_cart_size_get()!=0x400000){cart_warning(0);return 0x21;}
    {unsigned tries;int bad=cart_ram_bad();     /* a cartridge just pushed in may need a moment: up to two seconds */
     for(tries=0;bad&&tries<120u;tries++){wait_blanks(1);bad=cart_ram_bad();}
     if(bad){cart_warning(1);return 0x21;}}
    if(region_lba&&!read_bytes(region_lba,sector,2048))memcpy(region_file,sector,sizeof region_file);
    if(code_bytes>CART_ROM_OFFSET||(u32)(uintptr_t)__cart_code_end-CART_CODE>CART_ROM_OFFSET)return 0x22;
    for(i=0;;i++){
        if(load_to_cart(code_lba,0,code_bytes))return 0x23;
#ifdef PUNISHER_RETRY_TEST
        if(!i)((volatile u8 *)0x22400000u)[100]^=1;     /* tests: the first load of the code comes back wrong */
#endif
        if(LOAD_CHECK(1,cart_sum(0,code_bytes,0)))break;
        load_retries++;if(i>=3u)return 0x2d;
    }
    {unsigned tries;for(tries=0;;tries++){u32 s=0;
        for(i=0;i<16;i++)if(read_bytes(rom_lba+i*32,rom_low[i],65536))return 0x24;
        if(load_to_cart(rom_lba+16*32,CART_ROM_OFFSET,8*65536))return 0x25;
        for(i=0;i<16;i++)s=sum_words((const volatile u32 *)rom_low[i],65536,s);
        if(LOAD_CHECK(2,cart_sum(CART_ROM_OFFSET,8*65536,s)))break;
        load_retries++;if(tries>=3u)return 0x2e;
    }}
#ifdef PUNISHER_VIDEO
    /* The packed graphics end where the ROM pages begin. */
    {u32 room=(pack_bytes+2047u)&~2047u,offset=CART_ROM_OFFSET-room;
     if(room>CART_ROM_OFFSET||code_bytes>offset||(u32)(uintptr_t)__cart_code_end-CART_CODE>offset)return 0x26;
     if(code_bytes>CART_SPARE||(u32)(uintptr_t)__cart_code_end-CART_CODE>CART_SPARE||offset<CART_SPARE+0x20000u)return 0x2a;
     for(i=0;;i++){
         if(load_to_cart(pack_lba,offset,pack_bytes))return 0x27;
         if(LOAD_CHECK(3,cart_sum(offset,pack_bytes,0)))break;
         load_retries++;if(i>=3u)return 0x2f;
     }
     {const u8 *pack=(const u8 *)(uintptr_t)(CART_CODE+offset);u32 block=((u32)pack[4]<<24)|((u32)pack[5]<<16)|((u32)pack[6]<<8)|pack[7],blocks=((u32)pack[8]<<24)|((u32)pack[9]<<16)|((u32)pack[10]<<8)|pack[11];
     if(((uintptr_t)pack&3u)||block<256||block>STORE_CACHE_BYTES||blocks>sizeof store_slot)return 0x29;
     store_pack=pack;store_block=block;
     if(punisher_gfx_store_init(&store,pack,store_cache,STORE_CACHE_BYTES/block,store_slot))return 0x28;}}
#endif
#ifdef PUNISHER_SOUND
    {int rc=sound_set_read(0,GFX,sizeof GFX);
     if(rc)return rc;
     if(punisher_sound_start())return 0x2c;}
#endif
    cpu_cache_purge();
    for(i=0;i<256;i++)PAGE[i]=JUNK;
    for(i=0;i<16;i++)PAGE[i]=rom_low[i];
    for(i=16;i<24;i++)PAGE[i]=(u8 *)(uintptr_t)(CART_CODE+CART_ROM_OFFSET+(i-16)*65536u);
    PAGE[0xff]=RAMB;for(i=0;i<3;i++)PAGE[0x90+i]=GFX+i*65536u;
    PAGE[0xf1]=PAGE_F1;OPB=rom_low[0];
    return 0;
}
static void count_vblank(void *work)
{
    (void)work;boot_diag[11]++;
#ifdef PUNISHER_SOUND
    punisher_sound_frame();
#endif
#ifdef PUNISHER_PACED
    if(irq_pending)boot_diag[23]++;
    blank_time=cpu_frt_count_get();
    irq_pending=1;smpc_peripheral_intback_issue();
#endif
}
#ifdef PUNISHER_VIDEO
static void blank_begins(void *work){(void)work;punisher_screen_blank();}
#endif
void user_init(void)
{
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_B,VDP2_TVMD_VERT_224);
    vdp2_tvmd_display_clear();
#ifdef PUNISHER_SOUND
    punisher_sound_park();
#endif
#ifdef PUNISHER_MENU
    bios_language_read();
#endif
#ifdef PUNISHER_PACED
    smpc_peripheral_init();
#endif
#if defined(PUNISHER_PACED)||defined(PUNISHER_SLAVE)
    cpu_frt_init(CPU_FRT_CLOCK_DIV_128);
#endif
    vdp_sync_vblank_out_set(count_vblank,0);
#ifdef PUNISHER_VIDEO
    vdp_sync_vblank_in_set(blank_begins,0);
#endif
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR,fault_m9);
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_ILLEGAL_INSTRUCTION,fault_m4);
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_ILLEGAL_SLOT,fault_m6);
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SLAVE_BASE+CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR,fault_s9);
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SLAVE_BASE+CPU_INTC_INTERRUPT_ILLEGAL_INSTRUCTION,fault_s4);
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SLAVE_BASE+CPU_INTC_INTERRUPT_ILLEGAL_SLOT,fault_s6);
}
/* Everything the game and its kernel keep, as at power on. Also after A+B+C+Start. */
#ifdef PUNISHER_MENU
/* The language set in the console's own menu: the SMPC keeps it in the low four bits of its fourth memory byte
 * (0 English, 1 German, 2 French, 3 Spanish, 4 Italian, 5 Japanese) and gives it with the status (INTBACK, OREG15).
 * Asked once, before the pads are read through the same command. */
static void bios_language_read(void)
{
    volatile u8 *const smpc=(volatile u8 *)0x20100000u;unsigned wait,value;
    bios_language=PUNISHER_LANG_ENGLISH;
    for(wait=0;(smpc[0x63]&1u)&&wait<400000u;wait++){}
    if(smpc[0x63]&1u)return;
    smpc[0x63]=1;smpc[0x01]=0x01;smpc[0x03]=0x00;smpc[0x05]=0xf0;smpc[0x1f]=0x10;
    for(wait=0;(smpc[0x63]&1u)&&wait<400000u;wait++){}
    if(smpc[0x63]&1u)return;
    value=smpc[0x21+15*2]&15u;bios_value=(u8)value;
    if(value==3u){bios_language=PUNISHER_LANG_SPANISH;bios_region=8;}else if(value==5u){bios_language=PUNISHER_LANG_JAPANESE;bios_region=0;}else if(value==0u)bios_region=1;
}
#endif
static void game_begin(void)
{
#ifdef PUNISHER_SLAVE
    while(slave_busy){}
#endif
#ifdef PUNISHER_MENU
    scores_capture();
#endif
    memset(RAMB,0,sizeof RAMB);memset(GFX,0,sizeof GFX);memset(JUNK,0,0x10000);memset(PAGE_F1,0,0x10000);memset(&cpu_state,0,sizeof cpu_state);
    punisher_board_init(&board,PAGE_F1,0);
    memset(k_pc,0,sizeof k_pc);memset(k_usp,0,sizeof k_usp);memset(k_start,0,sizeof k_start);memset(k_live,0,sizeof k_live);memset(k_dead,0,sizeof k_dead);
    k_in_irq=0;kz=0;usp=ssp=0;cur_slot=-1;kernel_started=0;irq_pending=0;
#ifdef PUNISHER_PACED
    paused=0;start_held=3;              /* a Start still held from the reset does not count */
    {   /* The settings the game would save in its EEPROM (its defaults, ROM ada72), with sound in the
         * demonstration: the arcade's default is without. */
        static uint8_t saved[128];
        memcpy(saved,PAGE[0x0a]+0xda72u,128);saved[15]=1;
#ifdef PUNISHER_MENU
        if(!settings_known){     /* power on: the defaults, or what SYSTEM MEMORY holds */
            settings_known=1;punisher_settings_default(&settings);settings.language=bios_language;settings.voices=bios_language==PUNISHER_LANG_JAPANESE;   /* the console's own language, unless SYSTEM MEMORY holds settings */
            {unsigned k;for(k=0;k<punisher_region_count(region_file);k++)if(punisher_region_id(region_file,k)==bios_region)settings.region=bios_region;}   /* and its region, if the disc has it */
            {PunisherSettings kept=settings;if(memory_load(&kept)==1u)settings=kept;}
        }
#ifdef PUNISHER_SOUND
        sound_ja=settings.voices;     /* VOICES: the Japanese version has its own */
        if(sound_set_ja!=(u8)(sound_ja&&sound_lba_ja[sound_set_now]))sound_set_change(sound_set_now);
#endif
        punisher_lang_apply(PAGE[0x0a]-0xa0000u,settings.language,1);punisher_region_apply(PAGE[0x0a]-0xa0000u,region_file,settings.region);   /* REGION: what else that region's program has different, and its region byte */
        saved[3]=PAGE[0x0a][0xda75u];   /* LANGUAGE: the program in memory asks for the texts of that language (punisher_lang.h) */
        coins_booted=(u8)COINS(settings);saved[12]=coins_booted?0:9;        /* COIN: 1 coin 1 credit, or FREE PLAY (the list at ROM 74c0) */
        saved[17]=settings.difficulty;saved[18]=settings.lives;saved[19]=settings.extend;saved[20]=settings.player_select;   /* checked on the PC: RAM FF5B44, FF5B43, FF5B53, FF5B58 follow */
#endif
        punisher_board_init(&board,PAGE_F1,saved);
    }
#ifdef PUNISHER_SOUND
    punisher_sound_pause(0);punisher_sound_quiet();
#endif
#endif
    boot_diag[1]=2;
}
static void game_entry(void *argument)
{
    (void)argument;
    cpu.a[7]=rom32(0);SR=0x2700;
    f_dispatch(rom32(4));
    boot_fail("reset code returned",0);
}
static void game_returned(void){boot_fail("reset code returned",0);}
int main(void)
{
    int error;
    R=&cpu_state;boot_diag[6]=TASK_STACK;boot_diag[1]=1;
    vdp2_sync();vdp2_sync_wait();
#ifdef PUNISHER_VIDEO
    punisher_screen_init();
#ifdef PUNISHER_LOADING
    punisher_screen_loading(punisher_loading_cells,PUNISHER_LOADING_COLUMNS,punisher_loading_colours,0);
#endif
#endif
    cd_block_init();
    error=find_files();
    if(!error)error=load_all();
    if(error){boot_diag[5]=(u32)error;boot_fail("load",(u32)error);}
#ifdef PUNISHER_RETRY_TEST
    if(load_retries!=1u||load_sums[0]!=0x53554d31u){boot_diag[5]=0x7e57;boot_fail("retry test",load_retries);}
#endif
#ifdef PUNISHER_VIDEO
    if(punisher_video_init(&video,punisher_screen_vram2(),punisher_screen_cram(),punisher_screen_textures(),
        punisher_screen_cluts(),PUNISHER_SCREEN_SPRITE_TILES,graphics,0))boot_fail("video init",0);
#ifdef PUNISHER_PACED
    /* punisher_video_hide is left unset: hiding the picture while the plan refills its stores showed as black
     * flashes in busy moments on the console (ISO 94-97). */
#endif
    boot_diag[12]=~0u;screen_ready=1;
#ifdef PUNISHER_SLAVE
    cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_POLLING);cpu_dual_slave_set(slave_job);cpu_dual_master_set(slave_done);
#endif
#endif
#ifdef PUNISHER_BENCH
    /* What the same loop costs with its code or its data in the cartridge
     * (emulators and the console charge the cartridge bus differently).
     * Times in timer counts, reported in the stop value: RAM/RAM, code in
     * cartridge, data in cartridge; boot_diag[26..28]. */
    {static volatile u32 ram_data[64];u8 *copy=(u8 *)(((uintptr_t)__cart_code_end+3u)&~3u);
     volatile u16 *to=(volatile u16 *)(0x20000000u|(uintptr_t)copy);const u16 *from=(const u16 *)(uintptr_t)bench;
     u32 (*moved)(const volatile u32 *,u32)=(u32 (*)(const volatile u32 *,u32))(uintptr_t)copy;unsigned k;u16 t;
     for(k=0;k<128;k++)to[k]=from[k];
     cpu_cache_purge();
     t=cpu_frt_count_get();bench(ram_data,50000);boot_diag[26]=(u16)(cpu_frt_count_get()-t);
     t=cpu_frt_count_get();moved(ram_data,50000);boot_diag[27]=(u16)(cpu_frt_count_get()-t);
     t=cpu_frt_count_get();bench((const volatile u32 *)(uintptr_t)(CART_CODE+CART_ROM_OFFSET),50000);boot_diag[28]=(u16)(cpu_frt_count_get()-t);
     if(boot_diag[26])boot_fail("bench",(boot_diag[26]<<20)|(boot_diag[27]<<10)|boot_diag[28]);}
#endif
    boot_diag[11]=0;boot_diag[22]=boot_diag[23]=0;
#ifdef PUNISHER_PACED
    /* The game runs in its own context so that a reset can drop it whole and begin again:
     * its stack is the master's, below this function's frame. */
    for(;;){
        volatile u32 here=0;uintptr_t top=((uintptr_t)&here-0x400u)&~(uintptr_t)7;
        game_begin();
        if(punisher_coroutine_init(&game_co,(void *)(top-0x7000u),0x7000u,game_entry,0,game_returned))boot_fail("game context",0);
        game_co.r[6]=(u32)(uintptr_t)R;
        punisher_coroutine_switch(&main_co,&game_co);
    }
#else
    game_begin();game_entry(0);
#endif
}

#ifdef PUNISHER_INTERP_NOTE
/* Measuring: instructions the interpreter ran, by entry address (read from the emulator). */
volatile u32 interp_table[128][2];
void punisher_interp_note(u32 at)
{
    u32 block=at+1u,h=(block*2654435761u)>>25,n;   /* the entry address itself */
    for(n=0;n<128u;n++,h=(h+1u)&127u){
        if(interp_table[h][0]==block){interp_table[h][1]++;return;}
        if(!interp_table[h][0]){interp_table[h][0]=block;interp_table[h][1]=1;return;}
    }
}
#endif