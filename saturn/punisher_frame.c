#include "punisher_frame.h"
#include <string.h>

typedef struct { PunisherResolve resolve;void *context;int bad_vram; } FrameResolver;
static int no_resource(void *p,uint32_t code,unsigned palette,PunisherTexture *out)
{ (void)p;(void)code;(void)palette;(void)out;return -1; }
static int in_vram(uint32_t address,unsigned bytes)
{ return address>=0x25c00000u && address<=0x25c80000u-bytes; }
static int resident(void *p,uint32_t code,unsigned palette,PunisherTexture *out)
{
    FrameResolver *r=p;int status=r->resolve(r->context,code,palette,out);
    if(status!=1)return status;
    if(!in_vram(out->texture,128)||!in_vram(out->clut,32)||
        (out->texture<out->clut+32u && out->clut<out->texture+128u)){
        r->bad_vram=1;return -1;
    }
    return 1;
}
static int build_table(const uint8_t *table,uint32_t address,int buffer_error,
    CpsDashMapper map,void *map_context,CpsDashTile *tiles,size_t tile_capacity,
    vdp1_cmdt_t *commands,unsigned command_capacity,PunisherScreen screen,
    PunisherResolve resolve,void *resolve_context,PunisherFrame *result)
{
    FrameResolver r;PunisherDraw empty;
    /* Clear a previous picture even when the new arguments are invalid. */
    if(commands && command_capacity>=3 && !((uintptr_t)commands&31u))
        (void)punisher_vdp1_build(commands,command_capacity,0,0,PUNISHER_FIT_352,no_resource,0,&empty);
    if(!result)return -1;
    memset(result,0,sizeof(*result));result->error=PUNISHER_FRAME_ARGUMENT;
    if((!table&&!buffer_error)||!map||!resolve||(!tiles&&tile_capacity)||!commands||
       command_capacity<3||((uintptr_t)commands&31u)||
       (screen!=PUNISHER_FIT_352 && screen!=PUNISHER_CROP_352))return -1;
    result->draw=empty;result->object_address=address;
    if(buffer_error){result->error=PUNISHER_FRAME_BUFFER;return -1;}
    result->decoded=cpsdash_decode_objects(table,CPSDASH_OBJECT_BYTES,map,map_context,tiles,tile_capacity);
    if(!result->decoded.end_marker){result->error=PUNISHER_FRAME_UNTERMINATED;return -1;}
    if(result->decoded.unmapped_objects){result->error=PUNISHER_FRAME_UNMAPPED;return -1;}
    if(result->decoded.overflow){result->error=PUNISHER_FRAME_TILES;return -1;}
    r.resolve=resolve;r.context=resolve_context;r.bad_vram=0;
    if(punisher_vdp1_build(commands,command_capacity,tiles,(unsigned)result->decoded.visible_tiles,
       screen,resident,&r,&result->draw)){
        result->error=r.bad_vram?PUNISHER_FRAME_VRAM:PUNISHER_FRAME_RESOURCES;return -1;
    }
    result->error=PUNISHER_FRAME_OK;return 0;
}
int punisher_frame_build(const CpsDashVideoRam *video,uint16_t object_register,
    CpsDashMapper map,void *map_context,CpsDashTile *tiles,size_t tile_capacity,
    vdp1_cmdt_t *commands,unsigned command_capacity,PunisherScreen screen,
    PunisherResolve resolve,void *resolve_context,PunisherFrame *result)
{
    uint32_t offset=((uint32_t)object_register<<8)&0x3ffffu;
    int bad=video&&offset>CPSDASH_VIDEO_BYTES-CPSDASH_OBJECT_BYTES;
    return build_table(video&&!bad?video->bytes+offset:0,CPSDASH_VIDEO_BASE+offset,bad,
        map,map_context,tiles,tile_capacity,commands,command_capacity,screen,resolve,resolve_context,result);
}
int punisher_frame_build_latched(const CpsDashObjectLatch *objects,
    CpsDashMapper map,void *map_context,CpsDashTile *tiles,size_t tile_capacity,
    vdp1_cmdt_t *commands,unsigned command_capacity,PunisherScreen screen,
    PunisherResolve resolve,void *resolve_context,PunisherFrame *result)
{
    return build_table(objects&&objects->transfers?objects->bytes:0,
        objects?objects->source_address:0,0,map,map_context,tiles,tile_capacity,
        commands,command_capacity,screen,resolve,resolve_context,result);
}
