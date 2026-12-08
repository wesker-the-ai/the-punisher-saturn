#include "punisher_maps.h"
#include "punisher_hud.h"
static uint16_t word(const CpsDashVideoRam *v,uint32_t offset)
{return (uint16_t)(((unsigned)v->bytes[offset]<<8)|v->bytes[offset+1]);}
static int failed(PunisherMaps *p,unsigned code){p->error=code;p->valid=0;return -(int)code;}
static int build(PunisherMaps *p,PunisherMapWork *w,PunisherCellCache *cache,
    const CpsDashVideoRam *video,const uint16_t r[64],CpsDashMapper map,void *context,
    const uint8_t *gfx,size_t bytes,unsigned hud_safe)
{
    static const unsigned masks[3]={4,2,32},pr[4]={0x14,0x16,8,10};
    unsigned i,j,layer,y,control,blank;
    if(!p)return -1;
    p->valid=0;p->error=1;p->enabled_mask=0;p->collision_layer=3;p->collision_slot=0;
    for(i=0;i<3;i++)p->unique_cells[i]=0;
    if(!w||!cache||!video||!r||!map||!gfx||bytes!=0x400000u||
       !cache->count||!cache->capacity||cache->count>cache->capacity||
       cache->capacity>PUNISHER_CELL_CAPACITY||(cache->char_base&31u)||
       cache->char_base>0x80000u-cache->capacity*32u)return -1;
    control=r[32+0x12/2];
    if(hud_safe&&((r[6]|r[7])&7))return failed(p,7);
    if(((control>>6)&255)!=0x4e||(r[0x22/2]&~0x0fu))return failed(p,2);
    for(layer=0;layer<3;layer++)if((control&masks[layer])&&
        (!layer||(r[0x22/2]&(1u<<(layer+1)))))p->enabled_mask|=1u<<layer;
    if(p->enabled_mask&4){
        for(i=0;i<4;i++)if(r[32+pr[i]/2]&0x8000)return failed(p,3);
        p->enabled_mask|=8;
    }
    blank=(cache->char_base>>5)&0x7fff;
    for(i=0;i<4;i++){
        p->scroll_x[i]=p->scroll_y[i]=0;
        for(j=0;j<4096;j++)p->names[i][j]=blank;
    }
    for(i=0;i<224;i++)p->lines[i]=0;
    for(i=0;i<3;i++)for(j=0;j<4096;j++)w->tags[i][j]=0;
    for(layer=0;layer<3;layer++)if(p->enabled_mask&(1u<<layer)){
        unsigned size=512u<<layer,mask=size-1,sx=r[6+2*layer],sy=r[7+2*layer];
        p->scroll_x[layer]=layer==1?0:((sx+80)&511)<<16;
        p->scroll_y[layer]=((sy+16)&511)<<16;
        for(y=0;y<224;y++){
            unsigned x=0,row=((y+16+sy)&mask)>>3,line_x=sx;
            if(layer==1&&(r[0x22/2]&1)){
                uint32_t offset=(((uint32_t)r[4]<<8)&~0x7ffu)&0x3ffffu;
                offset+=2*((y+16+r[0x20/2])&1023);
                if(offset>CPSDASH_VIDEO_BYTES-2)return failed(p,6);
                line_x+=word(video,offset);
            }
            if(layer==1)p->lines[y]=((line_x+80)&511)<<16;
            while(x<352){
                unsigned tx=(x+80+line_x)&mask,col=tx>>3;
                unsigned slot=(row&63)*64+(col&63),tag=0x80u|((row>>6)<<2)|(col>>6),step=8-(tx&7);
                if(w->tags[layer][slot]&&w->tags[layer][slot]!=tag){
                    p->collision_layer=layer;p->collision_slot=slot;return failed(p,4);
                }
                if(!w->tags[layer][slot]){
                    if(!layer&&hud_safe){
                        int rc=punisher_hud_name(cache,video,r,map,context,gfx,bytes,x,y,&p->names[0][slot]);
                        if(rc)return failed(p,rc==-2?5:8);
                        w->tags[0][slot]=tag;p->unique_cells[0]++;x+=step;continue;
                    }
                    PunisherCell cell;
                    if(punisher_cell_read(video,r,layer,col,row,0,map,context,&cell))return failed(p,6);
                    if(punisher_cells_name(cache,&cell,gfx,bytes,&p->names[layer][slot]))return failed(p,5);
                    if(layer==2){
                        cell.mask=r[32+pr[cell.group]/2];
                        if(punisher_cells_name(cache,&cell,gfx,bytes,&p->names[3][slot]))return failed(p,5);
                    }
                    w->tags[layer][slot]=tag;p->unique_cells[layer]++;
                }
                x+=step;
            }
        }
    }
    p->scroll_x[3]=p->scroll_x[2];p->scroll_y[3]=p->scroll_y[2];
    p->error=0;p->valid=1;return 0;
}
int punisher_maps_build(PunisherMaps *p,PunisherMapWork *w,PunisherCellCache *c,
    const CpsDashVideoRam *v,const uint16_t r[64],CpsDashMapper m,void *context,
    const uint8_t *gfx,size_t bytes)
{return build(p,w,c,v,r,m,context,gfx,bytes,0);}
int punisher_maps_build_hud_safe(PunisherMaps *p,PunisherMapWork *w,PunisherCellCache *c,
    const CpsDashVideoRam *v,const uint16_t r[64],CpsDashMapper m,void *context,
    const uint8_t *gfx,size_t bytes)
{return build(p,w,c,v,r,m,context,gfx,bytes,1);}
