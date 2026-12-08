#include "punisher_cache.h"
#include <string.h>
uint16_t punisher_palette_rgb555(uint16_t raw)
{
    unsigned light=15u+2u*(raw>>12);
    unsigned r=(((raw>>8)&15u)*17u*light/45u)>>3;
    unsigned g=(((raw>>4)&15u)*17u*light/45u)>>3;
    unsigned b=((raw&15u)*17u*light/45u)>>3;
    return (uint16_t)(0x8000u|r|(g<<5)|(b<<10));
}
int punisher_cache_begin(PunisherCache *c,PunisherTileProvider provider,void *context,
    const uint8_t *palette,size_t bytes,uint32_t texture_base,uint32_t texture_bytes,uint32_t clut_base)
{
    if(!c)return -1;
    c->error=PUNISHER_CACHE_ARGUMENT;c->tile_count=c->palette_mask=0;
    if(!provider||!palette||bytes<1024||!texture_bytes||texture_bytes>sizeof(c->textures)||
       (texture_bytes&127u)||(texture_base&7u)||(clut_base&31u)||
       texture_base<0x25c00000u||texture_base>0x25c80000u-texture_bytes||
       clut_base<0x25c00000u||clut_base>0x25c7fc00u||
       (texture_base<clut_base+1024u&&clut_base<texture_base+texture_bytes))return -1;
    c->provider=provider;c->context=context;c->palette=palette;
    c->texture_base=texture_base;c->texture_bytes=texture_bytes;c->clut_base=clut_base;
    memset(c->cluts,0,sizeof(c->cluts));c->error=PUNISHER_CACHE_OK;return 0;
}
int punisher_cache_resolve(void *context,uint32_t code,unsigned palette,PunisherTexture *out)
{
    PunisherCache *c=context;unsigned i,j;const uint8_t *pixels;
    if(!c||!out||c->error!=PUNISHER_CACHE_OK)return -1;
    if(palette>=32){c->error=PUNISHER_CACHE_ARGUMENT;return -1;}
    for(i=0;i<c->tile_count;i++)if(c->keys[i]==code)break;
    if(i==c->tile_count){
        pixels=c->provider(c->context,code);
        if(!pixels){c->error=PUNISHER_CACHE_MISSING;return -1;}
        for(j=0;j<128;j++)if(pixels[j])break;
        if(j==128)return 0;
        if(c->tile_count>=PUNISHER_CACHE_TILES||(c->tile_count+1)*128u>c->texture_bytes){c->error=PUNISHER_CACHE_FULL;return -1;}
        memcpy(c->textures+i*128u,pixels,128);c->keys[i]=code;c->tile_count++;
    }
    if(!(c->palette_mask&(1u<<palette))){
        /* Pen0 is transparent. Original pens 0..14 become CLUT entries 1..15. */
        c->cluts[palette*16u]=0;
        for(j=0;j<15;j++){
            unsigned at=(palette*16u+j)*2u;
            uint16_t raw=(uint16_t)(((unsigned)c->palette[at]<<8)|c->palette[at+1]);
            c->cluts[palette*16u+j+1]=punisher_palette_rgb555(raw);
        }
        c->palette_mask|=1u<<palette;
    }
    out->texture=c->texture_base+i*128u;out->clut=c->clut_base+palette*32u;return 1;
}
unsigned punisher_cache_uploads(const PunisherCache *c,PunisherUpload out[2])
{
    unsigned count=0;if(!c||!out||c->error!=PUNISHER_CACHE_OK)return 0;
    if(c->tile_count){out[count].source=c->textures;out[count].destination=c->texture_base;out[count++].bytes=c->tile_count*128u;}
    if(c->palette_mask){out[count].source=c->cluts;out[count].destination=c->clut_base;out[count++].bytes=1024;}
    return count;
}
