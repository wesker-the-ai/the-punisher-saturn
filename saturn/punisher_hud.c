#include "punisher_hud.h"
int punisher_hud_source(unsigned x,unsigned y,unsigned *sx,unsigned *sy)
{
    *sy=y;
    if(y<8){
        if(x>=8&&x<72){*sx=x+104;*sy=y+16;return 1;}
        if(x>=280&&x<344){*sx=x+32;*sy=y+16;return 1;}
        *sx=x+16;return 1;
    }
    if(x>=160&&x<192){*sx=x+16;return 1;}
    if(x<152){
        if(y>=16&&y<24&&x>=112)return 0;
        *sx=y>=24&&y<32&&x>=32?32+((x-32)*143+59)/119:x;return 1;
    }
    if(x>=200&&x<344){
        if(y>=16&&y<24&&x>=304)return 0;
        *sx=y>=24&&y<32&&x>=224?232+((x-224)*143+59)/119:x+(y>=200?32:8);return 1;
    }
    if(y>=200&&x>=344&&x<352){*sx=x+32;return 1;}
    return 0;
}
static int cell_at(const CpsDashVideoRam *v,const uint16_t r[64],CpsDashMapper map,void *context,
    unsigned x,unsigned y,PunisherCell *cell)
{return punisher_cell_read(v,r,0,((x+64+r[6])&511)>>3,((y+16+r[7])&511)>>3,0,map,context,cell);}
int punisher_hud_name(PunisherCellCache *cache,const CpsDashVideoRam *video,const uint16_t r[64],
    CpsDashMapper map,void *context,const uint8_t *gfx,size_t bytes,unsigned x,unsigned y,uint32_t *name)
{
    unsigned sx=0,sy=0,ex=0,ey=0,a,b,px,py,count=0,palette=96;
    unsigned columns[4],rows[4];PunisherCell cells[4];uint8_t pixels[32]={0};
    a=(unsigned)punisher_hud_source(x,y,&sx,&sy);b=(unsigned)punisher_hud_source(x+7,y+7,&ex,&ey);
    if(!a&&!b)return punisher_cells_pixels(cache,pixels,0,name);
    if(a&&b&&!(sx&7)&&!(sy&7)&&ex==sx+7&&ey==sy+7){
        PunisherCell cell;if(cell_at(video,r,map,context,sx,sy,&cell))return -3;
        return punisher_cells_name(cache,&cell,gfx,bytes,name);
    }
    for(py=0;py<8;py++)for(px=0;px<8;px++){
        unsigned col,row,i,tx,ty,value;PunisherCell *cell;
        if(!punisher_hud_source(x+px,y+py,&sx,&sy))continue;
        tx=(sx+64+r[6])&511;ty=(sy+16+r[7])&511;col=tx>>3;row=ty>>3;
        for(i=0;i<count&&(columns[i]!=col||rows[i]!=row);i++);
        if(i==count){
            if(count==4||cell_at(video,r,map,context,sx,sy,&cells[i]))return -3;
            columns[i]=col;rows[i]=row;count++;
        }
        cell=cells+i;if(cell->offset==UINT32_MAX)continue;
        tx&=7;ty&=7;if(cell->flip_x)tx=7-tx;if(cell->flip_y)ty=7-ty;
        if(cell->offset+ty*cell->stride+tx/2>=bytes)return -3;
        value=gfx[cell->offset+ty*cell->stride+tx/2];value=tx&1?value&15:value>>4;
        if(!value)continue;
        if(palette==96)palette=cell->palette;else if(palette!=cell->palette)return -3;
        pixels[py*4+px/2]|=(uint8_t)(px&1?value:value<<4);
    }
    return punisher_cells_pixels(cache,pixels,palette==96?0:palette,name);
}
