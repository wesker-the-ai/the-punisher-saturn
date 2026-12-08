/* See punisher_screen.h. */
#include <yaul.h>
#include "punisher_screen.h"
#define VRAM2 ((volatile uint16_t *)0x25e00000u)
#define CRAM ((volatile uint16_t *)0x25f00000u)
#define VRAM1 ((volatile uint16_t *)0x25c00000u)
#define VDP1_REG ((volatile uint16_t *)0x25d00000u)
/* VDP1 video memory, byte offsets. Command 0 sets the clip and jumps to the
 * list in use. A list: local coordinates, up to 512 tiles, end. */
enum {
    LIST_COMMANDS=PUNISHER_VIDEO_SPRITES+2,
    LIST_A=0x20,LIST_B=LIST_A+LIST_COMMANDS*32,
    CLUTS=0x8100,TEXTURES=0x8800
};
typedef char texture_room[TEXTURES+PUNISHER_SCREEN_SPRITE_TILES*128<=0x80000?1:-1];
typedef char list_room[LIST_B+LIST_COMMANDS*32<=CLUTS?1:-1];
static unsigned list_in_use;
/* Colour memory is written only in the vertical blank: a write while the beam draws shows as a dot on a console.
 * The plan writes this copy; punisher_screen_colours says which groups of 16 changed; punisher_screen_blank moves them. */
static uint16_t cram_copy[2048];static volatile uint32_t cram_pending[4];
volatile uint16_t *punisher_screen_vram2(void){return VRAM2;}
volatile uint16_t *punisher_screen_cram(void){return (volatile uint16_t *)cram_copy;}
void punisher_screen_colours(volatile uint32_t *dirty)
{
    unsigned i;
    for(i=0;i<4;i++){uint32_t bits=dirty[i];if(bits){dirty[i]=0;cram_pending[i]|=bits;}}
}
void punisher_screen_blank(void)
{
    const uint16_t *copy=(const uint16_t *)(0x20000000u|(uintptr_t)cram_copy);   /* the other processor may have written it: not through this cache */
    static unsigned turn;unsigned i,group;
    /* Four groups more, in turn, whether they changed or not: the whole of colour memory every 32 frames. */
    for(group=turn;group<turn+4u;group++){const uint16_t *from=copy+group*16u;volatile uint16_t *to=CRAM+group*16u;unsigned k;for(k=0;k<16;k++)to[k]=from[k];}
    turn=(turn+4u)&127u;
    for(i=0;i<4;i++){
        uint32_t bits=cram_pending[i];
        if(!bits)continue;
        cram_pending[i]=0;
        for(group=i*32u;bits;group++,bits>>=1)if(bits&1u){
            const uint16_t *from=copy+group*16u;volatile uint16_t *to=CRAM+group*16u;unsigned k;
            for(k=0;k<16;k++)to[k]=from[k];
        }
    }
}
/* Straight to the registers, from either processor: no scroll screen shown, sprites at priority 0. The next
 * punisher_screen_present sets both again through the library. */
void punisher_screen_hide(void)
{
    volatile uint16_t *r=(volatile uint16_t *)0x25F80000u;unsigned i;
    r[0x20/2]=0;
    for(i=0;i<4;i++)r[0xf0/2+i]=0;
}
volatile uint16_t *punisher_screen_textures(void){return VRAM1+TEXTURES/2;}
volatile uint16_t *punisher_screen_cluts(void){return VRAM1+CLUTS/2;}
static void list_begin(volatile uint16_t *c)
{
    c[0]=0x000a;c[6]=0;c[7]=0;          /* local coordinates 0,0 */
    c[16]=0x8000;                       /* end */
}
void punisher_screen_init(void)
{
    static const vdp2_scrn_t screens[4]={VDP2_SCRN_NBG0,VDP2_SCRN_NBG1,VDP2_SCRN_NBG2,VDP2_SCRN_NBG3};
    const vdp2_vram_ctl_t control={.coeff_table=VDP2_VRAM_CTL_COEFF_TABLE_VRAM,.vram_mode=VDP2_VRAM_CTL_MODE_PART_BANK_BOTH};
    vdp1_env_t env;vdp2_vram_cycp_t cycles;vdp2_ioregs_t *regs;unsigned i;
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_B,VDP2_TVMD_VERT_224);
    vdp2_tvmd_display_clear();
    vdp1_env_default_init(&env);env.erase_color=RGB1555(0,0,0,0);vdp1_env_set(&env);
    regs=vdp2_regs_get();
    regs->scrctl=0;regs->sfprmd=0;regs->sfccmd=0;regs->ccctl=0;
    regs->mzctl=0;regs->wctla=regs->wctlb=regs->wctlc=regs->wctld=0;
    regs->lnclen=0;regs->clofen=0;
    vdp2_vram_control_set(&control);vdp2_cram_mode_set(1);
    /* Cells in banks A0 and A1, pattern names in B0 and B1. Character reads
     * four slots after the name read of the same screen. */
    for(i=0;i<4;i++)cycles.pt[i].raw=0xeeeeeeeeu;
    for(i=0;i<2;i++){
        cycles.pt[i].t4=VDP2_VRAM_CYCP_CHPNDR_NBG0;cycles.pt[i].t5=VDP2_VRAM_CYCP_CHPNDR_NBG1;
        cycles.pt[i].t6=VDP2_VRAM_CYCP_CHPNDR_NBG2;cycles.pt[i].t7=VDP2_VRAM_CYCP_CHPNDR_NBG3;
        cycles.pt[2+i].t0=VDP2_VRAM_CYCP_PNDR_NBG0;cycles.pt[2+i].t1=VDP2_VRAM_CYCP_PNDR_NBG1;
        cycles.pt[2+i].t2=VDP2_VRAM_CYCP_PNDR_NBG2;cycles.pt[2+i].t3=VDP2_VRAM_CYCP_PNDR_NBG3;
    }
    vdp2_vram_cycp_set(&cycles);
    for(i=0;i<2;i++){
        vdp2_scrn_reduction_x_set(screens[i],(fix16_t)0x10000);
        vdp2_scrn_reduction_y_set(screens[i],(fix16_t)0x10000);
    }
    regs->bkta=PUNISHER_SCREEN_BACK>>1;
    vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);
    vdp2_sync();vdp2_sync_wait();
    /* Colour memory has its 2048 entries only once mode 1 is in the register. */
    for(i=0;i<0x40000;i++)VRAM2[i]=0;
    for(i=0;i<2048;i++)CRAM[i]=0;
    for(i=0;i<512;i++)VRAM1[CLUTS/2+i]=0;
    list_begin(VRAM1+LIST_A/2);list_begin(VRAM1+LIST_B/2);list_in_use=0;
    VRAM1[1]=LIST_A/8;VRAM1[10]=351;VRAM1[11]=223;VRAM1[0]=0x1009;  /* clip, then jump to the list */
    VDP1_REG[1]=0;                      /* FBCR: erase and change every frame */
    VDP1_REG[2]=2;                      /* PTMR: draw at the start of every frame */
}
/* The picture in two parts, for the two processors: the sprite list is written into the list not in use (by whoever made
 * the picture, as soon as it is made), and the planes are set and the lists exchanged by the master. */
void punisher_screen_planes(const PunisherVideoFrame *f)
{
    static const vdp2_scrn_t screens[4]={VDP2_SCRN_NBG0,VDP2_SCRN_NBG1,VDP2_SCRN_NBG2,VDP2_SCRN_NBG3};
    vdp2_ioregs_t *regs=vdp2_regs_get();unsigned i,j,mask=0,line=0;
    for(i=0;i<4;i++){
        const PunisherVideoPlane *p=&f->plane[i];
        vdp2_scrn_cell_format_t format={.scroll_screen=screens[i],.ccc=VDP2_SCRN_CCC_PALETTE_16,
            .char_size=p->char_2x2?VDP2_SCRN_CHAR_SIZE_2X2:VDP2_SCRN_CHAR_SIZE_1X1,.pnd_size=2,
            .aux_mode=VDP2_SCRN_AUX_MODE_0,
            .plane_size=p->plane_2x2?VDP2_SCRN_PLANE_SIZE_2X2:VDP2_SCRN_PLANE_SIZE_1X1,
            .cpd_base=0,.palette_base=0};
        vdp2_scrn_normal_map_t map;
        if(!p->enabled)continue;
        mask|=1u<<i;
        /* Offsets inside video memory: libyaul keeps only the low bits. */
        for(j=0;j<4;j++)map.base_addr[j]=p->plane[j];
        vdp2_scrn_cell_format_set(&format,&map);
        vdp2_scrn_scroll_x_set(screens[i],(fix16_t)((uint32_t)p->scroll_x<<16));
        vdp2_scrn_scroll_y_set(screens[i],(fix16_t)((uint32_t)p->scroll_y<<16));
        vdp2_scrn_priority_set(screens[i],p->priority);
        if(p->line_scroll&&i<2)line|=i?0x0200u:0x0002u;
    }
    regs->scrctl=(uint16_t)line;
    regs->lsta0u=regs->lsta1u=(uint16_t)(PUNISHER_VIDEO_LINES>>17);
    regs->lsta0l=regs->lsta1l=(uint16_t)((PUNISHER_VIDEO_LINES>>1)&0xffffu);
    for(i=0;i<8;i++)vdp2_sprite_priority_set(i,f->sprite_priority);
    VRAM2[PUNISHER_SCREEN_BACK/2]=(uint16_t)(f->back&0x7fffu);
    vdp2_scrn_display_set((vdp2_scrn_disp_t)mask);
    vdp2_tvmd_display_set();
    vdp2_sync();
    list_in_use^=1;
    VRAM1[1]=(uint16_t)((list_in_use?LIST_B:LIST_A)/8);
}
void punisher_screen_sprites(const PunisherVideoFrame *f)
{
    unsigned i,in_use=*(volatile unsigned *)(0x20000000u|(uintptr_t)&list_in_use);volatile uint16_t *c;   /* as the master left it: not this processor's cached copy */
    c=VRAM1+(in_use?LIST_A:LIST_B)/2+16;
    for(i=0;i<f->sprites;i++,c+=16){
        const PunisherVideoSprite *s=&f->sprite[i];
        c[0]=(uint16_t)((s->flip_x?0x10u:0)|(s->flip_y?0x20u:0));   /* normal sprite */
        c[2]=0x0088;                    /* 16-colour table, no end codes, pen 0 transparent */
        c[3]=(uint16_t)((CLUTS+s->palette*32u)/8);
        c[4]=(uint16_t)((TEXTURES+s->slot*128u)/8);
        c[5]=0x0210;                    /* 16x16 */
        c[6]=(uint16_t)s->x;c[7]=(uint16_t)s->y;
    }
    c[0]=0x8000;
}
void punisher_screen_present(const PunisherVideoFrame *f){punisher_screen_sprites(f);punisher_screen_planes(f);}
/* The loading screen: `columns` cells of text in two rows (top row first), centred (or, with corner, at the bottom right), on black, nothing else shown.
 * It takes cell 0 (blank) and the last cells of video memory, 16 KiB of names at LOADING_NAMES and colour group 127: the caller starts the
 * picture plan again afterwards (punisher_video_init), which rewrites all it shows. Returns once it is on screen. */
#define LOADING_NAMES 0x70000u
void punisher_screen_loading(const uint8_t *cells,unsigned columns,const uint16_t *colours,int corner)
{
    vdp2_ioregs_t *regs=vdp2_regs_get();unsigned i,row,first;volatile uint16_t *names=VRAM2+LOADING_NAMES/2,*c;
    vdp2_scrn_cell_format_t format={.scroll_screen=VDP2_SCRN_NBG0,.ccc=VDP2_SCRN_CCC_PALETTE_16,.char_size=VDP2_SCRN_CHAR_SIZE_1X1,.pnd_size=2,
        .aux_mode=VDP2_SCRN_AUX_MODE_0,.plane_size=VDP2_SCRN_PLANE_SIZE_1X1,.cpd_base=0,.palette_base=0};
    vdp2_scrn_normal_map_t map;
    if(columns>44u)columns=44u;
    for(i=0;i<16;i++)VRAM2[i]=0;                                             /* cell 0: blank */
    first=8192u-columns*2u;                                                  /* the last cells: the plan fills from the first ones */
    for(i=0;i<columns*2u*16u;i++)VRAM2[first*16u+i]=(uint16_t)((cells[i*2]<<8)|cells[i*2+1]);
    for(i=0;i<64u*64u;i++){names[i*2u]=127u;names[i*2u+1u]=0;}             /* blank, in the screen's own colour group: its colour 0 is black */
    for(row=0;row<2;row++)for(i=0;i<columns;i++){
        volatile uint16_t *name=names+(((corner?24u:13u)+row)*64u+i)*2u;
        name[0]=127u;name[1]=(uint16_t)(first+row*columns+i);                 /* colour group 127, cell */
    }
    for(i=0;i<16;i++){cram_copy[2032+i]=colours[i];CRAM[2032+i]=colours[i];}
    /* no sprites: the list not in use ends at once */
    c=VRAM1+(list_in_use?LIST_A:LIST_B)/2+16;c[0]=0x8000;list_in_use^=1;VRAM1[1]=(uint16_t)((list_in_use?LIST_B:LIST_A)/8);
    for(i=0;i<4;i++)map.base_addr[i]=LOADING_NAMES;
    vdp2_scrn_cell_format_set(&format,&map);
    vdp2_scrn_scroll_x_set(VDP2_SCRN_NBG0,(fix16_t)((uint32_t)((512u-(corner?352u-16u-columns*8u:(352u-columns*8u)/2u))&511u)<<16));
    vdp2_scrn_scroll_y_set(VDP2_SCRN_NBG0,0);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG0,7);
    regs->scrctl=0;
    VRAM2[PUNISHER_SCREEN_BACK/2]=0;
    vdp2_scrn_display_set(VDP2_SCRN_DISP_NBG0);
    vdp2_tvmd_display_set();
    vdp2_sync();vdp2_sync_wait();
}
/* 3x5 hexadecimal digits, one bit per pixel, top row first. */
static const uint16_t font[16]={
    0x7b6f,0x2c97,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,
    0x7bef,0x7bcf,0x7bed,0x6bae,0x7927,0x6b6e,0x79e7,0x79e4};
static volatile uint16_t *box(volatile uint16_t *c,int x,int y,int w,int h,unsigned colour)
{
    c[0]=0x0004;c[2]=0x00c0;c[3]=(uint16_t)colour;       /* polygon, direct colour */
    c[6]=c[12]=(uint16_t)x;c[8]=c[10]=(uint16_t)(x+w-1);
    c[7]=c[9]=(uint16_t)y;c[11]=c[13]=(uint16_t)(y+h-1);
    return c+16;
}
void punisher_screen_report(const uint32_t *values,unsigned count)
{
    volatile uint16_t *c=VRAM1+(list_in_use?LIST_A:LIST_B)/2+16,*prisa=(volatile uint16_t *)0x25f800f0u;
    unsigned row,d,y,x,i;
    if(count>5)count=5;
    c=box(c,116,60,120,(int)(count*20+12),0x8000);
    for(row=0;row<count;row++)for(d=0;d<8;d++){
        uint16_t glyph=font[(values[row]>>((7-d)*4))&15];
        for(y=0;y<5;y++)for(x=0;x<3;x++)
            if(glyph&(1u<<(14-y*3-x)))c=box(c,(int)(128+d*12+x*3),(int)(68+row*20+y*3),3,3,0xffff);
    }
    c[0]=0x8000;
    list_in_use^=1;
    VRAM1[1]=(uint16_t)((list_in_use?LIST_B:LIST_A)/8);
    /* Above every plane, with or without libyaul's next commit. */
    for(i=0;i<8;i++)vdp2_sprite_priority_set(i,7);
    for(i=0;i<4;i++)prisa[i]=0x0707;
}