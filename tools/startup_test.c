#ifdef PUNISHER_SEQUENCE
#define WALK_LIMIT 420
#define WALK_PAUSES 422
#define TEST_ROM __attribute__((section(".test_rom")))
#else
#define WALK_LIMIT 52
#define WALK_PAUSES 52
#define TEST_ROM
#endif
/* Bounded real startup integration, private test payload, not a game boot. */
#include "punisher_task_call.h"
#ifdef PUNISHER_SETTINGS_STARTUP
#include "punisher_eeprom.h"
PunisherEeprom startup_eeprom;
uint8_t startup_eeprom_seed[128];
PunisherCpuState startup_after_input_cpu;
volatile uint32_t startup_sound_value,startup_sound_writes;
#ifdef PUNISHER_BOOTSTRAP
uint8_t startup_graphics_descriptor[10];
#ifdef PUNISHER_PRESENTATION
uint8_t startup_palette_reload[1024],startup_input_saved_palette[1024];
volatile uint32_t startup_presentation_waits;
#ifdef PUNISHER_HANDOFF
#ifdef PUNISHER_SCENE
#ifdef PUNISHER_INDEXED
#ifdef PUNISHER_RECORDS
#define HANDOFF_WAITS 9
uint8_t startup_record_tables[1024];
#ifdef PUNISHER_ROLL
PunisherCpuState startup_roll_cpu;
volatile uint32_t startup_roll_done,startup_roll_ticks;
#ifdef PUNISHER_PANELS
PunisherCpuState startup_panels_cpu,startup_panels_pauses[12];
volatile uint32_t startup_panels_done,startup_panels_wait_count,startup_panels_begin_ticks;
extern void punisher_panels_body(void);
#ifdef PUNISHER_WORLD
uint8_t startup_world_patches[WORLD_PATCH_BYTES],startup_world_shadow[WORLD_SHADOW_BYTES];
PunisherCpuState startup_world_entry_cpu,startup_world_header_cpu,startup_world_cpu,startup_world_pauses[3];
volatile uint32_t startup_world_done,startup_world_wait_count,startup_world_begin_ticks,startup_world_layout_started;
extern void punisher_world_header(void),punisher_world_layout(void);
#ifdef PUNISHER_MOTION
PunisherCpuState startup_motion_cpu,startup_motion_pauses[256];
uint8_t startup_motion_sound_table[3];
volatile uint32_t startup_motion_done,startup_motion_wait_count,startup_motion_begin_ticks;
extern void punisher_world_motion(void);
#ifdef PUNISHER_FINALE
PunisherCpuState startup_finale_cpu,startup_finale_pauses[600];
uint8_t startup_finale_sound_table[11];
volatile uint32_t startup_finale_done,startup_finale_wait_count,startup_finale_begin_ticks;
extern void punisher_world_finale(void);
#ifdef PUNISHER_SHARED
PunisherCpuState startup_shared_cpu,startup_shared_pauses[23];
volatile uint32_t startup_shared_done,startup_shared_wait_count,startup_shared_begin_ticks;
extern void punisher_world_shared(void);
#ifdef PUNISHER_INTERLUDE
PunisherCpuState startup_interlude_cpu,startup_interlude_entry_cpu,startup_interlude_pauses[43];
volatile uint32_t startup_interlude_done,startup_interlude_wait_count,startup_interlude_begin_ticks;
extern void punisher_interlude_body(void);
#ifdef PUNISHER_DEMO
PunisherCpuState startup_demo_cpu,startup_demo_entry_cpu,startup_demo_pauses[2];
volatile uint32_t startup_demo_done,startup_demo_wait_count,startup_demo_begin_ticks;
extern void punisher_demo_body(void);
#ifdef PUNISHER_ACTOR
PunisherCpuState startup_actor_cpu,startup_actor_entry_cpu;
uint8_t startup_actor_rom2[65536] TEST_ROM;
uint8_t startup_actor_rom10[65536] TEST_ROM;
volatile uint32_t startup_actor_done;
extern void punisher_actor_body(void);
#ifdef PUNISHER_LISTS
PunisherCpuState startup_lists_cpu,startup_lists_entry_cpu;
volatile uint32_t startup_lists_done;
extern void punisher_lists_body(void);
#ifdef PUNISHER_RENDER
PunisherCpuState startup_render_cpu,startup_render_entry_cpu,startup_render_pause_cpu;
uint8_t startup_render_rom1[65536] TEST_ROM;
#ifdef PUNISHER_SEQUENCE
uint8_t startup_sequence_rom11[65536] TEST_ROM;
#endif
volatile uint32_t startup_render_done,startup_render_started,startup_render_wait_count,startup_render_begin_ticks,startup_render_budget_used,startup_render_bytes;
extern void punisher_render_body(void);
#ifdef PUNISHER_WALK
PunisherCpuState startup_walk_cpu,startup_walk_pauses[WALK_PAUSES];
volatile uint32_t startup_walk_done,startup_walk_entries,startup_walk_visible,startup_walk_pieces;
uint32_t startup_walk_bytes[WALK_LIMIT],startup_walk_x[WALK_LIMIT],startup_walk_animation[WALK_LIMIT];
#endif
#endif
#endif
#endif
#endif
#endif
static const unsigned shared_delays[]={1,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,4,4,4,180,17,1,10};
#endif
#endif
static const unsigned motion_delays[]={2,120,240,17,10,2,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,120,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,120,1,2,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,1,2,60,1,2,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,1,2,20,1};
#endif
static int install_world_patches(void);
#endif
#endif
#endif
#else
#define HANDOFF_WAITS 8
#endif
uint8_t startup_state_table[12];
PunisherCpuState startup_state_boundary_cpu;
volatile uint32_t startup_state_boundary,startup_dispatch_target;
extern void f_126a4(void),f_300(void),f_320(void),f_324(void),f_328(void),f_32c(void),f_330(void),f_334(void);
#else
#define HANDOFF_WAITS 7
#endif
uint8_t startup_scene_indices[256],startup_scene_tiles[2048];
#else
#define HANDOFF_WAITS 4
#endif
PunisherCpuState startup_handoff_entries[3],startup_handoff_waits[HANDOFF_WAITS];
uint8_t startup_coin_tables[9];
volatile uint32_t startup_handoff_wait_count,startup_main_terminated;
extern void f_827c(void),f_9bd60(void),f_9cac0(void);
#endif
#endif
#endif
#endif
#ifdef PUNISHER_INPUT_STARTUP
#include "punisher_inputs.h"
PunisherInputs startup_inputs;
PunisherCpuState startup_input_cpu;
extern void punisher_c3a_body(void);
static void capture_input(void);
#endif
#ifdef PUNISHER_DECIMAL_STARTUP
#include "punisher_decimal.h"
PunisherCpuState startup_decimal_input_cpu;
static void capture(unsigned index);
extern void punisher_6936_body(void);
uint32_t f_sbcd(uint32_t d,uint32_t s,int *x){return punisher_sbcd(d,s,x);}
uint32_t f_abcd(uint32_t d,uint32_t s,int *x){return punisher_abcd(d,s,x);}
#endif
#ifdef PUNISHER_VIDEO_STARTUP
#include "cpsdash_video_ram.h"
CpsDashVideoRam startup_video;
uint8_t startup_rom10[65536];
static unsigned main_waits;
#endif
#ifdef PUNISHER_PALETTE_STARTUP
uint8_t startup_rom0[65536],startup_romf[65536];
PunisherCpuState startup_palette_cpu;
volatile uint32_t startup_palette_boundary;
#define STARTUP_FRAME_COUNT 6
#else
#define STARTUP_FRAME_COUNT 5
#endif
register PunisherCpuState *R __asm__("r14");
PunisherCpuState startup_cpu,startup_entries[4],startup_boundary_cpu;
uint8_t RAMB[65536],ROMB[1],*OPB,*PAGE[256];
uint8_t startup_frames[STARTUP_FRAME_COUNT][65536] __attribute__((section(".test_snapshots")));
uint32_t punisher_lift_return_pc;
volatile uint32_t startup_fault,startup_result,startup_boundary,startup_finish_slot;
static PunisherCoroutine scheduler,workers[16];
static uint8_t stacks[16][2048] __attribute__((aligned(8)));
static unsigned current;
extern void f_6770(void),f_aed66(void),f_ada34(void),f_9ca42(void),f_160(void);
#ifdef PUNISHER_INPUT_STARTUP
uint32_t IOR8(uint32_t a){uint8_t v=0;if(punisher_inputs_read8(&startup_inputs,a,&v))startup_fault=a;return v;}
uint32_t IOR16(uint32_t a){uint16_t v=0;
#ifdef PUNISHER_SETTINGS_STARTUP
if(a==0xf1c006)return punisher_eeprom_read(&startup_eeprom);
#endif
if(punisher_inputs_read16(&startup_inputs,a,&v))startup_fault=a;return v;}
void f_c3a(void){capture_input();punisher_c3a_body();
#ifdef PUNISHER_SETTINGS_STARTUP
unsigned i;startup_after_input_cpu=*R;
/* Private fixture buffers are reused only after their last ROM read. */
#ifndef PUNISHER_BOOTSTRAP
for(i=0;i<65536;i++)startup_rom0[i]=RAMB[i];
#else
for(i=0;i<10;i++)startup_rom10[0xdb5eu+i]=startup_graphics_descriptor[i];
#endif
for(i=0;i<128;i++)startup_rom10[0xda72+i]=startup_eeprom_seed[i];
PAGE[0x0a]=startup_rom10;
#ifdef PUNISHER_HANDOFF
for(i=0;i<6;i++)startup_rom10[0xbdb6u+i]=startup_coin_tables[i];
for(i=0;i<3;i++)startup_rom10[0xbe10u+i]=startup_coin_tables[6+i];
PAGE[9]=startup_rom10;
#endif
#ifdef PUNISHER_PRESENTATION
for(i=0;i<1024;i++){
    startup_input_saved_palette[i]=startup_romf[0xef8au+i];
    startup_romf[0xef8au+i]=startup_palette_reload[i];
}
#endif
#endif
}
#else
uint32_t IOR8(uint32_t a){startup_fault=a?a:1;return 0;}
uint32_t IOR16(uint32_t a){return IOR8(a);}
#endif
uint32_t IOR32(uint32_t a){return IOR8(a);}
void IOW8(uint32_t a,uint32_t v){
#ifdef PUNISHER_SETTINGS_STARTUP
if(a==0xf19ffd){startup_sound_value=v&255;startup_sound_writes++;return;}
#endif
(void)v;startup_fault=a?a:1;}
void IOW16(uint32_t a,uint32_t v){
#ifdef PUNISHER_SETTINGS_STARTUP
if(a==0xf1c006){punisher_eeprom_write(&startup_eeprom,(uint16_t)v);return;}
#endif
IOW8(a,v);}
void IOW32(uint32_t a,uint32_t v){IOW8(a,v);}
void f_badjump(uint32_t a){startup_fault=a?a:1;}
void f_unhandled(uint32_t a){startup_fault=a?a:1;}
void f_dispatch(uint32_t pc){
#ifdef PUNISHER_INDEXED
startup_dispatch_target=pc;
#ifdef PUNISHER_RENDER
if(pc==0x152c0){extern void f_152c0(void);f_152c0();return;}
#endif
#ifdef PUNISHER_ACTOR
if(pc==0x24c0c){extern void f_24c0c(void);f_24c0c();return;}
if(pc==0x24c2e){extern void f_24c2e(void);f_24c2e();return;}
#ifdef PUNISHER_WALK
if(pc==0x24c72){extern void f_24c72(void);f_24c72();return;}
#ifdef PUNISHER_SEQUENCE
switch(pc){case 0x24c96:{extern void f_24c96(void);f_24c96();return;}case 0x24ca8:{extern void f_24ca8(void);f_24ca8();return;}case 0x24cbc:{extern void f_24cbc(void);f_24cbc();return;}case 0x24cd0:{extern void f_24cd0(void);f_24cd0();return;}case 0x24ce4:{extern void f_24ce4(void);f_24ce4();return;}case 0x24cf6:{extern void f_24cf6(void);f_24cf6();return;}case 0x24cf8:{extern void f_24cf8(void);f_24cf8();return;}case 0x15206:{extern void f_15206(void);f_15206();return;}case 0x1563e:{extern void f_1563e(void);f_1563e();return;}}
#endif
#endif
#endif
switch(pc){case 0x320:f_320();return;case 0x324:f_324();return;case 0x328:f_328();return;case 0x32c:f_32c();return;case 0x330:f_330();return;case 0x334:f_334();return;case 0x126a4:f_126a4();return;
case 0x126dc:case 0x12712:case 0x12720:case 0x12766:case 0x1277e:{extern void f_126dc(void),f_12712(void),f_12720(void),f_12766(void),f_1277e(void);if(pc==0x126dc)f_126dc();else if(pc==0x12712)f_12712();else if(pc==0x12720)f_12720();else if(pc==0x12766)f_12766();else f_1277e();return;}}
#endif
if(pc==0x160)f_160();else f_badjump(pc);}
#ifdef PUNISHER_VIDEO_STARTUP
#ifdef PUNISHER_PALETTE_STARTUP
#ifdef PUNISHER_DECIMAL_STARTUP
#ifdef PUNISHER_INPUT_STARTUP
#ifdef PUNISHER_SETTINGS_STARTUP
uint32_t f_roxl(uint32_t v,int n,int width,int *x){uint32_t b,mask;int right=width<0;if(right)width=-width;mask=width==32?~0u:(1u<<width)-1;v&=mask;while(n-->0){if(right){b=v&1;v=(v>>1)|((uint32_t)(*x!=0)<<(width-1));}else{b=(v>>(width-1))&1;v=((v<<1)|(uint32_t)(*x!=0))&mask;}*x=(int)b;}return v;}
void f_a92(void){unsigned p=R->a[7]&65535;punisher_lift_return_pc=((uint32_t)RAMB[p]<<24)|((uint32_t)RAMB[(p+1)&65535]<<16)|((uint32_t)RAMB[(p+2)&65535]<<8)|RAMB[(p+3)&65535];R->a[7]+=4;}
#ifdef PUNISHER_BOOTSTRAP
#ifdef PUNISHER_PRESENTATION
#ifdef PUNISHER_HANDOFF
void f_9e0(void){startup_palette_boundary++;startup_palette_cpu=*R;startup_main_terminated++;if(current!=1||punisher_task_cancel(RAMB,current))startup_fault=0x9e0;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}

#ifdef PUNISHER_SCENE
#ifdef PUNISHER_ROLL
#ifdef PUNISHER_PANELS
void f_8464(void){startup_roll_cpu=*R;startup_roll_done++;startup_panels_begin_ticks=startup_roll_ticks;punisher_panels_body();}
#ifdef PUNISHER_WORLD
void f_8666(void){startup_panels_cpu=*R;startup_panels_done++;startup_world_begin_ticks=startup_roll_ticks;startup_world_header_cpu=*R;punisher_world_header();}
void f_96aa(void){startup_world_entry_cpu=*R;startup_world_layout_started++;if(install_world_patches()){startup_fault=0x96aa;return;}punisher_world_layout();}
void f_86b6(void){startup_fault=0x86b6;}
#ifdef PUNISHER_SHARED
#ifndef PUNISHER_INTERLUDE
void f_82ec(void){startup_shared_cpu=*R;startup_shared_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#else
void f_a0d4(void){startup_shared_cpu=*R;startup_shared_done++;startup_interlude_entry_cpu=*R;startup_interlude_begin_ticks=startup_roll_ticks;punisher_interlude_body();}
#ifdef PUNISHER_DEMO
void f_a4e4(void){startup_interlude_cpu=*R;startup_interlude_done++;startup_demo_entry_cpu=*R;startup_demo_begin_ticks=startup_roll_ticks;punisher_demo_body();}
#ifdef PUNISHER_ACTOR
void f_24bfc(void){
#ifdef PUNISHER_WALK
++startup_walk_entries;
#ifndef PUNISHER_SEQUENCE
if(startup_walk_entries==53){startup_walk_cpu=*R;startup_walk_done=1;startup_render_done=1;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
if(startup_walk_entries>WALK_LIMIT){startup_fault=0x24bfc;return;}
#endif
if(!startup_demo_done){startup_demo_cpu=*R;startup_demo_done++;startup_actor_entry_cpu=*R;}PAGE[2]=startup_actor_rom2;PAGE[0x10]=startup_actor_rom10;if(RAMB[0x8e6a]){startup_fault=0x24bfc;return;}punisher_actor_body();}
#ifdef PUNISHER_LISTS
void f_8fbfe(void){if(!startup_actor_done){startup_actor_cpu=*R;startup_actor_done++;startup_lists_entry_cpu=*R;}punisher_lists_body();}
#ifdef PUNISHER_RENDER
void f_14c2e(void){uint32_t base=(((unsigned)RAMB[0x5b88]<<8)|RAMB[0x5b89])==0x9000?0x904000u:0x900000u;if(!startup_lists_done){startup_lists_cpu=*R;startup_lists_done++;startup_render_entry_cpu=*R;startup_render_begin_ticks=startup_roll_ticks;}startup_render_started++;PAGE[1]=startup_render_rom1;
#ifdef PUNISHER_SEQUENCE
PAGE[0x11]=startup_sequence_rom11;
#endif
RAMB[0x5b49]=0xff;punisher_render_body();startup_render_budget_used=256-(((unsigned)RAMB[0x5b7e]<<8)|RAMB[0x5b7f]);startup_render_bytes=R->a[4]-base;if(startup_render_started==1&&(startup_render_budget_used!=22||startup_render_bytes!=8))startup_fault=0x14c2e;
#ifdef PUNISHER_WALK
{unsigned i=startup_render_started-1;if(i>=WALK_LIMIT||startup_render_bytes<8||startup_render_bytes>2056||((startup_render_bytes-8)&7)||((startup_render_bytes-8)/8)>startup_render_budget_used){startup_fault=0x14c2e;return;}startup_walk_bytes[i]=startup_render_bytes;startup_walk_x[i]=((unsigned)RAMB[0x8e88]<<8)|RAMB[0x8e89];startup_walk_animation[i]=((uint32_t)RAMB[0x8e7a]<<24)|((uint32_t)RAMB[0x8e7b]<<16)|((uint32_t)RAMB[0x8e7c]<<8)|RAMB[0x8e7d];if(startup_render_bytes>8)startup_walk_visible++;startup_walk_pieces+=(startup_render_bytes-8)/8;}
#endif
}
#ifdef PUNISHER_WALK
#ifndef PUNISHER_SEQUENCE
void f_a754(void){startup_fault=0xa754;}
#endif
#else
void f_a750(void){startup_render_cpu=*R;startup_render_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
void f_15e20(void){startup_fault=0x15e20;}
void f_159a0(void){startup_fault=0x159a0;}
void f_5a1c(void){startup_fault=0x5a1c;}
#else
void f_a73c(void){startup_lists_cpu=*R;startup_lists_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#else
void f_a736(void){startup_actor_cpu=*R;startup_actor_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#else
void f_a72c(void){startup_demo_cpu=*R;startup_demo_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#ifdef PUNISHER_SEQUENCE
void f_82f4(void){startup_walk_cpu=*R;startup_walk_done=1;startup_render_done=1;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#else
void f_82f4(void){startup_fault=0x82f4;}
#endif
#else
void f_82f0(void){startup_interlude_cpu=*R;startup_interlude_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
void f_9f2(void){if(punisher_task_cancel_call(RAMB,R,&punisher_lift_return_pc))startup_fault=0x9f2;}
#endif
#else
void f_82ec(void){startup_fault=0x82ec;}
#endif
#ifdef PUNISHER_MOTION
void f_9966(void){unsigned i;startup_world_cpu=*R;startup_world_done++;startup_motion_begin_ticks=startup_roll_ticks;for(i=0;i<3;i++)startup_rom10[0xdcdeu+i]=startup_motion_sound_table[i];punisher_world_motion();}
#ifdef PUNISHER_FINALE
void f_9c9c(void){unsigned i;startup_motion_cpu=*R;startup_motion_done++;startup_finale_begin_ticks=startup_roll_ticks;for(i=0;i<11;i++)startup_rom10[0xdcdeu+i]=startup_finale_sound_table[i];punisher_world_finale();}
#ifdef PUNISHER_SHARED
void f_9140(void){startup_finale_cpu=*R;startup_finale_done++;startup_shared_begin_ticks=startup_roll_ticks;punisher_world_shared();}
#else
void f_9140(void){startup_finale_cpu=*R;startup_finale_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#else
void f_9c9c(void){startup_motion_cpu=*R;startup_motion_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#else
void f_9966(void){startup_world_cpu=*R;startup_world_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#else
void f_82e8(void){startup_panels_cpu=*R;startup_panels_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#else
void f_82e4(void){startup_roll_cpu=*R;startup_roll_done++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#else
void f_82e4(void){startup_fault=0x82e4;}
#endif
#ifdef PUNISHER_INDEXED
#ifndef PUNISHER_ROLL
void f_a2da(void){startup_fault=0xa2da;}
#endif
#ifdef PUNISHER_RECORDS
#ifndef PUNISHER_ROLL
void f_12712(void){startup_state_boundary_cpu=*R;startup_state_boundary++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
#endif
#else
void f_126dc(void){startup_state_boundary_cpu=*R;startup_state_boundary++;punisher_coroutine_switch(&workers[current],&scheduler);for(;;){}}
void f_12712(void){startup_fault=0x12712;}
#endif
#ifndef PUNISHER_ROLL
void f_12720(void){startup_fault=0x12720;}void f_12766(void){startup_fault=0x12766;}void f_1277e(void){startup_fault=0x1277e;}
#endif
#ifndef PUNISHER_RECORDS
void f_1287e(void){startup_fault=0x1287e;}void f_128e6(void){startup_fault=0x128e6;}
#endif
#else
void f_a2ce(void){startup_fault=0xa2ce;}
#endif
#else
void f_82e0(void){startup_fault=0x82e0;}
#endif
void f_9cad0(void){startup_fault=0x9cad0;}
void f_5524(void){startup_fault=0x5524;}
void f_8330(void){startup_fault=0x8330;}
#else
void f_6910(void){startup_palette_boundary++;startup_palette_cpu=*R;}
#endif
#else
void f_6856(void){startup_palette_boundary++;startup_palette_cpu=*R;}
#endif
#else
void f_6848(void){startup_palette_boundary++;startup_palette_cpu=*R;}
#endif
#else
void f_683a(void){startup_palette_boundary++;startup_palette_cpu=*R;}
#endif
#else
void f_6836(void){startup_palette_boundary++;startup_palette_cpu=*R;}
#endif
void f_6936(void){startup_decimal_input_cpu=*R;capture(5);punisher_6936_body();}
#else
void f_6832(void){startup_palette_boundary++;startup_palette_cpu=*R;}
#endif
#else
void f_682c(void){startup_fault=0x682c;}
#endif
#else
void f_67d8(void){startup_boundary++;startup_boundary_cpu=*R;}
#endif
void f_aed90(void){startup_fault=0xaed90;}
void f_ada70(void){startup_fault=0xada70;}
void f_9ca4c(void){startup_fault=0x9ca4c;}
void f_9c4(void)
{
    if(punisher_task_create_call(RAMB,R,&punisher_lift_return_pc))startup_fault=0x9c4;
}
static void wait_call(unsigned kind)
{
    uint32_t pc;uint16_t sr=punisher_cpu_ccr(R);
#ifdef PUNISHER_RENDER
    if(current==3&&startup_render_started){
#ifdef PUNISHER_WALK
if(startup_render_wait_count>=WALK_PAUSES||(R->d[0]&65535)!=(startup_render_wait_count<420?1:startup_render_wait_count==420?17:30)){startup_fault=0x14c2e;return;}startup_walk_pauses[startup_render_wait_count]=*R;
#else
if(startup_render_wait_count||(R->d[0]&65535)!=1){startup_fault=0x14c2e;return;}
#endif
if(!startup_render_wait_count)startup_render_pause_cpu=*R;startup_render_wait_count++;}
#endif
#ifdef PUNISHER_PANELS
    if(current==3&&startup_roll_done&&!startup_panels_done){
        const unsigned delays[12]={1,60,1,120,17,20,10,2,180,17,10,10};
        unsigned i=startup_panels_wait_count;
        if(i>=12||(R->d[0]&65535)!=delays[i]){startup_fault=0x8464;return;}
        startup_panels_pauses[i]=*R;startup_panels_wait_count++;
    }
#ifdef PUNISHER_WORLD
    if(current==3&&startup_panels_done&&!startup_world_done){
        const unsigned delays[3]={1,60,1};unsigned i=startup_world_wait_count;
        if(i>=3||(R->d[0]&65535)!=delays[i]){startup_fault=0x8666;return;}
        startup_world_pauses[i]=*R;startup_world_wait_count++;
    }
#ifdef PUNISHER_MOTION
    if(current==3&&startup_world_done&&!startup_motion_done){
        unsigned i=startup_motion_wait_count;
        if(i>=sizeof(motion_delays)/sizeof(motion_delays[0])||(R->d[0]&65535)!=motion_delays[i]){startup_fault=0x9966;return;}
        startup_motion_pauses[i]=*R;startup_motion_wait_count++;
    }
#ifdef PUNISHER_FINALE
    if(current==3&&startup_motion_done&&!startup_finale_done){unsigned i=startup_finale_wait_count;if(i>=600){startup_fault=0x9c9c;return;}startup_finale_pauses[i]=*R;startup_finale_wait_count++;}
#ifdef PUNISHER_SHARED
    if(current==3&&startup_finale_done&&!startup_shared_done){unsigned i=startup_shared_wait_count;if(i>=23||(R->d[0]&65535)!=shared_delays[i]){startup_fault=0x9140;return;}startup_shared_pauses[i]=*R;startup_shared_wait_count++;}
#ifdef PUNISHER_INTERLUDE
    if(current==3&&startup_shared_done&&!startup_interlude_done){unsigned i=startup_interlude_wait_count,delay=i<40?30:i==40?1:i==41?17:30;if(i>=43||(R->d[0]&65535)!=delay){startup_fault=0xa0d4;return;}startup_interlude_pauses[i]=*R;startup_interlude_wait_count++;}
#ifdef PUNISHER_DEMO
    if(current==3&&startup_interlude_done&&!startup_demo_done){unsigned i=startup_demo_wait_count;if(i>=2||(R->d[0]&65535)!=(i?2:10)){startup_fault=0xa4e4;return;}startup_demo_pauses[i]=*R;startup_demo_wait_count++;}
#endif
#endif
#endif
#endif
#endif
#endif
#endif
#ifdef PUNISHER_HANDOFF
    if(current==3||current==5||current==13){
#ifdef PUNISHER_ROLL
        if(startup_handoff_wait_count<HANDOFF_WAITS)startup_handoff_waits[startup_handoff_wait_count]=*R;
        startup_handoff_wait_count++;
#else
        if(startup_handoff_wait_count>=HANDOFF_WAITS){startup_fault=0x198;return;}startup_handoff_waits[startup_handoff_wait_count++]=*R;
#endif
    }
#endif
#ifdef PUNISHER_VIDEO_STARTUP
    if(current==1 && ++main_waits==2){startup_boundary++;startup_boundary_cpu=*R;}
#endif
    if(punisher_task_call_save(RAMB,current,R,sr,kind)){startup_fault=1;return;}
    punisher_coroutine_switch(&workers[current],&scheduler);
    if(punisher_task_call_restore(RAMB,current,R,&pc,&sr)){startup_fault=2;return;}
    punisher_lift_return_pc=pc;
}
void f_a06(void){wait_call(PUNISHER_CALL_SLEEP);}
void f_a3c(void){wait_call(PUNISHER_CALL_YIELD);}
static void entry(void *arg)
{
    unsigned slot=(unsigned)(uintptr_t)arg;
#ifdef PUNISHER_HANDOFF
    if(slot==3){f_827c();return;}if(slot==5){f_9bd60();return;}if(slot==13){f_9cac0();return;}
#endif
    if(slot==1)f_6770();else if(slot==12)f_aed66();
    else if(slot==14)f_ada34();else if(slot==15)f_9ca42();else startup_fault=3;
}
static void done(void)
{
    if(current!=1 || startup_boundary!=1){startup_finish_slot=current;if(!startup_fault)startup_fault=4;}
    punisher_coroutine_switch(&workers[current],&scheduler);
    for(;;){}
}
static int dispatch(unsigned slot)
{
    current=slot;
    return punisher_task_dispatch_cpu(RAMB,slot,R);
}
static void capture(unsigned index)
{
    unsigned i;for(i=0;i<65536;i++)startup_frames[index][i]=RAMB[i];
}
#ifdef PUNISHER_INPUT_STARTUP
static void capture_input(void)
{
    unsigned i;startup_input_cpu=*R;
    /* Test-only reuse after the last palette read; not a game ROM cache. */
    for(i=0;i<65536;i++)startup_romf[i]=RAMB[i];
}
#endif
#ifdef PUNISHER_WORLD
static int install_world_patches(void)
{
    unsigned pos=0,shadow=0,i,buffer,offset,count;uint8_t *target;
    while(pos<WORLD_PATCH_BYTES){
        if(WORLD_PATCH_BYTES-pos<5)return -1;
        buffer=startup_world_patches[pos];offset=((unsigned)startup_world_patches[pos+1]<<8)|startup_world_patches[pos+2];
        count=((unsigned)startup_world_patches[pos+3]<<8)|startup_world_patches[pos+4];pos+=5;
        if(buffer>2||!count||count>65536u-offset||count>WORLD_PATCH_BYTES-pos)return -1;
        target=buffer==0?startup_rom0:buffer==1?startup_rom10:startup_romf;
        if(buffer==2){if(count>WORLD_SHADOW_BYTES-shadow)return -1;for(i=0;i<count;i++)startup_world_shadow[shadow++]=target[offset+i];}
        for(i=0;i<count;i++)target[offset+i]=startup_world_patches[pos+i];pos+=count;
    }
    if(shadow!=WORLD_SHADOW_BYTES)return -1;
    PAGE[0x0d]=startup_rom0;PAGE[0x0e]=startup_rom10;PAGE[0x0f]=startup_romf;PAGE[0x10]=startup_rom10;return 0;
}
#endif
void startup_test(void)
{
    const unsigned slots[4]={1,12,14,15};unsigned i,j,slot;
    R=&startup_cpu;startup_fault=startup_result=startup_boundary=0;
#ifdef PUNISHER_INPUT_STARTUP
    punisher_inputs_latch(&startup_inputs,0xff,0xffff);
#endif
#ifdef PUNISHER_SETTINGS_STARTUP
    punisher_eeprom_init(&startup_eeprom,startup_eeprom_seed);
    startup_sound_value=startup_sound_writes=0;
#endif
    for(i=0;i<65536;i++)RAMB[i]=0;
    for(i=0;i<8;i++)R->d[i]=R->a[i]=0;
    R->a[5]=0xffff8000u;R->ccz=R->ccn=R->ccc=R->ccv=R->ccx=0;PAGE[255]=RAMB;
#ifdef PUNISHER_VIDEO_STARTUP
    main_waits=0;cpsdash_video_ram_fill(&startup_video,0xa5);
    if(cpsdash_video_ram_bind(PAGE,&startup_video)){startup_result=0xbad;return;}
    PAGE[0x10]=startup_rom10;
#ifdef PUNISHER_PALETTE_STARTUP
    PAGE[0]=startup_rom0;PAGE[0x0f]=startup_romf;OPB=startup_rom0;
    startup_palette_boundary=0;
#endif
#endif
    for(i=0;i<4;i++) {
        slot=slots[i];
        if(punisher_task_coroutine_init(&workers[slot],stacks[slot],sizeof stacks[slot],R,
            entry,(void *)(uintptr_t)slot,done)) {startup_result=0xbad;return;}
    }
#ifdef PUNISHER_HANDOFF
    {
        const unsigned more[3]={3,5,13};startup_handoff_wait_count=startup_main_terminated=0;
        for(i=0;i<3;i++){slot=more[i];if(punisher_task_coroutine_init(&workers[slot],stacks[slot],sizeof stacks[slot],R,entry,(void *)(uintptr_t)slot,done)){startup_result=0xbad;return;}}
    }
#endif
    punisher_task_create(RAMB,1,0x6770);
    if(dispatch(1)!=1){startup_result=0xbad;return;}
    startup_entries[0]=*R;
    punisher_coroutine_switch(&scheduler,&workers[1]);capture(0);
    if(startup_fault || punisher_task_state(RAMB,1)!=1){startup_result=0xbad;return;}
    punisher_tasks_tick(RAMB);
    if(dispatch(1)!=1){startup_result=0xbad;return;}
    punisher_coroutine_switch(&scheduler,&workers[1]);capture(1);
    if(startup_fault || startup_boundary!=1){startup_result=0xbad;return;}
    for(i=1;i<4;i++) {
        slot=slots[i];
        if(dispatch(slot)!=1){startup_result=0xbad;return;}
        startup_entries[i]=*R;
        punisher_coroutine_switch(&scheduler,&workers[slot]);capture(i+1);
        j=punisher_task_state(RAMB,slot);
        if(startup_fault || j!=(slot==15?4u:1u)){startup_result=0xbad;return;}
    }
#ifdef PUNISHER_PALETTE_STARTUP
    for(i=0;i<10;i++)punisher_tasks_tick(RAMB);
    if(dispatch(1)!=1){startup_result=0xbad;return;}
    punisher_coroutine_switch(&scheduler,&workers[1]);
#ifdef PUNISHER_PRESENTATION
    {
        const unsigned delays[5]={180,1,1,180,10};unsigned pass,tick;
        startup_presentation_waits=0;
        for(pass=0;pass<5;pass++){
            if(startup_fault || main_waits!=pass+3 || punisher_task_state(RAMB,1)!=PUNISHER_TASK_WAIT ||
               (((unsigned)RAMB[0x4e22]<<8)|RAMB[0x4e23])!=delays[pass]){startup_result=0xbad;return;}
            for(tick=0;tick<delays[pass];tick++)punisher_tasks_tick(RAMB);
            if(dispatch(1)!=1){startup_result=0xbad;return;}
            startup_presentation_waits++;
            punisher_coroutine_switch(&scheduler,&workers[1]);
        }
        {
            const unsigned newslots[3]={3,5,13};const uint32_t entries[3]={0x827c,0x9bd60,0x9cac0};
            for(pass=0;pass<3;pass++){
                unsigned off=0x4e00+newslots[pass]*32+6;
                uint32_t pc=((uint32_t)RAMB[off]<<24)|((uint32_t)RAMB[off+1]<<16)|((uint32_t)RAMB[off+2]<<8)|RAMB[off+3];
                if(punisher_task_state(RAMB,newslots[pass])!=PUNISHER_TASK_NEW || pc!=entries[pass]){startup_result=0xbad;return;}
            }
        }
    }
#endif
#ifndef PUNISHER_DECIMAL_STARTUP
    capture(5);
#endif
    if(startup_fault || startup_palette_boundary!=1){startup_result=0xbad;return;}
#ifdef PUNISHER_HANDOFF
    {
        const unsigned more[3]={3,5,13};
        if(startup_main_terminated!=1||punisher_task_state(RAMB,1)!=PUNISHER_TASK_FREE){startup_result=0xbad;return;}
        for(i=0;i<3;i++){
            slot=more[i];if(dispatch(slot)!=1){startup_result=0xbad;return;}startup_handoff_entries[i]=*R;
            punisher_coroutine_switch(&scheduler,&workers[slot]);
            if(slot==3){punisher_tasks_tick(RAMB);if(dispatch(slot)!=1){startup_result=0xbad;return;}punisher_coroutine_switch(&scheduler,&workers[slot]);}
            if(startup_fault||punisher_task_state(RAMB,slot)!=PUNISHER_TASK_WAIT){startup_result=0xbad;return;}
        }
        if(startup_handoff_wait_count!=4||punisher_task_state(RAMB,6)!=PUNISHER_TASK_NEW){startup_result=0xbad;return;}
#ifdef PUNISHER_SCENE
        {
            const unsigned ticks[3]={1,10,2},delays[3]={10,2,1};unsigned pass,k,offset;
            for(k=0;k<256;k++)startup_rom0[0x653au+k]=startup_scene_indices[k];
            for(k=0;k<128;k++){
                offset=(unsigned)(0x563a+(int16_t)(((unsigned)startup_scene_indices[k*2]<<8)|startup_scene_indices[k*2+1]));
                if(offset>65520u){startup_result=0xbad;return;}
                for(j=0;j<16;j++)startup_rom10[offset+j]=startup_scene_tiles[k*16+j];
            }
            PAGE[0x0d]=startup_rom0;PAGE[0x0e]=startup_rom10;
            for(pass=0;pass<3;pass++){
                for(k=0;k<ticks[pass];k++)punisher_tasks_tick(RAMB);
                if(dispatch(3)!=1){startup_result=0xbad;return;}
                punisher_coroutine_switch(&scheduler,&workers[3]);
                if(startup_fault||punisher_task_state(RAMB,3)!=PUNISHER_TASK_WAIT||
                    (((unsigned)RAMB[0x4e62]<<8)|RAMB[0x4e63])!=delays[pass]){startup_result=0xbad;return;}
            }
            if(startup_handoff_wait_count!=7){startup_result=0xbad;return;}
#ifdef PUNISHER_INDEXED
#ifdef PUNISHER_RECORDS
            for(k=0;k<1024;k++)startup_rom0[0x2698u+k]=startup_record_tables[k];
#else
            for(k=0;k<12;k++)startup_rom0[0x2698u+k]=startup_state_table[k];
#endif
            PAGE[1]=startup_rom0;startup_state_boundary=0;
#ifdef PUNISHER_ROLL
            startup_roll_done=startup_roll_ticks=0;
#ifdef PUNISHER_PANELS
            startup_panels_done=startup_panels_wait_count=startup_panels_begin_ticks=0;
#ifdef PUNISHER_WORLD
            startup_world_done=startup_world_wait_count=startup_world_begin_ticks=startup_world_layout_started=0;
#ifdef PUNISHER_MOTION
            startup_motion_done=startup_motion_wait_count=startup_motion_begin_ticks=0;
#ifdef PUNISHER_FINALE
            startup_finale_done=startup_finale_wait_count=startup_finale_begin_ticks=0;
#ifdef PUNISHER_SHARED
            startup_shared_done=startup_shared_wait_count=startup_shared_begin_ticks=0;
#ifdef PUNISHER_INTERLUDE
            startup_interlude_done=startup_interlude_wait_count=startup_interlude_begin_ticks=0;
#ifdef PUNISHER_DEMO
            startup_demo_done=startup_demo_wait_count=startup_demo_begin_ticks=0;
#ifdef PUNISHER_ACTOR
            startup_actor_done=0;
#ifdef PUNISHER_LISTS
            startup_lists_done=0;
#ifdef PUNISHER_RENDER
            startup_render_done=startup_render_started=startup_render_wait_count=startup_render_begin_ticks=0;
#ifdef PUNISHER_WALK
            startup_walk_done=startup_walk_entries=startup_walk_visible=startup_walk_pieces=0;
#define FINAL_SEQUENCE_DONE startup_walk_done
#else
#define FINAL_SEQUENCE_DONE startup_render_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_lists_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_actor_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_demo_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_interlude_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_shared_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_finale_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_motion_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_world_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_panels_done
#endif
#else
#define FINAL_SEQUENCE_DONE startup_roll_done
#endif
            for(pass=0;pass<2048&&!FINAL_SEQUENCE_DONE;pass++){
                unsigned delay=((unsigned)RAMB[0x4e62]<<8)|RAMB[0x4e63];
                if(punisher_task_state(RAMB,3)!=PUNISHER_TASK_WAIT||!delay){startup_result=0xbad;return;}
                for(k=0;k<delay;k++)punisher_tasks_tick(RAMB);startup_roll_ticks+=delay;
                if(dispatch(3)!=1){startup_result=0xbad;return;}
                punisher_coroutine_switch(&scheduler,&workers[3]);if(startup_fault){startup_result=0xbad;return;}
            }
            if(startup_roll_done!=1||RAMB[0x7af0]!=0x50||RAMB[0x72a0]!=0||RAMB[0x72a1]!=2){startup_result=0xbad;return;}
#ifdef PUNISHER_PANELS
#ifdef PUNISHER_WORLD
#ifdef PUNISHER_MOTION
#ifdef PUNISHER_FINALE
            if(startup_finale_done!=1||startup_motion_done!=1||startup_motion_wait_count!=223||startup_finale_begin_ticks-startup_motion_begin_ticks!=1074){startup_result=0xbad;return;}
#ifdef PUNISHER_SHARED
#ifdef PUNISHER_INTERLUDE
#ifdef PUNISHER_DEMO
#ifdef PUNISHER_RENDER
#ifdef PUNISHER_WALK
#ifdef PUNISHER_SEQUENCE
            if(startup_walk_done!=1||startup_walk_entries!=420||startup_render_started!=420||startup_render_wait_count!=422||startup_roll_ticks-startup_render_begin_ticks!=467||RAMB[0x8e72]!=0||RAMB[0x8e73]!=14||RAMB[0x8e88]!=1||RAMB[0x8e89]!=0x2b){startup_result=0xbad;return;}
#else
            if(startup_walk_done!=1||startup_walk_entries!=53||startup_render_started!=52||startup_render_wait_count!=52||startup_roll_ticks-startup_render_begin_ticks!=52||RAMB[0x8e72]!=0||RAMB[0x8e73]!=4||RAMB[0x8e88]!=1||RAMB[0x8e89]!=0x2b){startup_result=0xbad;return;}
#endif
#else
            if(startup_render_done!=1||startup_render_started!=1||startup_render_wait_count!=1||startup_roll_ticks-startup_render_begin_ticks!=1||startup_render_begin_ticks-startup_demo_begin_ticks!=12||startup_demo_done!=1||startup_demo_wait_count!=2||startup_interlude_done!=1||startup_interlude_wait_count!=43){startup_result=0xbad;return;}
#endif
#else
            if(startup_demo_done!=1||startup_demo_wait_count!=2||startup_roll_ticks-startup_demo_begin_ticks!=12||startup_demo_begin_ticks-startup_interlude_begin_ticks!=1248||startup_interlude_done!=1||startup_interlude_wait_count!=43||startup_shared_done!=1||startup_shared_wait_count!=23){startup_result=0xbad;return;}
#endif
#else
            if(startup_interlude_done!=1||startup_interlude_wait_count!=43||startup_roll_ticks-startup_interlude_begin_ticks!=1248||startup_shared_done!=1||startup_shared_wait_count!=23||startup_interlude_begin_ticks-startup_shared_begin_ticks!=251){startup_result=0xbad;return;}
#endif
#else
            if(startup_shared_done!=1||startup_shared_wait_count!=23||startup_roll_ticks-startup_shared_begin_ticks!=251||startup_shared_begin_ticks-startup_finale_begin_ticks!=1117){startup_result=0xbad;return;}
#endif
#endif
#else
            if(startup_motion_done!=1||startup_motion_wait_count!=223||startup_roll_ticks-startup_motion_begin_ticks!=1074){startup_result=0xbad;return;}
#endif
            if(startup_world_done!=1||startup_world_wait_count!=3||startup_world_layout_started!=1||startup_motion_begin_ticks-startup_world_begin_ticks!=62){startup_result=0xbad;return;}
#else
            if(startup_world_done!=1||startup_world_wait_count!=3||startup_world_layout_started!=1||startup_roll_ticks-startup_world_begin_ticks!=62){startup_result=0xbad;return;}
#endif
            if(startup_panels_done!=1||startup_panels_wait_count!=12||startup_world_begin_ticks-startup_panels_begin_ticks!=448){startup_result=0xbad;return;}
#else
            if(startup_panels_done!=1||startup_panels_wait_count!=12||startup_roll_ticks-startup_panels_begin_ticks!=448){startup_result=0xbad;return;}
#endif
#endif
#undef FINAL_SEQUENCE_DONE
#else
            for(pass=0;pass<(HANDOFF_WAITS-6);pass++){
                punisher_tasks_tick(RAMB);if(dispatch(3)!=1){startup_result=0xbad;return;}
                punisher_coroutine_switch(&scheduler,&workers[3]);
                if(startup_fault){startup_result=0xbad;return;}
            }
            if(startup_handoff_wait_count!=HANDOFF_WAITS||startup_state_boundary!=1||RAMB[0x729e]!=0||RAMB[0x729f]!=(HANDOFF_WAITS==9?4:2)||startup_dispatch_target!=(HANDOFF_WAITS==9?0x12712u:0x126dcu)){startup_result=0xbad;return;}
#endif
#endif
        }
#endif
    }
#endif
#endif
    startup_result=0x600d;
}

