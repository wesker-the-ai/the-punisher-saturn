/* Frozen arcade scene graphics test: VDP2 backgrounds, VDP1 sprites, CD loading.
 * This is deliberately separate from live_main and does not simulate gameplay. */
#include "punisher_present.h"
#include <string.h>
static uint8_t blob[768*1024] __attribute__((section(".scene_buffer"),aligned(32)));
static uint8_t sector[2048] __attribute__((aligned(32)));
static uint32_t directory[5][2],codes_count;
static const uint8_t *codes,*pixels;
static CpsDashVideoRam video;
static PunisherCache cache;
static PunisherPresenter presenter;
static CpsDashTile tiles[512];
static vdp1_cmdt_t commands[515] __attribute__((aligned(32)));
volatile uint32_t preview_diagnostics[5]={0x50523339,0,0,0,0};
static unsigned be16(const uint8_t *p){return ((unsigned)p[0]<<8)|p[1];}
static uint32_t be32(const uint8_t *p){return ((uint32_t)be16(p)<<16)|be16(p+2);}
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
static const uint8_t *provider(void *p,uint32_t code)
{
    unsigned lo=0,hi=codes_count,mid;(void)p;
    while(lo<hi){mid=lo+(hi-lo)/2;if(be32(codes+mid*4)<code)lo=mid+1;else hi=mid;}
    return lo<codes_count&&be32(codes+lo*4)==code?pixels+lo*128u:0;
}
static void upload(uint32_t address,const uint8_t *src,unsigned bytes)
{
    volatile uint16_t *dst=(volatile uint16_t *)(uintptr_t)address;unsigned i;
    for(i=0;i<bytes/2;i++)dst[i]=(uint16_t)be16(src+i*2);
}
static int find_scenes(uint32_t *lba)
{
    unsigned at,root;
    if(cd_block_sector_read(166,sector)||memcmp(sector+1,"CD001",5))return 1;
    root=be32(sector+162);
    if(cd_block_sector_read(root+150,sector))return 2;
    for(at=0;at<2048&&sector[at];at+=sector[at]){
        unsigned n=sector[at];if(n<34||n>2048-at)return 3;
        if(sector[at+32]==12&&!memcmp(sector+at+33,"SCENES.BIN;1",12)){*lba=be32(sector+at+6);return 0;}
    }
    return 4;
}
void user_init(void)
{
    vdp1_env_t env;vdp2_vram_cycp_t cycles;unsigned bank;
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_B,VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3,0x1fffe),RGB1555(1,0,0,0));
    vdp2_sprite_priority_set(0,6);vdp1_env_default_init(&env);env.erase_color=RGB1555(0,0,0,0);vdp1_env_set(&env);
    vdp1_vram_partitions_set(2048,0x28000,0,0);
    for(bank=0;bank<4;bank++){
        unsigned read=bank<2?VDP2_VRAM_CYCP_CHPNDR_NBG1:VDP2_VRAM_CYCP_CHPNDR_NBG0;
        cycles.pt[bank].t0=cycles.pt[bank].t1=cycles.pt[bank].t2=cycles.pt[bank].t3=read;
        cycles.pt[bank].t4=cycles.pt[bank].t5=cycles.pt[bank].t6=cycles.pt[bank].t7=VDP2_VRAM_CYCP_CPU_RW;
    }
    vdp2_vram_cycp_set(&cycles);
    {const vdp2_scrn_bitmap_format_t under={.scroll_screen=VDP2_SCRN_NBG1,.ccc=VDP2_SCRN_CCC_RGB_32768,.bitmap_size=VDP2_SCRN_BITMAP_SIZE_512X256,.palette_base=0,.bitmap_base=VDP2_VRAM_ADDR(0,0)};
     const vdp2_scrn_bitmap_format_t above={.scroll_screen=VDP2_SCRN_NBG0,.ccc=VDP2_SCRN_CCC_RGB_32768,.bitmap_size=VDP2_SCRN_BITMAP_SIZE_512X256,.palette_base=0,.bitmap_base=VDP2_VRAM_ADDR(2,0)};
     vdp2_scrn_bitmap_format_set(&under);vdp2_scrn_bitmap_format_set(&above);}
    vdp2_scrn_priority_set(VDP2_SCRN_NBG1,3);vdp2_scrn_priority_set(VDP2_SCRN_NBG0,7);
    /* Enable NBG0 transparency: the SDK's DISP_NBG0 also sets its TP-disable bit. */
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0|VDP2_SCRN_DISP_NBG1);
    vdp2_tvmd_display_set();vdp2_sync();vdp2_sync_wait();
}
static int show(unsigned bytes)
{
    PunisherFrame frame;uint32_t tex,clut;unsigned pal,pen,count;
    if(bytes<528400||be32(blob)!=0x53434e31)return 10;
    count=be32(blob+8);if(count>2048||bytes!=528400u+count*132u)return 11;
    codes_count=count;codes=blob+528400;pixels=codes+count*4;
    upload(VDP2_VRAM_ADDR(0,0),blob+16,262144);
    upload(VDP2_VRAM_ADDR(2,0),blob+262160,262144);
    memcpy(video.bytes,blob+524304,2048);memcpy(video.bytes+0x14000,blob+526352,1024);
    if(punisher_present_addresses(&presenter,&tex,&clut)||punisher_cache_begin(&cache,provider,0,video.bytes+0x14000,1024,tex,32768,clut))return 12;
    if(punisher_frame_build(&video,0x9000,mapper,0,tiles,512,commands,515,PUNISHER_CROP_352,punisher_cache_resolve,&cache,&frame))return 20+frame.error;
    /* Captures contain the latched hardware palette, not necessarily its next RAM image. */
    for(pal=0;pal<32;pal++){cache.cluts[pal*16]=0;for(pen=0;pen<15;pen++)cache.cluts[pal*16+pen+1]=(uint16_t)be16(blob+527376+(pal*16+pen)*2);}
    if(frame.draw.commands>=515)return 30;
    memmove(commands+3,commands+2,(frame.draw.commands-2)*32);memset(commands+2,0,32);
    vdp1_cmdt_polygon_set(commands+2);commands[2].cmd_pmod=0xc0;commands[2].cmd_colr=0;
    commands[2].cmd_xb=commands[2].cmd_xc=351;commands[2].cmd_yc=commands[2].cmd_yd=223;frame.draw.commands++;
    return punisher_present_submit(&presenter,&cache,&frame,commands,515)?31:0;
}
int main(void)
{
    uint32_t lba=0;unsigned i,error,t;
    punisher_present_init(&presenter);vdp1_sync_mode_set(VDP1_SYNC_MODE_CHANGE_ONLY);cd_block_init();
    error=(unsigned)find_scenes(&lba);if(error)goto failed;
    if(cd_block_sector_read(lba+150,sector)||be32(sector)!=0x53433431||be32(sector+4)!=5){error=5;goto failed;}
    for(i=0;i<5;i++){directory[i][0]=be32(sector+8+i*8);directory[i][1]=be32(sector+12+i*8);}
    for(;;)for(i=0;i<5;i++){
        preview_diagnostics[1]=2;vdp1_sync_wait();vdp2_tvmd_display_clear();vdp2_sync();vdp2_sync_wait();
        if(directory[i][1]>sizeof(blob)){error=6;goto failed;}
        if(cd_block_sectors_read(lba+directory[i][0]+150,blob,directory[i][1])){error=7;goto failed;}
        error=(unsigned)show(directory[i][1]);if(error)goto failed;
        vdp2_tvmd_display_set();vdp2_sync();vdp2_sync_wait();
        preview_diagnostics[1]=1;preview_diagnostics[2]=i;preview_diagnostics[4]=presenter.submitted;
        for(t=0;t<180;t++){vdp2_sync();vdp2_sync_wait();}
    }
failed:
    preview_diagnostics[1]=3;preview_diagnostics[3]=error;
    vdp2_scrn_display_set(0);vdp2_tvmd_display_set();vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3,0x1fffe),RGB1555(1,31,0,0));
    for(;;){vdp2_sync();vdp2_sync_wait();}
}
