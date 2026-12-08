#ifndef PUNISHER_SCREEN_H
#define PUNISHER_SCREEN_H
/* Saturn side of the picture plan (punisher_video.h): the hardware the plan
 * writes to, and the registers and VDP1 command list for each picture.
 *
 * VDP2: registers through libyaul's shadow copy, committed at the next
 * vertical blank. VDP1: one-cycle automatic drawing; two command lists, the
 * one not being drawn is rewritten and then selected with one word, so the
 * list is never changed under the plotter. A list written during frame F is
 * drawn in F+1 and shown in F+2, one frame after the VDP2 registers set at
 * the same time: the same lag the arcade board has between its object list
 * and its scroll maps. */
#include "punisher_video.h"
enum {
    PUNISHER_SCREEN_SPRITE_TILES=3400,
    PUNISHER_SCREEN_BACK=0x68400        /* VDP2 video memory: back colour word */
};
/* Display off, memory cleared, formats set. Call with interrupts running. */
void punisher_screen_init(void);
volatile uint16_t *punisher_screen_vram2(void);
volatile uint16_t *punisher_screen_cram(void);
volatile uint16_t *punisher_screen_textures(void);
volatile uint16_t *punisher_screen_cluts(void);
void punisher_screen_present(const PunisherVideoFrame *frame);
/* The same in two parts: the sprite list (any processor, once the picture is made) and the rest (master). */
void punisher_screen_sprites(const PunisherVideoFrame *frame);
void punisher_screen_planes(const PunisherVideoFrame *frame);
/* Nothing but the back colour on screen until the next punisher_screen_present (punisher_video_hide). */
void punisher_screen_hide(void);
/* The plan writes a copy of colour memory (punisher_screen_cram). After a picture: hand over the plan's cram_dirty
 * (taken and cleared). In the vertical blank: punisher_screen_blank writes those groups to colour memory. */
void punisher_screen_colours(volatile uint32_t *dirty);
void punisher_screen_blank(void);
/* Up to five 8-digit hexadecimal rows on a black panel over the picture,
 * for a stop report. Works with interrupts masked. */
void punisher_screen_report(const uint32_t *values,unsigned count);
/* Loading screen: columns x 2 cells of 8x8, 16 colours (32 bytes each, top row first), centred on black; 16 colours.
 * Uses cells and names of video memory: start the picture plan again (punisher_video_init) before the next picture. */
void punisher_screen_loading(const uint8_t *cells,unsigned columns,const uint16_t *colours,int corner);
#endif
