/* Incremental Saturn picture plan: see punisher_video.h. */
#include <string.h>
#include "punisher_video.h"
static unsigned rd(const uint8_t *p,uint32_t at){return ((unsigned)p[at]<<8)|p[at+1];}
/* Four bytes of game memory as one big-endian word. On the console (big
 * endian, buffers aligned to 4) that is a single load: the per-picture scans
 * of maps and colours are word compares. */
#if defined(__BYTE_ORDER__)&&__BYTE_ORDER__==__ORDER_BIG_ENDIAN__
typedef uint32_t __attribute__((may_alias)) Word32;
#define RD32(p) (*(const Word32 *)(p))
#define NOINLINE __attribute__((noinline))
#else
#define NOINLINE
static uint32_t RD32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
#endif
/* PUNISHER_VIDEO_PROFILE (console only): time of each part of a picture,
 * in free-running timer counts, added into boot_diag[26..31]. */
#ifdef PUNISHER_VIDEO_PROFILE
extern volatile uint32_t boot_diag[];
static unsigned profile_clock(void){unsigned high=*(volatile uint8_t *)0xfffffe12u;return (high<<8)|*(volatile uint8_t *)0xfffffe13u;}
static unsigned profile_last;
#define PROFILE_BEGIN() (profile_last=profile_clock())
#define PROFILE(n) do{unsigned now=profile_clock();boot_diag[n]+=(uint16_t)(now-profile_last);profile_last=now;}while(0)
#else
#define PROFILE_BEGIN() ((void)0)
#define PROFILE(n) ((void)0)
#endif
uint16_t punisher_video_rgb555(uint16_t raw)
{
    unsigned light=15u+2u*(raw>>12);
    unsigned r=(((raw>>8)&15u)*17u*light/45u)>>3;
    unsigned g=(((raw>>4)&15u)*17u*light/45u)>>3;
    unsigned b=((raw&15u)*17u*light/45u)>>3;
    return (uint16_t)(0x8000u|r|(g<<5)|(b<<10));
}
const uint8_t *punisher_video_extra;
void (*punisher_video_hide)(void);
static uint32_t mapper(void *p,uint16_t code){(void)p;return code;}
static void flush_cells(PunisherVideo *v)
{
    unsigned i;
    if(punisher_video_hide)punisher_video_hide();
    memset(v->cell_key,0,sizeof v->cell_key);memset(v->shadow,0xff,sizeof v->shadow);
    for(i=0;i<64;i++)v->vram2[PUNISHER_VIDEO_CELLS/2+i]=0;         /* cells 0..3: the blank character */
    v->cell_next=4;v->cell_entries=0;
}
static void flush_sprites(PunisherVideo *v)
{if(punisher_video_hide)punisher_video_hide();memset(v->sprite_key,0,sizeof v->sprite_key);v->sprite_next=0;v->sprite_entries=0;}
int punisher_video_init(PunisherVideo *v,volatile uint16_t *vram2,volatile uint16_t *cram,
    volatile uint16_t *textures,volatile uint16_t *cluts,uint32_t sprite_capacity,
    PunisherVideoGet get,void *context)
{
    if(!v||!vram2||!cram||!textures||!cluts||!get||!sprite_capacity||sprite_capacity>4094)return -1;
    v->vram2=vram2;v->cram=cram;v->textures=textures;v->cluts=cluts;v->get=get;v->context=context;
    v->sprite_capacity=sprite_capacity;v->high_layer=3;v->raw_valid=0;v->line_table=0;memset(v->line_valid,0,sizeof v->line_valid);
    memset(v->raw_bytes,0,sizeof v->raw_bytes);memset(v->palette_dirty,0,sizeof v->palette_dirty);memset(v->cram_dirty,0,sizeof v->cram_dirty);v->refresh=0;
    memset(v->high_mask,0,sizeof v->high_mask);
    flush_cells(v);flush_sprites(v);return 0;
}
/* First cell of a background element, fetching and converting it if it is
 * not resident. 0 found, 1 the store is full (flush and redo), -3 no data. */
static int element(PunisherVideo *v,unsigned layer,unsigned high,unsigned group,unsigned parity,
    unsigned code,unsigned mask,uint32_t *slot,PunisherVideoFrame *out)
{
    uint32_t key=0x80000000u|(layer<<21)|(high<<20)|(group<<18)|(parity<<16)|code;
    unsigned h=(unsigned)((key*2654435761u)>>20),side=1u<<layer,stride=layer==2?16:8,cells=side*side,cx,cy,x,y,nonzero=0;
    const uint8_t *source;uint8_t pixels[512];
    for(;v->cell_key[h];h=(h+1)&(PUNISHER_VIDEO_HASH-1))if(v->cell_key[h]==key){*slot=v->cell_slot[h];return 0;}
    if(v->cell_entries>=PUNISHER_VIDEO_HASH*3/4)return 1;
    if(layer==0&&code>=PUNISHER_VIDEO_EXTRA&&punisher_video_extra)source=punisher_video_extra+(code-PUNISHER_VIDEO_EXTRA)*64u+parity*4u;
    else source=v->get(v->context,layer==0?code*64u+parity*4u:layer==1?(code&32767u)*128u:(code&8191u)*512u);
    if(!source)return -3;
    for(cy=0;cy<side;cy++)for(cx=0;cx<side;cx++){
        unsigned to=layer==2?((cy>>1)*2+(cx>>1))*4+(cy&1)*2+(cx&1):cy*2+cx;
        for(y=0;y<8;y++)for(x=0;x<4;x++){
            unsigned value=source[(cy*8+y)*stride+cx*4+x];
            if(high){
                unsigned hi=value>>4,lo=value&15;
                if(!hi||!((mask>>(hi-1))&1))hi=0;
                if(!lo||!((mask>>(lo-1))&1))lo=0;
                value=(hi<<4)|lo;
            }
            pixels[to*32+y*4+x]=(uint8_t)value;nonzero|=value;
        }
    }
    if(!nonzero)*slot=0;
    else{
        volatile uint16_t *to;
        if(v->cell_next+cells>PUNISHER_VIDEO_CELL_COUNT)return 1;
        *slot=v->cell_next;v->cell_next+=cells;to=v->vram2+PUNISHER_VIDEO_CELLS/2+*slot*16u;
        for(x=0;x<cells*16;x++)to[x]=(uint16_t)(((unsigned)pixels[x*2]<<8)|pixels[x*2+1]);
    }
    v->cell_key[h]=key;v->cell_slot[h]=(uint16_t)*slot;v->cell_entries++;out->elements_fetched++;
    return 0;
}
static uint32_t name_at(unsigned layer,uint32_t base,unsigned c,unsigned r)
{
    if(layer==0)return base+(r*64+c)*4;
    if(layer==1)return base+((r>>5)*2+(c>>5))*0x1000u+((r&31)*32+(c&31))*4;
    return base+((r>>6)*2+(c>>6))*0x4000u+(((r>>5)&1)*2+((c>>5)&1))*0x1000u+((r&31)*32+(c&31))*4;
}
static void put(PunisherVideo *v,uint32_t at,uint32_t name)
{v->vram2[at/2]=(uint16_t)(name>>16);v->vram2[at/2+1]=(uint16_t)name;}
static void write_entry(PunisherVideo *v,unsigned layer,uint32_t base,unsigned tc,unsigned tr,
    uint32_t slot,unsigned attr,PunisherVideoFrame *out)
{
    unsigned fx=(attr>>5)&1,fy=(attr>>6)&1,qx,qy;
    uint32_t name=((uint32_t)fy<<31)|((uint32_t)fx<<30)|((uint32_t)(layer*32+(attr&31))<<16);
    out->names_written++;
    if(layer<2){put(v,name_at(layer,base,tc,tr),name|slot);return;}
    for(qy=0;qy<2;qy++)for(qx=0;qx<2;qx++){
        unsigned from=(fy?1-qy:qy)*2+(fx?1-qx:qx);
        put(v,name_at(2,base,tc*2+qx,tr*2+qy),name|(slot?slot+from*4:0));
    }
}
/* One entry that differs from what video memory shows. */
static int entry_update(PunisherVideo *v,unsigned layer,unsigned high,unsigned tc,unsigned tr,uint32_t raw,PunisherVideoFrame *out)
{
    static const uint32_t bases[3]={PUNISHER_VIDEO_MAP1,PUNISHER_VIDEO_MAP2,PUNISHER_VIDEO_MAP3};
    unsigned code=raw>>16,attr=raw&0xffffu,parity=layer==0?tc&1:0;uint32_t slot=0;int rc;
    if(layer==2)code&=0x3fff;
    if(!high){
        rc=element(v,layer,0,0,parity,code,0x7fff,&slot,out);
        if(rc)return rc;
        write_entry(v,layer,bases[layer],tc,tr,slot,attr,out);v->shadow[layer][tr*64+tc]=raw;
    }else{
        unsigned group=(attr>>7)&3,bits=v->high_mask[group]&0x7fffu;
        if(bits){rc=element(v,layer,1,group,parity,code,bits,&slot,out);if(rc)return rc;}
        write_entry(v,layer,PUNISHER_VIDEO_MAP_HIGH,tc,tr,slot,attr,out);v->shadow[3][tr*64+tc]=raw;
    }
    return 0;
}
/* Entries from `entry` on, `step` bytes apart, that video memory already
 * shows. An entry of all ones is never taken as shown ("unknown"). Kept out
 * of line: this loop runs for every visible entry of every picture. */
static NOINLINE unsigned scan(const uint8_t *entry,const uint32_t *shown,unsigned step,unsigned count)
{
    unsigned left=count;
    for(;left;left--,entry+=step,shown++){
        uint32_t raw=RD32(entry);
        if(raw!=*shown||raw==0xffffffffu)break;
    }
    return count-left;
}
/* The visible window of a layer: its rows, and for each row the map row
 * and the run of columns. Shared by the scan and by the latch, which must
 * copy exactly the entries the scan reads. Inlined per layer, so that every
 * shift is a constant. */
typedef struct{unsigned tr,c0,count;}Span;
static inline __attribute__((always_inline)) unsigned layer_rows(const uint16_t *regs,unsigned layer)
{
    unsigned shift=3+layer,ts=1u<<shift,mask=ts*64-1,ty0=(16+regs[7+2*layer])&mask;
    return ((ty0&(ts-1))+224+ts-1)>>shift;
}
static inline __attribute__((always_inline)) Span layer_span(const uint16_t *regs,unsigned layer,const uint16_t *line_x,unsigned i)
{
    unsigned shift=3+layer,ts=1u<<shift,mask=ts*64-1,sx=regs[6+2*layer],sy=regs[7+2*layer];
    unsigned ty0=(16+sy)&mask,start=(80+sx)&mask,span=352;Span s;
    s.tr=((ty0>>shift)+i)&63;
    if(layer==1){
        int first=(int)(i*ts)-(int)(ty0&(ts-1)),last=first+(int)ts-1,y,lo=0,hi=0;
        if(first<0)first=0;
        if(last>223)last=223;
        for(y=first;y<=last;y++){
            int d=(int)((line_x[y]-line_x[first]+512u)&1023u)-512;
            if(d<lo)lo=d;
            if(d>hi)hi=d;
        }
        start=(unsigned)((int)line_x[first]+lo)&1023u;span=352u+(unsigned)(hi-lo);
    }
    s.c0=start>>shift;s.count=((start&(ts-1))+span+ts-1)>>shift;
    if(s.count>64)s.count=64;
    return s;
}
static inline __attribute__((always_inline)) uint32_t row_offset(unsigned layer,unsigned tr)
{return 4u*(layer==0?(tr&31)+((tr&32)<<6):layer==1?(tr&15)+((tr&48)<<6):(tr&7)+((tr&56)<<6));}
/* map: the 16 KiB of the layer's map, or with compact its visible entries
 * in the order of this scan (punisher_video_latch); 0 if its register
 * points outside video memory. */
static inline __attribute__((always_inline)) int layer_update(PunisherVideo *v,const uint8_t *map,unsigned compact,const uint16_t *regs,unsigned layer,
    unsigned high,const uint16_t *line_x,PunisherVideoFrame *out)
{
    unsigned rows=layer_rows(regs,layer),i;
    if(!map)return -1;
    for(i=0;i<rows;i++){
        Span span=layer_span(regs,layer,line_x,i);unsigned tr=span.tr,c0=span.c0,count=span.count;
        /* The row in two runs (the columns wrap at 64); the copy above the
         * sprites is a second pass over the same entries. */
        {unsigned step=compact?4u:1u<<(7-layer),part,copy;
         for(part=0;part<2;part++){
            unsigned first=part?0:c0,run=c0+count>64?(part?c0+count-64:64-c0):(part?0:count);
            /* The entries of the run: in the map, or next in the latched list. */
            const uint8_t *entries=compact?map:map+row_offset(layer,tr)+first*step;
            for(copy=0;copy<(high?2u:1u);copy++){
                const uint32_t *shown=v->shadow[copy?3:layer]+tr*64+first;unsigned at=0,left=run;
                while(left){
                    unsigned same=scan(entries+at*step,shown+at,step,left);int rc;
                    at+=same;left-=same;
                    if(!left)break;
                    rc=entry_update(v,layer,copy,first+at,tr,RD32(entries+at*step),out);
                    if(rc)return rc;
                    at++;left--;
                }
            }
            if(compact)map+=run*4u;
         }}
    }
    return 0;
}
/* One 1 KiB palette page as the board copies it: kept, and every group of
 * 16 colours that differs from the copy before is marked for conversion. */
void punisher_video_palette(PunisherVideo *v,const uint8_t *source,unsigned page)
{
    uint8_t *held;unsigned group;
    if(!v||!source||page>=6)return;
    held=(uint8_t *)v->raw_bytes+page*0x400u;
    for(group=0;group<32;group++,source+=32,held+=32){
#if defined(__BYTE_ORDER__)&&__BYTE_ORDER__==__ORDER_BIG_ENDIAN__
        if(!((uintptr_t)source&3u)){
            const Word32 *s=(const Word32 *)source;Word32 *h=(Word32 *)held;
            if(!((s[0]^h[0])|(s[1]^h[1])|(s[2]^h[2])|(s[3]^h[3])|(s[4]^h[4])|(s[5]^h[5])|(s[6]^h[6])|(s[7]^h[7])))continue;
            h[0]=s[0];h[1]=s[1];h[2]=s[2];h[3]=s[3];h[4]=s[4];h[5]=s[5];h[6]=s[6];h[7]=s[7];
            v->palette_dirty[page]|=1u<<group;continue;
        }
#endif
        if(!memcmp(held,source,32))continue;
        memcpy(held,source,32);v->palette_dirty[page]|=1u<<group;
    }
}
/* held: the six pages; marks: per page, the groups of 16 colours to convert. */
static NOINLINE void colours_update(PunisherVideo *v,const uint8_t *held,const uint32_t *marks,PunisherVideoFrame *out)
{
    unsigned page,group,i;
    for(page=0;page<6;page++){
        uint32_t dirty=marks[page];
        for(group=0;dirty;group++,dirty>>=1){
            if(!(dirty&1u))continue;
            if(page){unsigned entry=(page-1u)*32u+group;v->cram_dirty[entry>>5]|=1u<<(entry&31u);}
            for(i=page*512u+group*16u;i<page*512u+group*16u+16u;i++){
                uint16_t raw=(uint16_t)rd(held,i*2);
                if(i<512){
                    unsigned pen=i&15;
                    v->cluts[(i&~15u)+(pen==15?0:pen+1)]=pen==15?0:punisher_video_rgb555(raw);out->colours_written++;
                }else if(i<2048){
                    v->cram[(i&~15u)-512+((i+1)&15)]=(uint16_t)(punisher_video_rgb555(raw)&0x7fffu);out->colours_written++;
                }
            }
        }
    }
}static NOINLINE int objects_update(PunisherVideo *v,const uint8_t *objects,PunisherVideoFrame *out)
{
    static CpsDashTile tiles[PUNISHER_VIDEO_SPRITES];
    unsigned i,turn;
    {CpsDashDecode d=cpsdash_decode_objects(objects,0x800,mapper,0,tiles,PUNISHER_VIDEO_SPRITES);
     size_t n=d.visible_tiles,k;
     if(n>PUNISHER_VIDEO_SPRITES){out->dropped_tiles=(uint32_t)(n-PUNISHER_VIDEO_SPRITES);n=PUNISHER_VIDEO_SPRITES;}
     for(turn=0;;turn++){
         int full=0;
         out->sprites=0;
         for(k=n;k--&&!full;){
             const CpsDashTile *t=tiles+k;unsigned code=t->code&32767u,h=(code*2654435761u)>>20,found=0;int x=t->x-16;
             PunisherVideoSprite *s;
             if(x<=-16||x>=352)continue;
             for(;v->sprite_key[h];h=(h+1)&(PUNISHER_VIDEO_SPRITE_HASH-1))if(v->sprite_key[h]==code+1){found=1;break;}
             if(!found){
                 const uint8_t *source=v->get(v->context,code*128u);unsigned nonzero=0;
                 if(!source)return -3;
                 if(v->sprite_entries>=PUNISHER_VIDEO_SPRITE_HASH*3/4){full=1;break;}
                 for(i=0;i<128;i++)nonzero|=source[i];
                 if(!nonzero)v->sprite_slot[h]=0xffff;
                 else{
                     volatile uint16_t *to;
                     if(v->sprite_next>=v->sprite_capacity){full=1;break;}
                     to=v->textures+v->sprite_next*64u;
                     for(i=0;i<64;i++)to[i]=(uint16_t)(((unsigned)source[i*2]<<8)|source[i*2+1]);
                     v->sprite_slot[h]=(uint16_t)v->sprite_next++;
                 }
                 v->sprite_key[h]=(uint16_t)(code+1);v->sprite_entries++;out->tiles_fetched++;
             }
             if(v->sprite_slot[h]==0xffff)continue;
             s=&out->sprite[out->sprites++];
             s->x=(int16_t)x;s->y=t->y;s->slot=v->sprite_slot[h];s->palette=t->palette;s->flip_x=t->flip_x;s->flip_y=t->flip_y;
         }
         if(!full)break;
         if(turn)return -4;
         flush_sprites(v);out->sprite_flushes++;
     }}
    return 0;
}
/* Scroll 2 line positions as the picture needs them. */
static void lines_compute(const uint8_t *video,const uint16_t *regs,uint16_t *line_x)
{
    unsigned sx=regs[8],i;uint32_t table=(((uint32_t)regs[4]<<8)&~0x7ffu)&0x3ffffu;
    if(!(regs[0x22/2]&1)){uint16_t x=(uint16_t)((80+sx)&1023);for(i=0;i<224;i++)line_x[i]=x;return;}
    for(i=0;i<224;i++){
        unsigned x=80+sx;
        if(regs[0x22/2]&1){
            uint32_t at=table+2*((i+16+regs[0x20/2])&1023);
            if(at<=0x30000u-2)x+=rd(video,at);
        }
        line_x[i]=(uint16_t)(x&1023);
    }
}
static uint32_t map_offset(const uint16_t *regs,unsigned layer){return (((uint32_t)regs[1+layer]<<8)&~0x3fffu)&0x3ffffu;}
/* The picture from what was the game's state at one moment: maps[layer] is
 * the 16 KiB of each map, or with compact its latched entries (0: outside
 * video memory), colours the six palette pages with marks saying which
 * groups to convert. */
static int update_core(PunisherVideo *v,const uint8_t *const maps[3],unsigned compact,const uint16_t *regs,const uint16_t *line_x,
    const uint8_t *objects,const uint8_t *colours,const uint32_t *marks,unsigned back_raw,PunisherVideoFrame *out)
{
    static const unsigned enable[3]={4,2,32},mask_register[4]={0x14,0x16,0x08,0x0a};
    static const uint8_t planes[3]={2,0,3};                        /* scroll 1,2,3 -> NBG */
    unsigned control,order[4],slot,sprite_slot=4,zeroes=0,layer,priority=1,under=3,enabled[3],i,pass;
    uint8_t layer_priority[3]={0,0,0},high_priority=0;
    memset(out->plane,0,sizeof out->plane);out->sprite_priority=0;out->back=0;out->sprites=0;
    out->names_written=out->elements_fetched=out->tiles_fetched=out->colours_written=0;
    out->cell_flushes=out->sprite_flushes=out->dropped_tiles=0;
    PROFILE_BEGIN();control=regs[32+0x12/2];
    for(slot=0;slot<4;slot++){order[slot]=(control>>(6+slot*2))&3;if(!order[slot]){sprite_slot=slot;zeroes++;}}
    if(zeroes!=1)return -2;
    for(slot=0;slot<4;slot++){
        if(order[slot])layer_priority[order[slot]-1]=(uint8_t)priority++;
        else{out->sprite_priority=(uint8_t)priority++;high_priority=(uint8_t)priority++;}
    }
    for(layer=0;layer<3;layer++)enabled[layer]=(control&enable[layer])&&(!layer||(regs[0x22/2]&(1u<<(layer+1))));
    if(sprite_slot>0&&enabled[order[sprite_slot-1]-1])under=order[sprite_slot-1]-1;
    /* Nothing of the backgrounds on screen: the moment to empty the store at no cost. */
    if(!enabled[0]&&!enabled[1]&&!enabled[2]&&v->cell_next>4){flush_cells(v);out->cell_flushes++;}
    /* ---- copy above the sprites: which layer, which pens ---- */
    {unsigned changed=0,any=0,stale=0;
     for(i=0;i<4;i++){
         uint16_t bits=regs[32+mask_register[i]/2];
         if(bits&0x7fffu)any=1;
         if(bits!=v->high_mask[i]){v->high_mask[i]=bits;changed=1;stale|=1u<<i;}
     }
     if(!any)under=3;
     if(under!=v->high_layer)changed=1;
     if(changed){
         /* Pen sets are part of the element key through the group only: the elements cut out with the old pens
          * of a group are forgotten (their key becomes one that nothing asks for; their cells come back when the
          * store is next emptied). Everything else stays: emptying the whole store here made the picture stop
          * for a third of a second on the console when a boss comes in. */
         v->high_layer=under;memset(v->shadow[3],0xff,sizeof v->shadow[3]);
         if(stale)for(i=0;i<PUNISHER_VIDEO_HASH;i++)if((v->cell_key[i]&(1u<<20))&&((stale>>((v->cell_key[i]>>18)&3))&1))v->cell_key[i]=1;
     }}
    /* ---- scroll 2 line positions ---- */
    /* Never into the table on screen: written while the beam draws, the lines below it moved to the new position
     * and the ones above stayed (the picture torn in two), and the columns that come in at the edge showed before
     * their map entries were there. The table goes on screen with the scroll registers, in the vertical blank. */
    {unsigned turn=v->line_table+1u<PUNISHER_VIDEO_LINE_TABLES?v->line_table+1u:0u;uint16_t *shown=v->line_shown[turn];
     volatile uint16_t *to;
     v->line_table=turn;out->lines=PUNISHER_VIDEO_LINES+turn*PUNISHER_VIDEO_LINE_STEP;to=v->vram2+out->lines/2;
     for(i=0;i<224;i++){
         if(v->line_valid[turn]&&shown[i]==line_x[i])continue;
         shown[i]=line_x[i];to[i*2]=line_x[i];to[i*2+1]=0;
     }
     v->line_valid[turn]=1;}
    PROFILE(26);
    /* ---- maps ---- */
    for(pass=0;;pass++){
        int rc=0;
        for(layer=0;layer<3&&!rc;layer++){
            if(enabled[layer])rc=layer==0?layer_update(v,maps[0],compact,regs,0,under==0,line_x,out):
                layer==1?layer_update(v,maps[1],compact,regs,1,under==1,line_x,out):layer_update(v,maps[2],compact,regs,2,under==2,line_x,out);
            PROFILE(27+layer);
        }
        /* A change of scene (many new elements) with the store more than half full: empty it now, when the
         * picture is slow anyway, and not later in the middle of play when it fills up. */
        if(!rc&&!pass&&out->elements_fetched>=96u&&v->cell_next>PUNISHER_VIDEO_CELL_COUNT/2u)rc=1;
        if(!rc)break;
        if(rc<0)return rc==-1?-1:-3;
        if(pass)return -4;
        flush_cells(v);out->cell_flushes++;
    }
    for(layer=0;layer<3;layer++){
        PunisherVideoPlane *p=&out->plane[planes[layer]],*h=&out->plane[1];unsigned size=512u<<layer;
        p->enabled=(uint8_t)enabled[layer];p->priority=layer_priority[layer];
        p->char_2x2=layer!=0;p->plane_2x2=layer!=0;p->line_scroll=layer==1;
        p->scroll_x=layer==1?0:(uint16_t)((80+regs[6+2*layer])&(size-1));p->scroll_y=(uint16_t)((16+regs[7+2*layer])&(size-1));
        for(i=0;i<4;i++)p->plane[i]=layer==0?PUNISHER_VIDEO_MAP1:layer==1?PUNISHER_VIDEO_MAP2:PUNISHER_VIDEO_MAP3+i*0x4000u;
        if(under==layer){
            *h=*p;h->priority=high_priority;
            for(i=0;i<4;i++)h->plane[i]=PUNISHER_VIDEO_MAP_HIGH+(layer==2?i*0x4000u:0);
        }
    }
    /* ---- colours ---- */
    colours_update(v,colours,marks,out);
    out->back=punisher_video_rgb555((uint16_t)back_raw);
    PROFILE(30);
    {int rc=objects_update(v,objects,out);PROFILE(31);return rc;}
}
/* The groups of colours to convert now; the marks are taken (cleared). */
static void marks_take(PunisherVideo *v,uint32_t *marks)
{
    unsigned page;
    for(page=0;page<6;page++){marks[page]=v->raw_valid?v->palette_dirty[page]:0xffffffffu;v->palette_dirty[page]=0;}
    /* Eight groups more, in turn: every colour is converted again within 24 pictures whether it changed or not. */
    if(v->refresh>=192u)v->refresh=0;
    marks[v->refresh>>5]|=0xffu<<(v->refresh&31u);v->refresh+=8u;
    v->raw_valid=1;
}
int punisher_video_update(PunisherVideo *v,const uint8_t *video,const uint16_t regs[64],
    const uint8_t *objects,const uint8_t *palette,PunisherVideoFrame *out)
{
    static uint16_t line_x[224];
    const uint8_t *maps[3];uint32_t marks[6];unsigned layer;
    if(!v||!video||!regs||!objects||!out||((uintptr_t)video&3u))return -1;
    for(layer=0;layer<3;layer++){uint32_t at=map_offset(regs,layer);maps[layer]=at>0x30000u-0x4000u?0:video+at;}
    lines_compute(video,regs,line_x);
    if(palette){unsigned page;for(page=0;page<6;page++)punisher_video_palette(v,palette+page*0x400u,page);}
    marks_take(v,marks);
    return update_core(v,maps,0,regs,line_x,objects,(const uint8_t *)v->raw_bytes,marks,rd((const uint8_t *)v->raw_bytes,0xbffu*2),out);
}
/* Four bytes of game memory, kept in the game's byte order. */
#if defined(__BYTE_ORDER__)&&__BYTE_ORDER__==__ORDER_BIG_ENDIAN__
#define COPY32(to,from) (*(Word32 *)(to)=*(const Word32 *)(from))
#else
#define COPY32(to,from) memcpy(to,from,4)
#endif
/* One layer's visible entries, in the order layer_update scans them. Returns the end. */
static inline __attribute__((always_inline)) uint32_t *layer_latch(const uint8_t *map,uint32_t *to,const uint16_t *regs,unsigned layer,const uint16_t *line_x)
{
    unsigned rows=layer_rows(regs,layer),step=1u<<(7-layer),i,part;
    for(i=0;i<rows;i++){
        Span span=layer_span(regs,layer,line_x,i);uint32_t row=row_offset(layer,span.tr);
        for(part=0;part<2;part++){
            unsigned first=part?0:span.c0,run=span.c0+span.count>64?(part?span.c0+span.count-64:64-span.c0):(part?0:span.count);
            const uint8_t *from=map+row+first*step;
            for(;run;run--,from+=step,to++)COPY32(to,from);
        }
    }
    return to;
}
void punisher_video_latch(PunisherVideo *v,const uint8_t *video,const uint16_t regs[64],
    const uint8_t *objects,PunisherVideoLatch *latch)
{
    unsigned i,page,group;const uint8_t *held=(const uint8_t *)v->raw_bytes;
    for(i=0;i<64;i++)latch->regs[i]=regs[i];
    lines_compute(video,latch->regs,latch->line_x);
    if((uintptr_t)objects&3u)memcpy(latch->objects,objects,0x800);
    else for(i=0;i<0x200;i++)COPY32(latch->objects+i,objects+i*4);
    {uint32_t *to=latch->entries;
     for(i=0;i<3;i++){
        uint32_t at=map_offset(latch->regs,i);
        latch->map_valid[i]=at<=0x30000u-0x4000u;latch->map_first[i]=(uint16_t)(to-latch->entries);
        if(!latch->map_valid[i])continue;
        if(i==0)to=layer_latch(video+at,to,latch->regs,0,latch->line_x);
        else if(i==1)to=layer_latch(video+at,to,latch->regs,1,latch->line_x);
        else to=layer_latch(video+at,to,latch->regs,2,latch->line_x);
     }}
    marks_take(v,latch->marks);
    for(page=0;page<6;page++){
        uint32_t dirty=latch->marks[page];
        for(group=0;dirty;group++,dirty>>=1)if(dirty&1u){
            uint32_t *to=latch->colours+page*0x100u+group*8u;const uint32_t *from=v->raw_bytes+page*0x100u+group*8u;
            to[0]=from[0];to[1]=from[1];to[2]=from[2];to[3]=from[3];to[4]=from[4];to[5]=from[5];to[6]=from[6];to[7]=from[7];
        }
    }
    latch->back_raw=(uint16_t)rd(held,0xbffu*2);
}
int punisher_video_scroll1_edges(const uint8_t *video,const uint16_t regs[64],uint32_t *left,uint32_t *right,unsigned rows)
{
    uint32_t at=map_offset(regs,0);unsigned start=(80u+regs[6])&511u,ty0=(16u+regs[7])&511u,i;
    if(at>0x30000u-0x4000u||(start&7u)||layer_rows(regs,0)<rows)return 0;
    for(i=0;i<rows;i++){
        uint32_t row=row_offset(0,((ty0>>3)+i)&63u);
        COPY32(left+i,video+at+row+(((start>>3)+63u)&63u)*128u);
        COPY32(right+i,video+at+row+(((start>>3)+44u)&63u)*128u);
        COPY32(left+rows+i,video+at+row+(((start>>3)+62u)&63u)*128u);     /* two cells out */
        COPY32(right+rows+i,video+at+row+(((start>>3)+45u)&63u)*128u);
    }
    return 1;
}
int punisher_video_update_latched(PunisherVideo *v,const PunisherVideoLatch *latch,PunisherVideoFrame *out)
{
    const uint8_t *maps[3];unsigned layer;
    if(!v||!latch||!out)return -1;
    for(layer=0;layer<3;layer++)maps[layer]=latch->map_valid[layer]?(const uint8_t *)(latch->entries+latch->map_first[layer]):0;
    return update_core(v,maps,1,latch->regs,latch->line_x,(const uint8_t *)latch->objects,(const uint8_t *)latch->colours,latch->marks,latch->back_raw,out);
}