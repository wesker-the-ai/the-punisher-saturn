#include "cpsdash_scroll.h"
static uint16_t word(const CpsDashVideoRam *video,uint32_t offset)
{return (uint16_t)(((unsigned)video->bytes[offset]<<8)|video->bytes[offset+1]);}
static uint32_t base(uint16_t reg,uint32_t alignment)
{return (((uint32_t)reg<<8)&~(alignment-1u))&0x3ffffu;}
static unsigned scan(unsigned layer,unsigned col,unsigned row)
{
    if(layer==0)return (row&31)+(col<<5)+((row&32)<<6);
    if(layer==1)return (row&15)+(col<<4)+((row&48)<<6);
    return (row&7)+(col<<3)+((row&56)<<6);
}
int cpsdash_scroll_line(const CpsDashVideoRam *video,const uint16_t regs[64],
    unsigned layer,unsigned y,CpsDashMapper map,void *context,CpsDashScrollLine *line)
{
    static const unsigned masks[3]={4,2,32};
    unsigned shift,ts,mask,sx,ty,row,py,x,control;
    uint32_t map_base;
    if(!line)return -1;
    line->count=0;line->enabled=0;
    if(!video||!regs||!map||layer>2||y>=224)return -1;
    control=regs[32+0x12/2];
    if(!(control&masks[layer])||(layer&&!(regs[0x22/2]&(1u<<(layer+1)))))return 0;
    shift=3+layer;ts=1u<<shift;mask=(ts*64)-1;
    map_base=base(regs[1+layer],0x4000);
    if(map_base>CPSDASH_VIDEO_BYTES-0x4000u)return -2;
    sx=regs[6+layer*2];
    if(layer==1&&(regs[0x22/2]&1)){
        uint32_t at=base(regs[4],0x800)+2*((y+16+regs[0x20/2])&1023);
        if(at>CPSDASH_VIDEO_BYTES-2)return -2;
        sx+=word(video,at);
    }
    ty=(y+16+regs[7+layer*2])&mask;row=ty>>shift;py=ty&(ts-1);
    for(x=0;x<CPSDASH_SCROLL_WIDTH;){
        unsigned tx=(x+64+sx)&mask,col=tx>>shift,index=scan(layer,col,row);
        unsigned at=map_base+index*4,code=word(video,at),attr=word(video,at+2);
        unsigned px=tx&(ts-1),length=ts-px;
        uint32_t mapped;
        CpsDashScrollSpan *span=&line->spans[line->count++];
        if(layer==2)code&=0x3fff;
        mapped=map(context,(uint16_t)code);
        if(length>CPSDASH_SCROLL_WIDTH-x)length=CPSDASH_SCROLL_WIDTH-x;
        span->gfx_offset=mapped==UINT32_MAX?UINT32_MAX:
            (mapped%(0x400000u/(layer==0?64u:layer==1?128u:512u)))*(layer==0?64u:layer==1?128u:512u);
        if(layer==0&&mapped!=UINT32_MAX)span->gfx_offset+=4*((index>>5)&1);
        span->x=(uint16_t)x;span->length=(uint16_t)length;
        span->palette=(uint16_t)(((attr&31)+0x20u*(layer+1))*16);
        span->px=(uint8_t)((attr&32)?ts-1-px:px);
        span->py=(uint8_t)((attr&64)?ts-1-py:py);
        span->flip_x=(uint8_t)((attr>>5)&1);span->stride=layer==2?16:8;
        span->group=(uint8_t)((attr>>7)&3);span->reserved=0;
        x+=length;
    }
    line->enabled=1;return 0;
}
int cpsdash_scroll_sample(const CpsDashScrollLine *line,const uint8_t *gfx,
    size_t gfx_bytes,uint16_t pixels[CPSDASH_SCROLL_WIDTH])
{
    unsigned n,i;
    if(!line||!gfx||gfx_bytes!=0x400000u||!pixels||line->count>CPSDASH_SCROLL_SPANS)return -1;
    for(i=0;i<CPSDASH_SCROLL_WIDTH;i++)pixels[i]=15;
    for(n=0;n<line->count;n++){
        const CpsDashScrollSpan *s=&line->spans[n];
        if(s->x+s->length>CPSDASH_SCROLL_WIDTH||s->group>3)return -1;
        for(i=0;i<s->length;i++){
            unsigned px=s->flip_x?s->px-i:s->px+i,pen=15;
            if(s->gfx_offset!=UINT32_MAX){
                uint32_t at=s->gfx_offset+s->py*s->stride+px/2;
                unsigned value;
                if(at>=gfx_bytes)return -2;
                value=gfx[at];pen=(((px&1)?value:value>>4)+15)&15;
            }
            pixels[s->x+i]=(uint16_t)((s->group<<12)|s->palette|pen);
        }
    }
    return 0;
}
int cpsdash_background_line(const CpsDashVideoRam *video,const uint16_t regs[64],
    unsigned y,CpsDashMapper map,void *context,const uint8_t *gfx,size_t gfx_bytes,
    uint16_t background[CPSDASH_SCROLL_WIDTH],uint8_t front[CPSDASH_SCROLL_WIDTH])
{
    static const unsigned priority[4]={0x14,0x16,0x08,0x0a};
    CpsDashScrollLine line;
    uint16_t pixels[CPSDASH_SCROLL_WIDTH];
    unsigned order[4],slot,sprite=4,zeroes=0,x;
    if(!regs||!background||!front)return -1;
    for(x=0;x<CPSDASH_SCROLL_WIDTH;x++){background[x]=0xbff;front[x]=0;}
    for(slot=0;slot<4;slot++){
        order[slot]=(regs[32+0x12/2]>>(6+slot*2))&3;
        if(!order[slot]){sprite=slot;zeroes++;}
    }
    if(zeroes!=1)return -1;
    for(slot=0;slot<4;slot++)if(order[slot]){
        if(cpsdash_scroll_line(video,regs,order[slot]-1,y,map,context,&line)||
           cpsdash_scroll_sample(&line,gfx,gfx_bytes,pixels))return -2;
        if(!line.enabled)continue;
        for(x=0;x<CPSDASH_SCROLL_WIDTH;x++){
            unsigned p=pixels[x],pen=p&15,group=p>>12;
            if(pen!=15){background[x]=(uint16_t)(p&0xfff);if(slot>sprite)front[x]=1;}
            if(slot+1==sprite&&((regs[32+priority[group]/2]>>pen)&1))front[x]=1;
        }
    }
    return 0;
}
