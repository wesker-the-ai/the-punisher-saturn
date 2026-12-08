/* Timing test: how long the graphics block decoders take on the SH-2.
 * Sample packs are linked in (tools/build_gfx_time.py); each is decoded
 * whole, repeatedly, while the vertical blanks are counted. The first pass
 * of each pack is also checked against the linked original bytes. */
#include <yaul.h>
#include <string.h>
#include "punisher_inflate.h"
#include "punisher_gfx_pack.h"
extern const uint8_t sample_raw[],sample_z2k[],sample_z4k[],sample_lz4k[];
/* [0] magic, [1] 1 running 2 done 3 failed, [2] failure code,
 * then per pack: blocks decoded, vertical blanks, block bytes. */
volatile uint32_t gfx_time_diag[16]={0x47543637};
static volatile uint32_t blanks;
static uint8_t out[8192];
static void count_vblank(void *work){(void)work;blanks++;}
static uint32_t be32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
void user_init(void)
{
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,VDP2_TVMD_HORZ_NORMAL_B,VDP2_TVMD_VERT_224);
    vdp2_tvmd_display_clear();vdp_sync_vblank_out_set(count_vblank,0);
}
/* lz: offset bits of the simple format, 0 for DEFLATE. */
static int run(const uint8_t *pack,unsigned lz,unsigned slot,unsigned passes)
{
    unsigned head=lz?16:12,block=be32(pack+4),count=be32(pack+8),pass,i;uint32_t start;
    start=blanks;while(blanks==start){}            /* begin on a blank */
    start=blanks;
    for(pass=0;pass<passes;pass++)for(i=0;i<count;i++){
        uint32_t at=be32(pack+head+4*i),size=be32(pack+head+4*i+4)-at;int rc;
        if(lz)rc=punisher_gfx_unpack(pack+at,size,out,block,lz);
        else if(size==block){memcpy(out,pack+at,block);rc=0;}
        else rc=punisher_inflate(pack+at,size,out,block);
        if(rc)return 1;
        if(!pass&&memcmp(out,sample_raw+i*block,block))return 2;
    }
    gfx_time_diag[3+slot*3]=passes*count;gfx_time_diag[4+slot*3]=blanks-start;gfx_time_diag[5+slot*3]=block;
    return 0;
}
int main(void)
{
    int rc;
    gfx_time_diag[1]=1;vdp2_sync();vdp2_sync_wait();
    rc=run(sample_z2k,0,0,8);
    if(!rc)rc=run(sample_z4k,0,1,8);
    if(!rc)rc=run(sample_lz4k,12,2,8);
    gfx_time_diag[2]=(uint32_t)rc;gfx_time_diag[1]=rc?3:2;
    for(;;){vdp2_sync();vdp2_sync_wait();}
}
