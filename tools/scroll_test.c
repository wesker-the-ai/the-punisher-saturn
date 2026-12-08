#include "cpsdash_scroll.h"
CpsDashVideoRam scroll_video;
uint16_t scroll_regs[64],scroll_background[384],scroll_pixels[384];
uint8_t scroll_front[384];
CpsDashScrollLine scroll_line_result;
uint32_t scroll_y,scroll_layer,scroll_unmap_odd;
int scroll_return;
static uint32_t mapper(void *p,uint16_t code)
{(void)p;return scroll_unmap_odd&&(code&1)?UINT32_MAX:code;}
void scroll_test_background(void)
{scroll_return=cpsdash_background_line(&scroll_video,scroll_regs,scroll_y,mapper,0,
    (const uint8_t *)0x02000000,0x400000,scroll_background,scroll_front);}
void scroll_test_layer(void)
{
    scroll_return=cpsdash_scroll_line(&scroll_video,scroll_regs,scroll_layer,scroll_y,
        mapper,0,&scroll_line_result);
    if(!scroll_return)scroll_return=cpsdash_scroll_sample(&scroll_line_result,
        (const uint8_t *)0x02000000,0x400000,scroll_pixels);
}
