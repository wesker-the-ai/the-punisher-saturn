/* Runs the Saturn picture preparation of ISO 58 (saturn/punisher_maps.c,
 * punisher_cells.c, punisher_hud.c, cpsdash_objects.c) on PC at every
 * interrupt of a verified run, and reports where it holds and how much
 * video memory it asks for. Measurement only: nothing is drawn.
 *
 * Per interrupt:
 *  - background plan with an empty cell cache (cells one picture needs),
 *    plain and with the compact HUD;
 *  - the same with a cache kept between pictures and emptied when full, as
 *    saturn/game_main.c does (cells converted per picture);
 *  - visible object tiles and distinct non-blank ones (the per-picture
 *    sprite arena of ISO 58 holds 256);
 *  - 2 KiB graphics blocks behind the visible picture (column "blocks");
 *  - optional trace for tools/gfx_store_check.c of the blocks the ISO 58
 *    method reads from the graphics each picture: those of the cells it
 *    converts (kept cache) and of every distinct visible object tile. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_maps.h"
#include "cpsdash_objects.h"
static uint8_t *gfx;static FILE *rows,*trace;
static PunisherCellCache fresh,kept;static PunisherMaps maps;static PunisherMapWork work;
static CpsDashTile tiles[4096];static uint8_t seen[32768],block[2048],read_block[2048];
static struct{
    unsigned frames,plain_error[9],hud_error[9],first_plain[9],first_hud[9];
    unsigned most_cells,most_cells_at,cells_over[3];            /* >1024, >1536, >2047 */
    unsigned kept_resets,kept_converted,kept_most;
    unsigned most_visible,most_distinct,most_distinct_at,over_256,over_512_visible,object_overflow;
    unsigned most_blocks,most_blocks_at;
    unsigned modes,mode_value[64],mode_frames[64],mode_first[64],mode_error[64];
}s;
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
int video_check_begin(const char *graphics,const char *rows_path,const char *trace_path)
{
    FILE *f=fopen(graphics,"rb");
    if(!f)return -1;
    gfx=malloc(0x400000);
    if(!gfx||fread(gfx,1,0x400000,f)!=0x400000){fclose(f);return -1;}
    fclose(f);
    if(rows_path)rows=fopen(rows_path,"w");
    if(trace_path)trace=fopen(trace_path,"wb");
    if(rows)fprintf(rows,"irq plain hud cells converted visible distinct blocks control layers\n");
    return punisher_cells_init(&kept,2048,0);
}
static void mark_cells(const PunisherCellCache *c)
{
    unsigned i;
    for(i=1;i<c->count;i++)if(c->keys[i].stride)block[(c->keys[i].offset>>11)&2047]=1;
}
void video_check_frame(unsigned irq,const uint8_t *video_ram,const uint16_t *regs)
{
    const CpsDashVideoRam *video=(const CpsDashVideoRam *)video_ram;
    int plain,hud;unsigned cells=0,converted=0,i,distinct=0,blocks=0,control=regs[32+0x12/2],mode;
    uint32_t at=(((uint32_t)regs[0]<<8)&~0x7ffu)&0x3ffffu;CpsDashDecode d;
    memset(block,0,sizeof block);memset(read_block,0,sizeof read_block);
    punisher_cells_init(&fresh,2048,0);
    plain=-punisher_maps_build(&maps,&work,&fresh,video,regs,mapper,0,gfx,0x400000);
    if(!plain){cells=fresh.count-1;mark_cells(&fresh);}
    punisher_cells_init(&fresh,2048,0);
    hud=-punisher_maps_build_hud_safe(&maps,&work,&fresh,video,regs,mapper,0,gfx,0x400000);
    if(!plain){
        unsigned before=kept.misses,from=kept.count;
        if(punisher_maps_build(&maps,&work,&kept,video,regs,mapper,0,gfx,0x400000)){
            s.kept_resets++;punisher_cells_init(&kept,2048,0);before=0;from=1;
            punisher_maps_build(&maps,&work,&kept,video,regs,mapper,0,gfx,0x400000);
        }
        converted=kept.misses-before;s.kept_converted+=converted;
        for(i=from;i<kept.count;i++)if(kept.keys[i].stride)read_block[(kept.keys[i].offset>>11)&2047]=1;
        if(converted>s.kept_most)s.kept_most=converted;
    }
    if(at>0x30000-0x800)at=0x30000-0x800;
    d=cpsdash_decode_objects(video->bytes+at,0x800,mapper,0,tiles,4096);
    memset(seen,0,sizeof seen);
    for(i=0;i<d.visible_tiles&&i<4096;i++){
        unsigned code=tiles[i].code&32767u,j;const uint8_t *p=gfx+code*128u;
        if(seen[code])continue;
        seen[code]=1;
        for(j=0;j<128&&!p[j];j++){}
        read_block[(code*128u)>>11]=1;
        if(j<128){distinct++;block[(code*128u)>>11]=1;}
    }
    for(i=0;i<2048;i++)blocks+=block[i];
    if(trace){
        uint16_t n=0,k;
        for(k=0;k<2048;k++)n+=read_block[k];
        fwrite(&n,2,1,trace);
        for(k=0;k<2048;k++)if(read_block[k])fwrite(&k,2,1,trace);
    }
    /* ---- totals ---- */
    s.frames++;
    if(plain>8)plain=8;
    if(hud>8)hud=8;
    if(!s.plain_error[plain]++)s.first_plain[plain]=irq;
    if(!s.hud_error[hud]++)s.first_hud[hud]=irq;
    if(cells>s.most_cells){s.most_cells=cells;s.most_cells_at=irq;}
    if(cells>1024)s.cells_over[0]++;
    if(cells>1536)s.cells_over[1]++;
    if(cells>2047)s.cells_over[2]++;
    if(d.visible_tiles>s.most_visible)s.most_visible=(unsigned)d.visible_tiles;
    if(distinct>s.most_distinct){s.most_distinct=distinct;s.most_distinct_at=irq;}
    if(distinct>256)s.over_256++;
    if(d.visible_tiles>512)s.over_512_visible++;
    if(d.overflow)s.object_overflow++;
    if(blocks>s.most_blocks){s.most_blocks=blocks;s.most_blocks_at=irq;}
    mode=(control<<16)|(regs[0x22/2]&0xffffu);
    for(i=0;i<s.modes&&s.mode_value[i]!=mode;i++){}
    if(i==s.modes&&s.modes<64){s.mode_value[i]=mode;s.mode_first[i]=irq;s.mode_error[i]=(unsigned)plain;s.modes++;}
    if(i<64)s.mode_frames[i]++;
    if(rows)fprintf(rows,"%u %d %d %u %u %u %u %u %04x %04x\n",irq,plain,hud,cells,converted,(unsigned)d.visible_tiles,distinct,blocks,control,regs[0x22/2]);
}
void video_check_end(void)
{
    unsigned i;
    if(!gfx)return;
    printf("{\"video_check\":{\"frames\":%u,\"plain_plan_by_error\":[",s.frames);
    for(i=0;i<9;i++)printf("%s%u",i?",":"",s.plain_error[i]);
    printf("],\"plain_first_irq_by_error\":[");
    for(i=0;i<9;i++)printf("%s%d",i?",":"",s.plain_error[i]?(int)s.first_plain[i]:-1);
    printf("],\"hud_plan_by_error\":[");
    for(i=0;i<9;i++)printf("%s%u",i?",":"",s.hud_error[i]);
    printf("],\"hud_first_irq_by_error\":[");
    for(i=0;i<9;i++)printf("%s%d",i?",":"",s.hud_error[i]?(int)s.first_hud[i]:-1);
    printf("],\"most_cells_in_a_picture\":%u,\"at_irq\":%u,\"pictures_over_1024_1536_2047_cells\":[%u,%u,%u],",s.most_cells,s.most_cells_at,s.cells_over[0],s.cells_over[1],s.cells_over[2]);
    printf("\"kept_cache\":{\"emptied\":%u,\"cells_converted\":%u,\"most_in_a_picture\":%u},",s.kept_resets,s.kept_converted,s.kept_most);
    printf("\"objects\":{\"most_visible_tiles\":%u,\"most_distinct_tiles\":%u,\"at_irq\":%u,\"pictures_over_256_distinct\":%u,\"pictures_over_512_visible\":%u,\"overflow\":%u},",s.most_visible,s.most_distinct,s.most_distinct_at,s.over_256,s.over_512_visible,s.object_overflow);
    printf("\"most_2k_blocks_in_a_picture\":%u,\"blocks_at_irq\":%u,\"video_modes\":[",s.most_blocks,s.most_blocks_at);
    for(i=0;i<s.modes;i++)printf("%s{\"layer_control\":\"%04x\",\"video_control\":\"%04x\",\"frames\":%u,\"first_irq\":%u,\"first_error\":%u}",i?",":"",s.mode_value[i]>>16,s.mode_value[i]&0xffff,s.mode_frames[i],s.mode_first[i],s.mode_error[i]);
    printf("]}}\n");
    if(rows)fclose(rows);
    if(trace)fclose(trace);
}
