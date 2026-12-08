/* Complete arcade picture on PC, from the state of a verified run: the
 * reference the Saturn output is compared with, itself compared with MAME
 * snapshots (tools/picture_compare.py). Any layer order.
 *
 * What the board shows at vertical blank N:
 *  - scroll maps, scroll positions and layer control as they are then;
 *  - the object list copied at vertical blank N-1;
 *  - the palette copied when the game last wrote the palette base register.
 * Backgrounds come from saturn/cpsdash_scroll.c, objects from
 * saturn/cpsdash_objects.c. Output: 384x224, 3 bytes per pixel. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpsdash_scroll.h"
#include "cpsdash_objects.h"
static uint8_t *gfx,objects[0x800],rgb[224*384*3];static _Alignas(4) uint8_t palette[6144];
static uint16_t sprite[224][384];static CpsDashTile tiles[4096];
static const char *folder;static unsigned every;
static unsigned range_from=1,range_to=0;   /* environment PICTURE_RANGE=from:to: every interrupt in that range is written too */
/* Saturn plan model (video_model.c), run from here because it needs the
 * same copied objects and palette. */
int video_model_begin(const uint8_t *graphics,const char *pack,unsigned slots,unsigned compare_every,unsigned tiles);
void video_model_frame(unsigned irq,const uint8_t *video_ram,const uint16_t *regs,const uint8_t *objects,
    const uint8_t *palette,const uint8_t *(*reference)(const uint8_t *,const uint16_t *),const char *folder);
static int model;
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
int picture_begin(const char *graphics,const char *out_folder,unsigned snap)
{
    FILE *f=fopen(graphics,"rb");
    if(!f)return -1;
    gfx=malloc(0x400000);
    if(!gfx||fread(gfx,1,0x400000,f)!=0x400000){fclose(f);return -1;}
    fclose(f);folder=out_folder;every=snap?snap:100;
    if(getenv("PICTURE_RANGE"))sscanf(getenv("PICTURE_RANGE"),"%u:%u",&range_from,&range_to);
    return 0;
}
/* The game wrote `base` to the palette base register; `control` is the
 * palette page control. Pages not selected are skipped in the source only
 * after the first copied page (as MAME's cps1_build_palette). */
void picture_palette(const uint8_t *video_ram,unsigned base,unsigned control)
{
    uint32_t start=(((uint32_t)base<<8)&0x3ffffu)&~0x3ffu,at=start;unsigned page;
    for(page=0;page<6;page++){
        if(control&(1u<<page)){
            if(at<=0x30000u-0x400u)memcpy(palette+page*0x400,video_ram+at,0x400);
            at+=0x400;
        }else if(at!=start)at+=0x400;
    }
}
static void colour(unsigned index,uint8_t *out)
{
    unsigned raw=(unsigned)palette[index*2]<<8|palette[index*2+1],bright=0x0f+((raw>>12)<<1);
    out[0]=(uint8_t)(((raw>>8)&15)*0x11*bright/0x2d);
    out[1]=(uint8_t)(((raw>>4)&15)*0x11*bright/0x2d);
    out[2]=(uint8_t)((raw&15)*0x11*bright/0x2d);
}
/* Returns 0, or -1 if the layer control is not one sprite slot. */
static int render(const uint8_t *video_ram,const uint16_t *regs)
{
    const CpsDashVideoRam *video=(const CpsDashVideoRam *)video_ram;
    CpsDashDecode d=cpsdash_decode_objects(objects,0x800,mapper,0,tiles,4096);
    unsigned y,x;size_t n;int bad=0;
    memset(sprite,0xff,sizeof sprite);
    for(n=d.visible_tiles>4096?4096:d.visible_tiles;n--;){          /* entry 0 ends on top */
        const CpsDashTile *t=tiles+n;const uint8_t *source=gfx+(t->code&32767u)*128u;unsigned row,col;
        for(row=0;row<16;row++){
            int py=t->y+(int)row;unsigned sy=t->flip_y?15-row:row;
            if(py<0||py>=224)continue;
            for(col=0;col<16;col++){
                int px=t->x+(int)col;unsigned sx=t->flip_x?15-col:col,value=source[sy*8+sx/2];
                value=sx&1?value&15:value>>4;
                if(px<0||px>=384||!value)continue;
                sprite[py][px]=(uint16_t)(t->palette*16u+((value+15)&15));
            }
        }
    }
    for(y=0;y<224;y++){
        uint16_t background[CPSDASH_SCROLL_WIDTH];uint8_t front[CPSDASH_SCROLL_WIDTH];
        if(cpsdash_background_line(video,regs,y,mapper,0,gfx,0x400000,background,front)){
            bad=-1;for(x=0;x<384;x++){background[x]=0xbff;front[x]=0;}
        }
        for(x=0;x<384;x++)colour(sprite[y][x]!=0xffff&&!front[x]?sprite[y][x]:background[x],rgb+(y*384+x)*3);
    }
    return bad;
}
static const uint8_t *reference(const uint8_t *video_ram,const uint16_t *regs){render(video_ram,regs);return rgb;}
int picture_model(const char *pack,unsigned slots,unsigned compare_every,unsigned tiles)
{model=1;return video_model_begin(gfx,pack,slots,compare_every,tiles);}
void picture_frame(unsigned irq,const uint8_t *video_ram,const uint16_t *regs)
{
    unsigned phase=(irq+82)%every;uint32_t at;
    if(model)video_model_frame(irq,video_ram,regs,objects,palette,reference,folder);
    if(folder&&(phase<=1||phase==every-1||(irq>=range_from&&irq<=range_to))){
        char path[600];FILE *f;int bad=render(video_ram,regs);
        snprintf(path,sizeof path,"%s/irq-%05u%s.rgb",folder,irq,bad?"-bad":"");
        f=fopen(path,"wb");
        if(f){fwrite(rgb,1,sizeof rgb,f);fclose(f);}
    }
    at=(((uint32_t)regs[0]<<8)&0x3ffffu)&~0x7ffu;
    if(at>0x30000u-0x800u)at=0x30000u-0x800u;
    memcpy(objects,video_ram+at,0x800);
}
