/* PC stand-in for <yaul.h>: only what the pure picture-preparation sources
 * (saturn/punisher_cells.c) need. Same pattern-name layout as libyaul's
 * VDP2_SCRN_PND_CONFIG_8 with colour RAM mode 1. Not used on Saturn. */
#ifndef HOST_STUB_YAUL_H
#define HOST_STUB_YAUL_H
#include <stdint.h>
#include <stddef.h>
#define VDP2_SCRN_PND_CONFIG_8(cram_mode,cpd_addr,pal_addr,vf,hf,pr,cc) \
    ((((uint32_t)(vf)&1u)<<31)|(((uint32_t)(hf)&1u)<<30)|(((uint32_t)(pr)&1u)<<29)|(((uint32_t)(cc)&1u)<<28)| \
     (((((uint32_t)(pal_addr))>>5)&0x7fu)<<16)|((((uint32_t)(cpd_addr))>>5)&0x7fffu))
#endif
