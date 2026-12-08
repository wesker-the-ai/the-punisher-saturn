/* Seeded 32-step integration prototype. Not a clean boot or full level. */
#include <yaul.h>
#include <string.h>
#include "game_runtime.h"
#include "punisher_vdp2.h"
#include "punisher_present.h"
static uint8_t sector[2048] __attribute__((aligned(32)));
static uint8_t register_seed[128];
static PunisherCellCache cells;
static PunisherMapWork map_work;
static PunisherMaps maps;
static PunisherBgBanks banks;
static PunisherVdp2Binding binding;
static PunisherCache sprite_cache;
static PunisherPresenter presenter;
static CpsDashTile tiles[512];
static vdp1_cmdt_t commands[516] __attribute__((aligned(32)));
static const uint8_t *graphics;
static uint32_t rom_lba,seed_lba,gfx_lba,bg_fingerprint,bg_valid;
volatile uint32_t preview_diagnostics[5]={0x50523339,0,0,0,0};
volatile uint32_t game_diagnostics[20];
volatile uint32_t game_hold_frames=0;
void punisher_present_profile(unsigned stage){game_diagnostics[11]=stage;}
static void render_done(void *context){(void)context;game_diagnostics[11]=0x307;}
extern void game_cpu_trap(void);
void game_cpu_trap_body(const uint32_t *frame) __attribute__((noreturn));
void game_cpu_trap_body(const uint32_t *frame)
{
    game_diagnostics[18]=frame[0];game_diagnostics[19]=frame[1];
    preview_diagnostics[3]=0x900;preview_diagnostics[1]=3;
    for(;;)__asm__ volatile("nop");
}
__asm__(".pushsection .text.game_cpu_trap,\"ax\"\n.global _game_cpu_trap\n_game_cpu_trap:\nmov r15,r4\nmov.l 1f,r0\njmp @r0\nnop\n.align 2\n1: .long _game_cpu_trap_body\n.popsection");
static uint32_t be16(const uint8_t *p){return ((uint32_t)p[0]<<8)|p[1];}
static uint32_t be32(const uint8_t *p){return (be16(p)<<16)|be16(p+2);}
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
static const uint8_t *provider(void *p,uint32_t code){(void)p;return graphics+(code&32767u)*128u;}
static int read_sector(uint32_t fad)
{int rc=cd_block_sector_read(fad,sector);cpu_cache_purge();return rc;}
static int read_bytes(uint32_t lba,uint8_t *destination,unsigned bytes)
{
    int rc;
    if(((uintptr_t)destination&31u)||(bytes&2047u))return -1;
    rc=cd_block_sectors_read(lba+150,destination,bytes);cpu_cache_purge();return rc? -1:0;
}
static int find_files(void)
{
    unsigned root,at;
    if(read_sector(166)||memcmp(sector+1,"CD001",5))return 1;
    root=be32(sector+162);
    if(read_sector(root+150))return 2;
    for(at=0;at<2048&&sector[at];at+=sector[at]){
        unsigned size=sector[at],length=sector[at+32];const uint8_t *name=sector+at+33;
        if(size<34||size>2048-at)return 3;
        if(length==9&&!memcmp(name,"ROM.BIN;1",9))rom_lba=be32(sector+at+6);
        if(length==9&&!memcmp(name,"GFX.BIN;1",9))gfx_lba=be32(sector+at+6);
        if(length==10&&!memcmp(name,"SEED.BIN;1",10))seed_lba=be32(sector+at+6);
    }
    return !rom_lba||!gfx_lba||!seed_lba?4:0;
}
static int load_rom(void)
{
    static const unsigned pages[17]={0,1,2,3,7,8,9,10,11,12,16,17,19,20,21,22,23};
    unsigned i;uint32_t tags[17];
    if(read_sector(rom_lba+150)||be32(sector)!=0x50353652||be32(sector+4)!=17)return 1;
    for(i=0;i<17;i++){tags[i]=be32(sector+8+i*4);if(tags[i]!=pages[i])return 2;}
    for(i=0;i<256;i++)PAGE[i]=0;
    for(i=0;i<17;i++){
        uint8_t *page=i<16?runtime_rom_low[i]:runtime_rom_high;
        if(read_bytes(rom_lba+1+i*32,page,65536))return 3;
        PAGE[tags[i]]=page;
    }
    PAGE[255]=RAMB;for(i=0;i<3;i++)PAGE[0x90+i]=player_video.bytes+i*65536;
    return 0;
}
static int load_graphics(void)
{
    unsigned n,i;volatile uint16_t *destination;
    dram_cart_init();game_diagnostics[8]=(uint32_t)dram_cart_id_get();
    if(dram_cart_id_get()!=DRAM_CART_ID_4MIB||dram_cart_size_get()!=0x400000)return 1;
    graphics=(const uint8_t *)dram_cart_area_get();destination=(volatile uint16_t *)(uintptr_t)graphics;
    for(n=0;n<2048;){
        unsigned count=2048-n;if(count>96)count=96;
        if(read_bytes(gfx_lba+n,player_video.bytes,count*2048))return 2;
        for(i=0;i<count*1024;i++)destination[n*1024+i]=(uint16_t)be16(player_video.bytes+i*2);
        n+=count;game_diagnostics[9]=n;
    }
    return 0;
}
static int load_seed(void)
{
    if(read_sector(seed_lba+150)||be32(sector)!=0x50353653||be32(sector+4)!=1)return 1;
    game_pc=be32(sector+8);game_sr=be32(sector+12);
    if(read_sector(seed_lba+151))return 2;
    memcpy(&player_cpu,sector,84);memcpy(register_seed,sector+84,128);
    if(read_bytes(seed_lba+2,RAMB,65536)||read_bytes(seed_lba+34,player_video.bytes,196608))return 3;
    return game_runtime_begin(register_seed)?4:0;
}
static uint32_t mix(uint32_t h,uint32_t x){return (h^x)*16777619u;}
typedef uint32_t SignatureWord __attribute__((may_alias));
static uint32_t signature(void)
{
    static const unsigned regs[]={1,2,3,4,6,7,8,9,10,11,16,17,41,42,43,36,37};
    const uint16_t *r=game_io.registers;uint32_t h=2166136261u;unsigned i,j;
    for(i=0;i<sizeof(regs)/sizeof(regs[0]);i++)h=mix(h,r[regs[i]]);
    for(i=0;i<3;i++){
        unsigned offset=((uint32_t)r[1+i]<<8)&0x3c000u;
        if(offset>0x2c000u)return 0;
        /* These ranges are word-aligned, and SH-2 is big endian like CPS.
         * Avoid four byte loads and shifts per word in this full scan. */
        const SignatureWord *words=(const SignatureWord *)(player_video.bytes+offset);
        for(j=0;j<0x1000;j++)h=mix(h,words[j]);
    }
    {unsigned offset=((uint32_t)r[4]<<8)&0x3f800u;if(offset>0x2f800u)return 0;
     const SignatureWord *words=(const SignatureWord *)(player_video.bytes+offset);
     for(j=0;j<0x200;j++)h=mix(h,words[j]);}
    {const SignatureWord *words=(const SignatureWord *)(game_palette.bytes+1024);
     for(i=0;i<768;i++)h=mix(h,words[i]);}
    return mix(h,be16(game_palette.bytes+6142));
}
static void safe_window(void *context)
{
    (void)context;game_diagnostics[11]=0x201;
    /* With DISP clear, TVSTAT reports VBlank continuously. There is no
     * active display to leave; waiting for VBlank-out would deadlock. */
    if(vdp2_tvmd_display())vdp2_tvmd_vblank_out_wait();
    game_diagnostics[11]=0x202;vdp2_tvmd_vblank_in_wait();game_diagnostics[11]=0x203;
}
static void flush(void *context)
{
    (void)context;
    game_diagnostics[11]=0x204;
    if(!vdp2_tvmd_vblank_in())game_diagnostics[7]++;
    vdp2_tvmd_display_set();game_diagnostics[11]=0x205;vdp2_sync();game_diagnostics[11]=0x206;vdp2_sync_wait();game_diagnostics[11]=0x207;
}
static int background(uint32_t value)
{
    unsigned bank;uint32_t ticket;
    if(punisher_bg_next(&banks,&bank))return 1;
    if(!cells.capacity){if(punisher_cells_init(&cells,2048,bank*0x40000u))return 2;}
    else cells.char_base=bank*0x40000u;
    game_diagnostics[11]=0x103;
    if(punisher_maps_build_hud_safe(&maps,&map_work,&cells,&player_video,game_io.registers,mapper,0,graphics,0x400000)){
        if(maps.error!=5)return 10+maps.error;
        if(punisher_cells_init(&cells,2048,bank*0x40000u)||
           punisher_maps_build_hud_safe(&maps,&map_work,&cells,&player_video,game_io.registers,mapper,0,graphics,0x400000))return 20+maps.error;
    }
    game_diagnostics[11]=0x104;
    if(punisher_bg_stage(&banks,bank,&cells,maps.names,maps.lines,&game_palette,punisher_bg_copy16_hardware,0,&ticket))return 30;
    game_diagnostics[11]=0x105;
    if(punisher_vdp2_bind(&binding,&banks,ticket,&maps))return 31;
    (void)value;return 0;
}
static int sprites(void)
{
    PunisherFrame frame;uint32_t textures,cluts;
    game_diagnostics[11]=0x106;
    if(punisher_present_addresses(&presenter,&textures,&cluts)||
       punisher_cache_begin(&sprite_cache,provider,0,game_palette.bytes,1024,textures,32768,cluts))return 1;
    game_diagnostics[11]=0x107;
    if(punisher_frame_build_latched(&game_objects,mapper,0,tiles,512,commands,515,
        PUNISHER_CROP_352,punisher_cache_resolve,&sprite_cache,&frame))return 10+frame.error;
    if(frame.draw.commands>515)return 20;
    memmove(commands+3,commands+2,(frame.draw.commands-2)*32);memset(commands+2,0,32);
    vdp1_cmdt_polygon_set(commands+2);commands[2].cmd_pmod=0xc0;commands[2].cmd_colr=0;
    commands[2].cmd_xb=commands[2].cmd_xc=351;commands[2].cmd_yc=commands[2].cmd_yd=223;frame.draw.commands++;
    game_diagnostics[11]=0x108;
    return punisher_present_submit_async(&presenter,&sprite_cache,&frame,commands,516)?21:0;
}
#ifdef PUNISHER_FREE_RUN
/* Free run: live Saturn pads through the game's own input latch, no step
 * bound, and an on-screen fault report. Layout: [0] players word,
 * [1] system byte, [2] steps since the seed, [3] task mask, [4] last error,
 * [5] halts so far. */
volatile uint32_t game_free_diagnostics[6];
static smpc_peripheral_digital_t pad[2];
static void vblank_out(void *work){(void)work;smpc_peripheral_intback_issue();}
static unsigned pad_start(void){return pad[0].connected&&pad[0].pressed.button.start;}
static void read_pads(uint8_t *system,uint16_t *players)
{
    unsigned i;uint16_t word=0xffffu;uint8_t sys=0xffu;
    smpc_peripheral_process();
    smpc_peripheral_digital_port(1,&pad[0]);smpc_peripheral_digital_port(2,&pad[1]);
    for(i=0;i<2;i++){
        unsigned bits=0;
        if(!pad[i].connected)continue;
        /* CPS player byte, active low: right, left, down, up, B1, B2. */
        if(pad[i].pressed.button.right)bits|=1;
        if(pad[i].pressed.button.left)bits|=2;
        if(pad[i].pressed.button.down)bits|=4;
        if(pad[i].pressed.button.up)bits|=8;
        if(pad[i].pressed.button.a)bits|=16;
        if(pad[i].pressed.button.b)bits|=32;
        word&=(uint16_t)~(bits<<(i*8));
        if(pad[i].pressed.button.start)sys&=(uint8_t)~(0x10u<<i);
    }
    *system=sys;*players=word;
    game_free_diagnostics[0]=word;game_free_diagnostics[1]=sys;
}
/* 3x5 hexadecimal digits, one bit per pixel, top row first. */
static const uint16_t diagnostic_font[16]={
    0x7b6f,0x2c97,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,
    0x7bef,0x7bcf,0x7bed,0x6bae,0x7927,0x6b6e,0x79e7,0x79e4};
static unsigned diagnostic_box(unsigned n,int x,int y,int w,int h,uint16_t colour)
{
    vdp1_cmdt_t *c=commands+n;
    if(n>=514)return n;
    memset(c,0,sizeof(*c));vdp1_cmdt_polygon_set(c);c->cmd_pmod=0xc0;c->cmd_colr=colour;
    c->cmd_xa=c->cmd_xd=(int16_t)x;c->cmd_xb=c->cmd_xc=(int16_t)(x+w-1);
    c->cmd_ya=c->cmd_yb=(int16_t)y;c->cmd_yc=c->cmd_yd=(int16_t)(y+h-1);
    return n+1;
}
static unsigned diagnostic_hex(unsigned n,int x,int y,uint32_t value,unsigned digits)
{
    unsigned d,row,column;
    for(d=0;d<digits;d++){
        uint16_t glyph=diagnostic_font[(value>>((digits-1-d)*4))&15];
        for(row=0;row<5;row++)for(column=0;column<3;column++)
            if(glyph&(1u<<(14-row*3-column)))
                n=diagnostic_box(n,x+(int)(d*12+column*3),y+(int)row*3,3,3,2047);
    }
    return n;
}
/* Four hexadecimal rows on a black panel: error, fault address, last
 * dispatched routine, steps completed. Uses two CRAM entries above the
 * 1536 CPS colours and plain VDP1 polygons; the scroll planes stay as-is.
 * Entry 2046 is avoided: 0x7FE is VDP2's sprite shadow code. */
static void diagnostic_show(uint32_t error)
{
    volatile uint16_t *cram=(volatile uint16_t *)0x25f00000u;unsigned n=2;
    vdp1_sync_wait();
    vdp2_cram_mode_set(1);cram[2045]=0x0000;cram[2047]=0x7fff;
    memset(commands,0,2*sizeof(commands[0]));
    vdp1_cmdt_system_clip_coord_set(&commands[0]);
    vdp1_cmdt_vtx_system_clip_coord_set(&commands[0],INT16_VEC2(351,223));
    vdp1_cmdt_local_coord_set(&commands[1]);
    vdp1_cmdt_vtx_local_coord_set(&commands[1],INT16_VEC2(0,0));
    n=diagnostic_box(n,120,72,112,86,2045);
    n=diagnostic_hex(n,128,80,error,4);
    n=diagnostic_hex(n,128,100,player_fault,8);
    n=diagnostic_hex(n,128,120,player_dispatch,8);
    n=diagnostic_hex(n,128,140,game_ticks,8);
    memset(commands+n,0,sizeof(commands[0]));vdp1_cmdt_end_set(&commands[n]);n++;
    vdp1_sync_cmdt_put(commands,(uint16_t)n,0);vdp1_sync_put_wait();
    vdp1_sync_render();vdp1_sync();vdp1_sync_wait();
    vdp2_sprite_priority_set(0,7);vdp2_tvmd_display_set();vdp2_sync();vdp2_sync_wait();
}
#endif
void user_init(void)
{
    vdp1_env_t env;vdp2_vram_cycp_t cycles;unsigned i;
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_B,VDP2_TVMD_VERT_224);
    vdp2_tvmd_display_clear();vdp1_env_default_init(&env);env.erase_color=RGB1555(0,0,0,0);vdp1_env_set(&env);
    vdp1_vram_partitions_set(2048,0x28000,0,0);
    for(i=0;i<4;i++)cycles.pt[i].raw=0xeeeeeeeeu;
    vdp2_vram_cycp_set(&cycles);
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_CPU_ADDRESS_ERROR,game_cpu_trap);
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_ILLEGAL_INSTRUCTION,game_cpu_trap);
    cpu_intc_ihr_set(CPU_INTC_INTERRUPT_ILLEGAL_SLOT,game_cpu_trap);
#ifdef PUNISHER_FREE_RUN
    smpc_peripheral_init();vdp_sync_vblank_out_set(vblank_out,0);
#endif
}
void game_runtime_halt(void)
{
    game_diagnostics[0]=player_fault;game_diagnostics[1]=player_dispatch;
    game_diagnostics[2]=game_pc;game_diagnostics[3]=game_sr;
    preview_diagnostics[3]=0xe00;preview_diagnostics[1]=3;
#ifdef PUNISHER_FREE_RUN
    diagnostic_show(0xe00);
#endif
    for(;;){vdp2_sync();vdp2_sync_wait();}
}
int main(void)
{
    unsigned error,tick,hold,dirty;uint32_t value;
    punisher_bg_init(&banks);punisher_present_init(&presenter);vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);
    vdp1_sync_render_set(render_done,0);
    game_diagnostics[12]=(uint32_t)(uintptr_t)game_io.registers;
    game_diagnostics[13]=(uint32_t)(uintptr_t)game_palette.bytes;
    game_diagnostics[14]=(uint32_t)(uintptr_t)game_objects.bytes;
    game_diagnostics[15]=(uint32_t)(uintptr_t)&player_cpu;
    game_diagnostics[16]=(uint32_t)(uintptr_t)player_video.bytes;
    game_diagnostics[17]=(uint32_t)(uintptr_t)RAMB;
    vdp2_sync();vdp2_sync_wait();
    cd_block_init();preview_diagnostics[1]=2;
    error=find_files();if(error){error+=0x100;goto failed;}
    error=load_graphics();if(error){error+=0x200;goto failed;}
    error=load_rom();if(error){error+=0x300;goto failed;}
#ifdef PUNISHER_FREE_RUN
    for(;;){
        uint8_t system;uint16_t players;int rc;
        preview_diagnostics[1]=2;error=load_seed();if(error){error+=0x400;goto failed;}
        game_ticks=0;bg_valid=0;game_diagnostics[5]++;
        for(tick=0;;tick++){
            preview_diagnostics[1]=2;game_diagnostics[11]=0x101;
            read_pads(&system,&players);
            rc=game_runtime_step_free(system,players);
            if(rc){error=0x500u+(unsigned)(-rc);break;}
            game_diagnostics[11]=0x102;value=signature();game_diagnostics[10]=value;
            if(!value){error=0x600;break;}
            dirty=!bg_valid||value!=bg_fingerprint;
            if(dirty){error=background(value);if(error){error+=0x600;break;}}
            error=sprites();if(error){error+=0x700;break;}
            if(dirty){
                vdp1_sync_wait();
                game_diagnostics[11]=0x109;
                if(punisher_vdp2_commit(&binding,&banks,safe_window,punisher_bg_store16_hardware,flush,0)){error=0x680;break;}
                bg_fingerprint=value;bg_valid=1;game_diagnostics[6]=banks.submitted;
            }
            game_diagnostics[0]=player_fault;game_diagnostics[1]=player_dispatch;
            game_diagnostics[2]=game_pc;game_diagnostics[3]=game_sr;
            game_diagnostics[4]=be16(RAMB+0x8e88);
            game_free_diagnostics[2]=game_ticks;game_free_diagnostics[3]=game_round_mask;
            preview_diagnostics[2]=tick;preview_diagnostics[4]++;preview_diagnostics[1]=1;
            for(hold=0;hold<game_hold_frames;hold++){vdp2_sync();vdp2_sync_wait();}
        }
        /* The game left the translated or supported paths. Report it and let
         * Start reload the seed; nothing is patched to keep going. */
        game_diagnostics[0]=player_fault;game_diagnostics[1]=player_dispatch;
        game_diagnostics[2]=game_pc;game_diagnostics[3]=game_sr;
        game_free_diagnostics[2]=game_ticks;game_free_diagnostics[4]=error;game_free_diagnostics[5]++;
        diagnostic_show(error);preview_diagnostics[1]=4;
        do{vdp2_sync();vdp2_sync_wait();read_pads(&system,&players);}while(pad_start());
        do{vdp2_sync();vdp2_sync_wait();read_pads(&system,&players);}while(!pad_start());
    }
failed:
    game_diagnostics[0]=player_fault;game_diagnostics[1]=player_dispatch;game_diagnostics[2]=game_pc;game_diagnostics[3]=game_sr;
    preview_diagnostics[3]=error;preview_diagnostics[1]=3;
    diagnostic_show(error);
    for(;;){vdp2_sync();vdp2_sync_wait();}
#else
    for(;;){
        preview_diagnostics[1]=2;error=load_seed();if(error){error+=0x400;goto failed;}
        game_diagnostics[5]++;
        for(tick=0;tick<32;tick++){
            preview_diagnostics[1]=2;game_diagnostics[11]=0x101;
            if(game_runtime_step(tick<8?0xffff:0xfffd)){error=0x500;goto failed;}
            game_diagnostics[11]=0x102;value=signature();game_diagnostics[10]=value;
            if(!value){error=0x600;goto failed;}
            dirty=!bg_valid||value!=bg_fingerprint;
            if(dirty){error=background(value);if(error){error+=0x600;goto failed;}}
            error=sprites();if(error){error+=0x700;goto failed;}
            if(dirty){
                /* A changed background must match the sprite buffer that
                 * has actually been presented. Ordinary frames overlap the
                 * next CPU update with VDP1; its next upload waits first. */
                vdp1_sync_wait();
                game_diagnostics[11]=0x109;
                if(punisher_vdp2_commit(&binding,&banks,safe_window,punisher_bg_store16_hardware,flush,0)){error=0x680;goto failed;}
                bg_fingerprint=value;bg_valid=1;game_diagnostics[6]=banks.submitted;
            }
            game_diagnostics[0]=player_fault;game_diagnostics[1]=player_dispatch;
            game_diagnostics[2]=game_pc;game_diagnostics[3]=game_sr;
            game_diagnostics[4]=be16(RAMB+0x8e88);
            preview_diagnostics[2]=tick;preview_diagnostics[4]++;preview_diagnostics[1]=1;
            for(hold=0;hold<game_hold_frames;hold++){vdp2_sync();vdp2_sync_wait();}
        }
    }
failed:
    game_diagnostics[0]=player_fault;game_diagnostics[1]=player_dispatch;game_diagnostics[2]=game_pc;game_diagnostics[3]=game_sr;
    preview_diagnostics[3]=error;preview_diagnostics[1]=3;
    for(;;){vdp2_sync();vdp2_sync_wait();}
#endif
}
