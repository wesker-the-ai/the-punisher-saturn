#include "punisher_bg_banks.h"
#include "punisher_cache.h"
static uint16_t raw_word(const CpsDashPaletteLatch *p,unsigned index)
{return (uint16_t)(((unsigned)p->bytes[index*2]<<8)|p->bytes[index*2+1]);}
void punisher_bg_init(PunisherBgBanks *p)
{if(p){p->active=PUNISHER_BG_NONE;p->ready=PUNISHER_BG_NONE;p->serial=0;p->ready_serial=0;p->submitted=0;}}
int punisher_bg_layout(unsigned bank,PunisherBgLayout *out)
{
    unsigned i;uint32_t base;
    if(bank>1||!out)return -1;
    base=0x25e00000u+bank*0x40000u;out->characters=base;
    for(i=0;i<4;i++)out->maps[i]=base+0x20000u+i*0x4000u;
    out->lines=base+0x10000u;out->back=base+0x107feu;return 0;
}
int punisher_bg_next(const PunisherBgBanks *p,unsigned *bank)
{
    if(!p||!bank||p->active>2||p->ready!=PUNISHER_BG_NONE)return -1;
    *bank=p->active==0?1:0;return 0;
}
int punisher_bg_stage(PunisherBgBanks *p,unsigned bank,const PunisherCellCache *c,
    const uint32_t maps[4][PUNISHER_BG_MAP_WORDS],const uint32_t lines[224],
    const CpsDashPaletteLatch *palette,PunisherBgCopy16 copy,void *context,uint32_t *ticket)
{
    PunisherBgLayout layout;unsigned next,i,j,base;
    if(!p||!c||!maps||!lines||!palette||!palette->transfers||!copy||!ticket||
       punisher_bg_next(p,&next)||bank!=next||punisher_bg_layout(bank,&layout)||
       !c->capacity||c->capacity>2048||!c->count||c->count>c->capacity||
       c->char_base!=bank*0x40000u)return -1;
    for(i=0;i<32;i++)if(c->pixels[0][i])return -1;
    base=c->char_base>>5;
    for(i=0;i<4;i++)for(j=0;j<PUNISHER_BG_MAP_WORDS;j++){
        uint32_t name=maps[i][j],character=name&0x7fff;
        if((name&0x3f808000u)||((name>>16)&127)>=96||character<base||character>=base+c->count)return -1;
    }
    /* Global CRAM is not double-buffered: retain a private CPU snapshot for
     * the later safe-window commit, after all inactive VRAM writes finish. */
    for(i=0;i<PUNISHER_BG_COLORS;i++){
        unsigned bank_color=i/16,stored=i&15,original=(stored+15)&15;
        p->palette[i]=(uint16_t)(punisher_palette_rgb555(raw_word(palette,(bank_color+32)*16+original))&0x7fff);
    }
    p->back=punisher_palette_rgb555(raw_word(palette,0xbff));
    for(i=0;i<c->count*16;i++){
        const uint8_t *bytes=(const uint8_t *)c->pixels;
        uint16_t value=(uint16_t)(((unsigned)bytes[i*2]<<8)|bytes[i*2+1]);
        if(copy(context,layout.characters+i*2,value))return -2;
    }
    for(i=0;i<4;i++)for(j=0;j<PUNISHER_BG_MAP_WORDS;j++){
        uint32_t value=maps[i][j],address=layout.maps[i]+j*4;
        if(copy(context,address,(uint16_t)(value>>16))||copy(context,address+2,(uint16_t)value))return -2;
    }
    for(i=0;i<224;i++)if(copy(context,layout.lines+i*4,(uint16_t)(lines[i]>>16))||
        copy(context,layout.lines+i*4+2,(uint16_t)lines[i]))return -2;
    if(copy(context,layout.back,p->back))return -2;
    p->serial++;if(!p->serial)p->serial++;
    p->ready=bank;p->ready_serial=p->serial;*ticket=p->serial;return 0;
}
int punisher_bg_cancel(PunisherBgBanks *p,uint32_t ticket)
{
    if(!p||p->ready>1||!ticket||ticket!=p->ready_serial)return -1;
    p->ready=PUNISHER_BG_NONE;p->ready_serial=0;return 0;
}
int punisher_bg_commit(PunisherBgBanks *p,uint32_t ticket,PunisherBgWaitSafe wait,
    PunisherBgStore16 store,PunisherBgSelect select,void *context)
{
    unsigned i;
    if(!p||p->ready>1||p->ready==p->active||!ticket||ticket!=p->ready_serial||!wait||!store||!select)return -1;
    wait(context);
    for(i=0;i<PUNISHER_BG_COLORS;i++)store(context,0x25f00000u+i*2,p->palette[i]);
    select(context,p->ready);p->active=p->ready;p->ready=PUNISHER_BG_NONE;p->ready_serial=0;p->submitted++;return 0;
}
int punisher_bg_copy16_hardware(void *context,uint32_t address,uint16_t value)
{(void)context;*(volatile uint16_t *)(uintptr_t)address=value;return 0;}
void punisher_bg_store16_hardware(void *context,uint32_t address,uint16_t value)
{(void)context;*(volatile uint16_t *)(uintptr_t)address=value;}
