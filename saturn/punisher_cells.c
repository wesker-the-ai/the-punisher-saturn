#include <yaul.h>
#include "punisher_cells.h"
static uint16_t word(const CpsDashVideoRam *v,uint32_t at)
{return (uint16_t)(((unsigned)v->bytes[at]<<8)|v->bytes[at+1]);}
int punisher_cell_read(const CpsDashVideoRam *v,const uint16_t r[64],
    unsigned layer,unsigned col,unsigned row,int front,CpsDashMapper map,
    void *context,PunisherCell *out)
{
    static const unsigned pr[4]={0x14,0x16,8,10};
    PunisherCell c;unsigned sub,tc,tr,index,code,attr,sx,sy,group;
    uint32_t base,mapped,element;
    if(!v||!r||!map||!out||layer>2)return -1;
    sub=1u<<layer;col&=64*sub-1;row&=64*sub-1;
    tc=col>>layer;tr=row>>layer;
    index=layer==0?(tr&31)+(tc<<5)+((tr&32)<<6):
          layer==1?(tr&15)+(tc<<4)+((tr&48)<<6):
                   (tr&7)+(tc<<3)+((tr&56)<<6);
    base=(((uint32_t)r[1+layer]<<8)&~0x3fffu)&0x3ffffu;
    if(base>CPSDASH_VIDEO_BYTES-0x4000u)return -2;
    code=word(v,base+index*4);attr=word(v,base+index*4+2);
    if(layer==2)code&=0x3fff;
    group=(attr>>7)&3;c.mask=front?r[32+pr[group]/2]:0x7fff;
    if(c.mask&0x8000)return -3;
    sx=col&(sub-1);sy=row&(sub-1);
    if(attr&32)sx=sub-1-sx;
    if(attr&64)sy=sub-1-sy;
    element=layer==0?64u:layer==1?128u:512u;
    mapped=map(context,(uint16_t)code);c.stride=layer==2?16:8;
    c.offset=mapped==UINT32_MAX?UINT32_MAX:
        (mapped%(0x400000u/element))*element+sy*8*c.stride+sx*4;
    if(layer==0&&mapped!=UINT32_MAX)c.offset+=4*(tc&1);
    c.palette=(uint16_t)(layer*32+(attr&31));
    c.flip_x=(uint8_t)((attr>>5)&1);c.flip_y=(uint8_t)((attr>>6)&1);
    c.group=(uint8_t)group;*out=c;return 0;
}
int punisher_cells_init(PunisherCellCache *c,unsigned capacity,uint32_t char_base)
{
    unsigned i;
    if(!c||!capacity||capacity>PUNISHER_CELL_CAPACITY||(char_base&31)||
       char_base>0x80000u-capacity*32u)return -1;
    c->capacity=capacity;c->count=1;c->char_base=char_base;c->hits=0;c->misses=0;
    for(i=0;i<PUNISHER_CELL_HASH;i++)c->hash[i]=0;
    for(i=0;i<32;i++)c->pixels[0][i]=0;
    return 0;
}
int punisher_cells_name(PunisherCellCache *c,const PunisherCell *cell,
    const uint8_t *gfx,size_t bytes,uint32_t *pattern)
{
    unsigned slot=0,h,n,x,y;
    if(!c||!cell||!gfx||bytes!=0x400000u||!pattern||!c->capacity||
       c->capacity>PUNISHER_CELL_CAPACITY||cell->palette>=96||
       (cell->mask&0x8000)||(cell->stride!=8&&cell->stride!=16))return -1;
    if(cell->offset!=UINT32_MAX&&cell->mask){
        if((cell->offset&3)||cell->offset>bytes-7*cell->stride-4)return -1;
        h=((cell->offset>>2)^((unsigned)cell->mask*37)^cell->stride)&(PUNISHER_CELL_HASH-1);
        for(n=0;n<PUNISHER_CELL_HASH;n++,h=(h+1)&(PUNISHER_CELL_HASH-1)){
            slot=c->hash[h];
            if(!slot)break;
            if(c->keys[slot].offset==cell->offset&&c->keys[slot].mask==cell->mask&&c->keys[slot].stride==cell->stride)break;
        }
        if(n==PUNISHER_CELL_HASH)return -2;
        if(!slot){
            if(c->count>=c->capacity)return -2;
            slot=c->count;
            for(y=0;y<8;y++)for(x=0;x<4;x++){
                unsigned value=gfx[cell->offset+y*cell->stride+x],hi=value>>4,lo=value&15;
                if(!hi||!(cell->mask&(1u<<(hi-1))))hi=0;
                if(!lo||!(cell->mask&(1u<<(lo-1))))lo=0;
                c->pixels[slot][y*4+x]=(uint8_t)((hi<<4)|lo);
            }
            c->keys[slot].offset=cell->offset;c->keys[slot].mask=cell->mask;
            c->keys[slot].stride=cell->stride;c->keys[slot].reserved=0;
            c->hash[h]=(uint16_t)slot;c->count++;c->misses++;
        }else c->hits++;
    }else c->hits++;
    *pattern=VDP2_SCRN_PND_CONFIG_8(1,c->char_base+slot*32u,cell->palette*32u,
        cell->flip_y,cell->flip_x,0,0);
    return 0;
}
int punisher_cells_pixels(PunisherCellCache *c,const uint8_t pixels[32],unsigned palette,uint32_t *pattern)
{
    uint32_t hash=2166136261u;unsigned i,h,n,slot=0,nonzero=0;
    if(!c||!pixels||!pattern||palette>=96||!c->count||!c->capacity||c->count>c->capacity||c->capacity>2048)return -1;
    for(i=0;i<32;i++){nonzero|=pixels[i];hash=(hash^pixels[i])*16777619u;}
    if(nonzero){
        h=hash&(PUNISHER_CELL_HASH-1);
        for(n=0;n<PUNISHER_CELL_HASH;n++,h=(h+1)&(PUNISHER_CELL_HASH-1)){
            slot=c->hash[h];if(!slot)break;
            if(c->keys[slot].stride==0&&c->keys[slot].reserved==1&&c->keys[slot].offset==hash){
                for(i=0;i<32&&c->pixels[slot][i]==pixels[i];i++);
                if(i==32)break;
            }
        }
        if(n==PUNISHER_CELL_HASH)return -2;
        if(!slot){
            if(c->count>=c->capacity)return -2;
            slot=c->count++;
            for(i=0;i<32;i++)c->pixels[slot][i]=pixels[i];
            c->keys[slot].offset=hash;c->keys[slot].mask=0;c->keys[slot].stride=0;c->keys[slot].reserved=1;
            c->hash[h]=(uint16_t)slot;c->misses++;
        }else c->hits++;
    }else c->hits++;
    *pattern=VDP2_SCRN_PND_CONFIG_8(1,c->char_base+slot*32u,palette*32u,0,0,0,0);
    return 0;
}
int punisher_cells_rect(PunisherCellCache *c,const CpsDashVideoRam *v,
    const uint16_t r[64],unsigned layer,unsigned col,unsigned row,
    unsigned width,unsigned height,int front,CpsDashMapper map,void *context,
    const uint8_t *gfx,size_t bytes,uint32_t *names,unsigned stride)
{
    unsigned x,y;PunisherCell cell;
    if(!names||!width||!height||width>64||height>64||stride<width)return -1;
    for(y=0;y<height;y++)for(x=0;x<width;x++){
        int rc=punisher_cell_read(v,r,layer,col+x,row+y,front,map,context,&cell);
        if(rc)return rc;
        rc=punisher_cells_name(c,&cell,gfx,bytes,names+y*stride+x);
        if(rc)return rc;
    }
    return 0;
}
