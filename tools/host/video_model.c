/* PC model of the Saturn side of saturn/punisher_video.c: VDP2 video
 * memory, colour RAM, VDP1 textures and colour tables as plain arrays, and
 * a rasteriser that follows the documented VDP2 addressing (pages, planes,
 * 1x1 or 2x2 characters, two-word pattern names, line scroll, priorities)
 * and VDP1 16-colour lookup-table sprites. The plan runs at every
 * interrupt (it is incremental); every Nth picture is rasterised and
 * compared with the arcade reference (picture.c), cropped to 352 columns,
 * in 15-bit colour. A model, not the console: emulator runs come later. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_video.h"
#include "punisher_gfx_store.h"
enum { TILES=4094 };
static PunisherVideo video;static PunisherVideoFrame frame;
static uint16_t vram2[0x40000],cram[2048],textures[TILES*64],cluts[512],sprite_buffer[224][352];
static const uint8_t *raw_graphics;static PunisherGfxStore store;static int packed;
static unsigned every,sprite_tiles=TILES;
static struct{
    unsigned frames,compared,different_frames,first_different,error[5],first_error[5];
    unsigned long long different_pixels,names,elements,tiles,colours;
    unsigned cell_flushes,sprite_flushes,most_cells,most_tiles_resident,most_sprites,dropped;
    unsigned decode_frames,most_decodes,decode_histogram[5];
}s;
static unsigned fetch_picture;
static const uint8_t *get(void *context,uint32_t offset)
{
    /* PUNISHER_GFX_LOG=FILE: one line per fetch, "picture offset" (study of decoding ahead). */
    static FILE *log;static int asked;
    if(!asked){const char *path=getenv("PUNISHER_GFX_LOG");asked=1;if(path)log=fopen(path,"w");}
    if(log)fprintf(log,"%u %x\n",fetch_picture,(unsigned)offset);
    (void)context;return packed?punisher_gfx_store_get(&store,offset):offset<0x400000u?raw_graphics+offset:0;
}
static unsigned char *load(const char *path)
{FILE *f=fopen(path,"rb");long size;unsigned char *p;if(!f)return 0;fseek(f,0,SEEK_END);size=ftell(f);fseek(f,0,SEEK_SET);p=malloc((size_t)size);if(!p||fread(p,1,(size_t)size,f)!=(size_t)size)return 0;fclose(f);return p;}
int video_model_begin(const uint8_t *graphics,const char *pack,unsigned slots,unsigned compare_every,unsigned tiles)
{
    raw_graphics=graphics;every=compare_every?compare_every:1;
    if(tiles&&tiles<=TILES)sprite_tiles=tiles;
    if(pack){
        unsigned char *image=load(pack);
        if(!image||punisher_gfx_store_init(&store,image,malloc((size_t)slots*8192),slots,malloc(65536)))return -1;
        packed=1;
    }
    return punisher_video_init(&video,vram2,cram,textures,cluts,sprite_tiles,get,0);
}
static unsigned nibble(const uint16_t *words,unsigned byte,unsigned odd)
{unsigned value=words[byte/2];value=byte&1?value&0xff:value>>8;return odd?value&15:value>>4;}
static void rasterise(void)
{
    unsigned n,x,y;
    memset(sprite_buffer,0,sizeof sprite_buffer);
    for(n=0;n<frame.sprites;n++){
        const PunisherVideoSprite *t=&frame.sprite[n];unsigned row,col;
        for(row=0;row<16;row++)for(col=0;col<16;col++){
            int px=t->x+(int)col,py=t->y+(int)row;unsigned sx=t->flip_x?15-col:col,sy=t->flip_y?15-row:row,pen;
            if(px<0||px>=352||py<0||py>=224)continue;
            pen=nibble(textures+t->slot*64u,sy*8+sx/2,sx&1);
            if(pen)sprite_buffer[py][px]=cluts[t->palette*16u+pen];
        }
    }
    for(y=0;y<224;y++)for(x=0;x<352;x++){
        unsigned best=0,colour=frame.back&0x7fffu;
        if(sprite_buffer[y][x]&0x8000u){best=frame.sprite_priority;colour=sprite_buffer[y][x]&0x7fffu;}
        for(n=0;n<4;n++){
            const PunisherVideoPlane *p=&frame.plane[n];
            unsigned wx,wy,width,index,page,columns,size,entry,u,w,pen;uint32_t at,name;
            if(!p->enabled||p->priority<=best)continue;
            wx=x+p->scroll_x+(p->line_scroll?vram2[(PUNISHER_VIDEO_LINES+y*4)/2]&0x7ffu:0);wy=y+p->scroll_y;
            width=p->plane_2x2?1024:512;wx&=width*2-1;wy&=width*2-1;
            index=(wy/width)*2+wx/width;wx%=width;wy%=width;
            page=(wy/512)*(p->plane_2x2?2:1)+wx/512;wx%=512;wy%=512;
            size=p->char_2x2?16:8;columns=512/size;entry=(wy/size)*columns+wx/size;
            at=p->plane[index]+page*(p->char_2x2?0x1000u:0x4000u)+entry*4;
            name=((uint32_t)vram2[at/2]<<16)|vram2[at/2+1];
            u=wx%size;w=wy%size;
            if(name&0x40000000u)u=size-1-u;
            if(name&0x80000000u)w=size-1-w;
            pen=nibble(vram2,((name&0x7fffu)+(p->char_2x2?(w>>3)*2+(u>>3):0))*32u+(w&7)*4+(u&7)/2,u&1);
            if(pen){best=p->priority;colour=cram[((name>>16)&0x7fu)*16u+pen]&0x7fffu;}
        }
        sprite_buffer[y][x]=(uint16_t)colour;
    }
}
static void save(const char *path,int reference,const uint8_t *rgb)
{
    FILE *f=fopen(path,"wb");unsigned x,y;
    if(!f)return;
    fprintf(f,"P6\n352 224\n255\n");
    for(y=0;y<224;y++)for(x=0;x<352;x++){
        unsigned char c[3];
        if(reference){c[0]=rgb[(y*384+x+16)*3]&0xf8;c[1]=rgb[(y*384+x+16)*3+1]&0xf8;c[2]=rgb[(y*384+x+16)*3+2]&0xf8;}
        else{unsigned v=sprite_buffer[y][x];c[0]=(unsigned char)((v&31)<<3);c[1]=(unsigned char)(((v>>5)&31)<<3);c[2]=(unsigned char)(((v>>10)&31)<<3);}
        fwrite(c,1,3,f);
    }
    fclose(f);
}
/* reference: 384x224 RGB of the arcade picture for this interrupt, or 0 to
 * run the plan without comparing. */
void video_model_frame(unsigned irq,const uint8_t *video_ram,const uint16_t *regs,const uint8_t *objects,
    const uint8_t *palette,const uint8_t *(*reference)(const uint8_t *,const uint16_t *),const char *folder)
{
    /* PUNISHER_VIDEO_LATCH=1: through the latch, as the console does with its second processor. The mirror
     * is filled with rubbish before every latch, so an entry read without having been copied shows. */
    static int latched=-1;static PunisherVideoLatch latch;
    unsigned before=store.misses,decodes;int rc;
    if(latched<0){const char *e=getenv("PUNISHER_VIDEO_LATCH");latched=e&&*e=='1';}
    fetch_picture++;
    if(latched&&palette){
        unsigned page;
        for(page=0;page<6;page++)punisher_video_palette(&video,palette+page*0x400u,page);
        memset(latch.entries,0x5a,sizeof latch.entries);memset(latch.colours,0x5a,sizeof latch.colours);
        punisher_video_latch(&video,video_ram,regs,objects,&latch);
        rc=punisher_video_update_latched(&video,&latch,&frame);
    }else rc=punisher_video_update(&video,video_ram,regs,objects,palette,&frame);
    s.frames++;
    if(rc){rc=-rc;if(rc>4)rc=4;if(!s.error[rc]++)s.first_error[rc]=irq;return;}
    s.names+=frame.names_written;s.elements+=frame.elements_fetched;s.tiles+=frame.tiles_fetched;s.colours+=frame.colours_written;
    s.cell_flushes+=frame.cell_flushes;s.sprite_flushes+=frame.sprite_flushes;s.dropped+=frame.dropped_tiles;
    if(getenv("PUNISHER_VIDEO_BUSY")&&(frame.cell_flushes||frame.sprite_flushes||frame.elements_fetched+frame.tiles_fetched>=(unsigned)atoi(getenv("PUNISHER_VIDEO_BUSY"))))   /* heavy pictures, one line each */
        fprintf(stderr,"busy irq %u cell_flushes %u sprite_flushes %u elements %u tiles %u names %u decodes %u\n",irq,frame.cell_flushes,frame.sprite_flushes,frame.elements_fetched,frame.tiles_fetched,frame.names_written,store.misses-before);
    if(video.cell_next>s.most_cells)s.most_cells=video.cell_next;
    if(video.sprite_next>s.most_tiles_resident)s.most_tiles_resident=video.sprite_next;
    if(frame.sprites>s.most_sprites)s.most_sprites=frame.sprites;
    decodes=store.misses-before;
    if(decodes){s.decode_frames++;if(decodes>s.most_decodes)s.most_decodes=decodes;}
    s.decode_histogram[!decodes?0:decodes<=2?1:decodes<=6?2:decodes<=20?3:4]++;
    if(irq%every==0&&reference){
        const uint8_t *rgb=reference(video_ram,regs);unsigned x,y,different=0;
        rasterise();s.compared++;
        for(y=0;y<224;y++)for(x=0;x<352;x++){
            const uint8_t *c=rgb+(y*384+x+16)*3;
            if((unsigned)((c[0]>>3)|((c[1]>>3)<<5)|((c[2]>>3)<<10))!=sprite_buffer[y][x])different++;
        }
        if(different){
            if(!s.different_frames++){
                s.first_different=irq;
                if(folder){char path[600];snprintf(path,sizeof path,"%s/model-%05u.ppm",folder,irq);save(path,0,0);
                    snprintf(path,sizeof path,"%s/arcade-%05u.ppm",folder,irq);save(path,1,rgb);}
            }
            s.different_pixels+=different;
        }
    }
}
void video_model_end(void)
{
    unsigned i;
    printf("{\"video_model\":{\"interrupts\":%u,\"pictures_compared\":%u,\"different_pictures\":%u,\"different_pixels\":%llu,\"first_different_irq\":%d,",
        s.frames,s.compared,s.different_frames,s.different_pixels,s.different_frames?(int)s.first_different:-1);
    printf("\"plan_errors_1_to_4\":[%u,%u,%u,%u],\"first_error_irq\":[%d,%d,%d,%d],",s.error[1],s.error[2],s.error[3],s.error[4],
        s.error[1]?(int)s.first_error[1]:-1,s.error[2]?(int)s.first_error[2]:-1,s.error[3]?(int)s.first_error[3]:-1,s.error[4]?(int)s.first_error[4]:-1);
    printf("\"map_names_written\":%llu,\"background_elements_fetched\":%llu,\"sprite_tiles_fetched\":%llu,\"colours_written\":%llu,",s.names,s.elements,s.tiles,s.colours);
    printf("\"cell_flushes\":%u,\"sprite_flushes\":%u,\"most_cells_resident\":%u,\"of_cells\":%u,\"most_sprite_tiles_resident\":%u,\"of_tiles\":%u,\"most_sprites_in_a_picture\":%u,\"dropped_tiles\":%u",
        s.cell_flushes,s.sprite_flushes,s.most_cells,(unsigned)PUNISHER_VIDEO_CELL_COUNT,s.most_tiles_resident,sprite_tiles,s.most_sprites,s.dropped);
    if(packed){
        printf(",\"store\":{\"slots\":%u,\"decodes\":%u,\"pictures_with_decodes\":%u,\"most_in_a_picture\":%u,\"pictures_by_decodes_0_1to2_3to6_7to20_more\":[",store.slots,store.misses,s.decode_frames,s.most_decodes);
        for(i=0;i<5;i++)printf("%s%u",i?",":"",s.decode_histogram[i]);
        printf("],\"failures\":%u}",store.failures);
    }
    printf("}}\n");
}
