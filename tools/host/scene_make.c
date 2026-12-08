/* A still background for the menus of the Saturn version, from one moment of
 * the game: the picture latch (saturn/punisher_video.h, PunisherVideoLatch)
 * of a graphics-memory dump, as the SH-2 holds it in memory.
 *
 *   scene_make DUMP GFX.BIN OUT.scene PREVIEW.rgb [edit]...
 *
 * DUMP: punisher_host --gfx-out (192 KiB of graphics memory + 64 registers).
 * Edits, applied to a copy of the dump before the latch is taken:
 *   off=L            layer L (0 scroll 1, 1 scroll 2, 2 scroll 3) not shown
 *   blank=L          every entry of the map of layer L becomes its most common one
 *   noobj            empty object list
 *   signs=DUMP       scroll 1 entries with the big letters (tiles D80-E5F) copied from another dump
 *   codes=X,Y,ATTR,FIRST,COUNT   scroll 1 cells from screen cell X,Y: tiles FIRST.. (hex), attribute ATTR (hex)
 *   text=X,Y,ATTR,STRING         scroll 1 cells with the 8x8 font (tile = ASCII)
 *   hudfit                       the status display moved in for 352 pixels (saturn/punisher_hudfit.c)
 *   menu=SCREEN,ROW              what saturn/punisher_menu.c draws (0 main, 1 options 1, 2 options 2, 3 stage select; selected row)
 * The menu program writes its own text into the latch on the console; text=
 * and codes= are for looking at fonts and layouts in the preview.
 * PREVIEW.rgb: 384x224 RGB of the arcade reference renderer for the edited dump.
 * Prints the scroll 1 geometry (cells per row, rows, blank entry) the menu needs.
 * The scene holds game graphics data: private, it goes in work/. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_video.h"
#include "cpsdash_scroll.h"
#include "cpsdash_objects.h"
#include "punisher_menu.h"
#include "punisher_hudfit.h"
static _Alignas(4) uint8_t video[0x30000],palette[6144];static uint16_t regs[64];static uint8_t *gfx,objects[0x800],rgb[224*384*3];
static uint16_t sprite[224][384];static CpsDashTile tiles[4096];static PunisherVideo plan;static PunisherVideoLatch latch;
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
static uint32_t map_at(unsigned layer){return (((uint32_t)regs[1+layer]<<8)&~0x3fffu)&0x3ffffu;}
static uint8_t *cell(unsigned x,unsigned y)
{
    unsigned col=((((80+regs[6])&511)>>3)+x)&63,tr=((((16+regs[7])&511)>>3)+y)&63;
    return video+map_at(0)+4u*((tr&31)+((tr&32)<<6))+col*128u;
}
static void put(unsigned x,unsigned y,unsigned code,unsigned attr){uint8_t *c=cell(x,y);c[0]=code>>8;c[1]=code;c[2]=attr>>8;c[3]=attr;}
static void colour(unsigned index,uint8_t *out)
{
    unsigned raw=(unsigned)palette[index*2]<<8|palette[index*2+1],bright=0x0f+((raw>>12)<<1);
    out[0]=(uint8_t)(((raw>>8)&15)*0x11*bright/0x2d);out[1]=(uint8_t)(((raw>>4)&15)*0x11*bright/0x2d);out[2]=(uint8_t)((raw&15)*0x11*bright/0x2d);
}
static void swap16(uint16_t *p,unsigned n){while(n--){*p=(uint16_t)(*p<<8|*p>>8);p++;}}
int main(int argc,char **argv)
{
    FILE *f;int i;unsigned n,x,y,page;uint32_t at,start,blank1=0;CpsDashDecode d;
    if(argc<5){fprintf(stderr,"usage: scene_make DUMP GFX OUT.scene PREVIEW.rgb [edit]...\n");return 2;}
    f=fopen(argv[1],"rb");if(!f||fread(video,1,sizeof video,f)!=sizeof video)return 1;
    for(n=0;n<64;n++){int h=fgetc(f),l=fgetc(f);regs[n]=(uint16_t)(h<<8|l);}fclose(f);
    gfx=malloc(0x400000);f=fopen(argv[2],"rb");if(!f||!gfx||fread(gfx,1,0x400000,f)!=0x400000)return 1;fclose(f);
    at=(((uint32_t)regs[0]<<8)&0x3ffffu)&~0x7ffu;memcpy(objects,video+at,0x800);
    for(i=5;i<argc;i++){
        unsigned a,b,c,e,g;char s[200];
        if(sscanf(argv[i],"off=%u",&a)==1){static const unsigned enable[3]={4,2,32};regs[32+0x12/2]&=(uint16_t)~enable[a];}
        else if(sscanf(argv[i],"blank=%u",&a)==1){
            uint8_t *map=video+map_at(a);unsigned best=0,count,k,m;uint32_t common=0;
            for(k=0;k<4096;k+=37){uint32_t v;memcpy(&v,map+k*4,4);for(count=0,m=0;m<4096;m++)count+=!memcmp(&v,map+m*4,4);if(count>best){best=count;common=v;}}
            for(k=0;k<4096;k++)memcpy(map+k*4,&common,4);
        }
        else if(!strncmp(argv[i],"signs=",6)){   /* the big 16x16 letters (tiles D80-E5F) of scroll 1 of another dump of the same screen */
            static uint8_t other[0x30000];FILE *o=fopen(argv[i]+6,"rb");unsigned k;uint8_t *map=video+map_at(0);
            if(!o||fread(other,1,sizeof other,o)!=sizeof other)return 1;fclose(o);
            for(k=0;k<4096;k++){unsigned code=(unsigned)other[map_at(0)+k*4]<<8|other[map_at(0)+k*4+1];if(code>=0xd80u&&code<0xe60u)memcpy(map+k*4,other+map_at(0)+k*4,4);}
        }
        else if(!strcmp(argv[i],"noobj")){memset(objects,0,sizeof objects);objects[6]=0xff;}
        else if(sscanf(argv[i],"codes=%u,%u,%x,%x,%u",&a,&b,&c,&e,&g)==5){for(n=0;n<g;n++)put(a+n,b,e+n,c);}
        else if(sscanf(argv[i],"text=%u,%u,%x,%199[^\n]",&a,&b,&c,s)==4){for(n=0;s[n];n++)put(a+n,b,(unsigned char)s[n],c);}
        else if(sscanf(argv[i],"menu=%u,%u",&a,&b)==2){   /* the menu program's own drawing: screen, row */
            static uint32_t grid[44*28];PunisherMenu m;PunisherSettings s;uint32_t blank;unsigned k;
            memcpy(&blank,cell(43,27),4);blank=(blank&255u)<<24|(blank>>8&255u)<<16|(blank>>16&255u)<<8|blank>>24;
            for(k=0;k<44*28;k++){const uint8_t *c=cell(k%44,k/44);grid[k]=(uint32_t)c[0]<<24|c[1]<<16|c[2]<<8|c[3];}
            punisher_settings_default(&s);punisher_menu_open(&m,&s,1);m.screen=(uint8_t)a;m.row=(uint8_t)b;punisher_menu_draw(&m,grid,44,28,blank);
            for(k=0;k<44*28;k++)put(k%44,k/44,grid[k]>>16,grid[k]&0xffffu);
        }
        else if(!strcmp(argv[i],"hudfit")){   /* saturn/punisher_hudfit.c on the visible cells, written back to the dump: a preview */
            static uint32_t grid[44*28],left[56],right[56];unsigned k;
            for(k=0;k<44*28;k++){const uint8_t *c=cell(k%44,k/44);grid[k]=(uint32_t)c[0]<<24|c[1]<<16|c[2]<<8|c[3];}
            for(k=0;k<28;k++){const uint8_t *c=cell((unsigned)-1,k);left[k]=(uint32_t)c[0]<<24|c[1]<<16|c[2]<<8|c[3];c=cell(44,k);right[k]=(uint32_t)c[0]<<24|c[1]<<16|c[2]<<8|c[3];c=cell((unsigned)-2,k);left[28+k]=(uint32_t)c[0]<<24|c[1]<<16|c[2]<<8|c[3];c=cell(45,k);right[28+k]=(uint32_t)c[0]<<24|c[1]<<16|c[2]<<8|c[3];}
            if(getenv("HUD_SAY")){unsigned r,c;for(r=0;r<8;r++){printf("row %u: [%03x]",r,(unsigned)(left[r]>>16));for(c=0;c<24;c++)printf(" %03x",(unsigned)(grid[r*44+c]>>16));printf("\n");}}   /* study: the codes of the first rows */
            punisher_clear_fit(grid);
            punisher_hud_fit(grid,left,right);
            for(k=0;k<44*28;k++)put(k%44,k/44,grid[k]>>16,grid[k]&0xffffu);
        }
        else if(!strncmp(argv[i],"select=",7)||!strcmp(argv[i],"profile")){   /* saturn/punisher_hudfit.c: the signs of the player select screen (select=LEFT,RIGHT,SWAP), the profile pages */
            static uint32_t grid[44*28];unsigned k,l=0,r=0,w=0;
            for(k=0;k<44*28;k++){const uint8_t *c=cell(k%44,k/44);grid[k]=(uint32_t)c[0]<<24|c[1]<<16|c[2]<<8|c[3];}
            if(argv[i][0]=='p')punisher_profile_fit(grid,0);
            else{sscanf(argv[i]+7,"%u,%u,%u",&l,&r,&w);punisher_select_fit(grid,l,r,(int)w);}
            for(k=0;k<44*28;k++)put(k%44,k/44,grid[k]>>16,grid[k]&0xffffu);
        }
        else{fprintf(stderr,"unknown edit %s\n",argv[i]);return 2;}
    }
    /* Palette as the board copies it (picture.c). */
    start=(((uint32_t)regs[5]<<8)&0x3ffffu)&~0x3ffu;at=start;
    for(page=0;page<6;page++){
        if(regs[32+0x0c/2]&(1u<<page)){if(at<=0x30000u-0x400u)memcpy(palette+page*0x400,video+at,0x400);at+=0x400;}else if(at!=start)at+=0x400;
    }
    /* Preview. */
    d=cpsdash_decode_objects(objects,0x800,mapper,0,tiles,4096);memset(sprite,0xff,sizeof sprite);
    for(n=d.visible_tiles>4096?4096:d.visible_tiles;n--;){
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
        if(cpsdash_background_line((const CpsDashVideoRam *)video,regs,y,mapper,0,gfx,0x400000,background,front))for(x=0;x<384;x++){background[x]=0xbff;front[x]=0;}
        for(x=0;x<384;x++)colour(sprite[y][x]!=0xffff&&!front[x]?sprite[y][x]:background[x],rgb+(y*384+x)*3);
    }
    f=fopen(argv[4],"wb");if(!f)return 1;fwrite(rgb,1,sizeof rgb,f);fclose(f);
    /* The latch, then in the byte order of the SH-2 (the copied game memory already is). */
    for(page=0;page<6;page++)punisher_video_palette(&plan,palette+page*0x400,page);
    punisher_video_latch(&plan,video,regs,objects,&latch);
    memcpy(&blank1,cell(0,0),4);
    {unsigned cells=latch.map_first[1]-latch.map_first[0],per=0,rows=0,r,c;
     for(c=44;c<=46;c++)for(r=28;r<=29;r++)if(c*r==cells){per=c;rows=r;}
     printf("{\"scroll1_cells\":%u,\"per_row\":%u,\"rows\":%u,\"scroll1_valid\":%u,\"first\":[%u,%u,%u],\"bytes\":%u,\"control\":\"%04x\"}\n",
        cells,per,rows,latch.map_valid[0],latch.map_first[0],latch.map_first[1],latch.map_first[2],(unsigned)sizeof latch,regs[32+0x12/2]);}
    swap16(latch.regs,64);swap16(latch.line_x,224);swap16(&latch.back_raw,1);swap16(latch.map_first,3);
    for(n=0;n<6;n++)latch.marks[n]=0xffffffffu;
    f=fopen(argv[3],"wb");if(!f)return 1;fwrite(&latch,1,sizeof latch,f);fclose(f);
    return 0;
}
