#ifndef PUNISHER_VIDEO_H
#define PUNISHER_VIDEO_H
/* Incremental Saturn picture plan. Pure C shared by the console and the PC
 * model (tools/host/video_model.c): it writes video memory only through
 * the pointers it is given and touches no register.
 *
 * VDP2: NBG0 scroll 2 (line scroll), NBG1 the copy of the layer just below
 * the sprites that must hide them (priority masks), NBG2 scroll 1, NBG3
 * scroll 3. Each plane mirrors the game's map; every picture only the
 * entries inside the visible window that changed are written. Layer order
 * becomes plane and sprite priorities.
 * VDP1: 16x16 tiles stay resident; only new ones are fetched.
 * Graphics are fetched through a callback (the packed store, or a plain
 * file on PC). Crop: CPS x 16..367 on a 352x224 screen. No compact HUD yet. */
#include <stdint.h>
#include <stddef.h>
#include "cpsdash_objects.h"
enum {
    PUNISHER_VIDEO_HASH=4096,           /* background elements resident at once */
    PUNISHER_VIDEO_SPRITE_HASH=4096,
    PUNISHER_VIDEO_SPRITES=512,         /* tiles in one picture */
    /* VDP2 video memory layout, byte offsets in its 512 KiB. */
    PUNISHER_VIDEO_CELLS=0x00000,       /* 256 KiB of 8x8 cells, 32 bytes each */
    PUNISHER_VIDEO_CELL_COUNT=8192,
    PUNISHER_VIDEO_MAP1=0x40000,        /* scroll 1: one page of 64x64 names */
    PUNISHER_VIDEO_MAP2=0x44000,        /* scroll 2: one plane of 2x2 pages */
    PUNISHER_VIDEO_MAP3=0x48000,        /* scroll 3: four planes of 2x2 pages */
    PUNISHER_VIDEO_MAP_HIGH=0x58000,    /* copy above the sprites: up to four planes */
    PUNISHER_VIDEO_LINES=0x68000,       /* line scroll tables: 224 entries of 4 bytes each */
    PUNISHER_VIDEO_LINE_TABLES=3,       /* used in turn: one on screen, one waiting for the vertical blank, one being written */
    PUNISHER_VIDEO_LINE_STEP=0x800      /* from one to the next; the back colour is after the first (punisher_screen.h) */
};
/* Bytes at `offset` of the original graphics file, readable up to the end
 * of the element (64, 128 or 512 bytes). 0 if unavailable. */
typedef const uint8_t *(*PunisherVideoGet)(void *context,uint32_t offset);
typedef struct {
    uint8_t enabled,priority,char_2x2,plane_2x2,line_scroll;
    uint16_t scroll_x,scroll_y;         /* pixels; scroll_x unused with line scroll */
    uint32_t plane[4];                  /* byte offsets of planes A,B,C,D */
} PunisherVideoPlane;
/* Scroll 1 tiles that are not the game's (the PAUSE sign of the Saturn version): when this is set, the codes from
 * PUNISHER_VIDEO_EXTRA on are tiles of 64 bytes here, in the layout of the game's (two halves of 8 rows of 4 bytes). */
enum { PUNISHER_VIDEO_EXTRA=0xff00 };
extern const uint8_t *punisher_video_extra;
/* Called, when set, before the plan empties its store of cells or of sprite tiles: what is on screen is about to be
 * overwritten piece by piece, so the owner hides the picture until the next one is presented. */
extern void (*punisher_video_hide)(void);
typedef struct {int16_t x,y;uint16_t slot;uint8_t palette,flip_x,flip_y;} PunisherVideoSprite;
typedef struct {
    PunisherVideoPlane plane[4];        /* NBG0..NBG3 */
    uint8_t sprite_priority;
    uint16_t back;                      /* RGB555 */
    uint32_t lines;                     /* byte offset of this picture's line scroll table */
    uint32_t sprites;                   /* bottom first */
    PunisherVideoSprite sprite[PUNISHER_VIDEO_SPRITES];
    /* What this picture cost. */
    uint32_t names_written,elements_fetched,tiles_fetched,colours_written,cell_flushes,sprite_flushes,dropped_tiles;
} PunisherVideoFrame;
typedef struct {
    volatile uint16_t *vram2;           /* VDP2 video memory, 16-bit words */
    volatile uint16_t *cram;            /* 2048 colours, mode 1 */
    volatile uint16_t *textures;        /* VDP1: sprite_capacity tiles of 128 bytes */
    volatile uint16_t *cluts;           /* VDP1: 32 tables of 16 colours */
    PunisherVideoGet get;void *context;
    uint32_t sprite_capacity;
    /* Background elements: key -> first cell. */
    uint32_t cell_key[PUNISHER_VIDEO_HASH];uint16_t cell_slot[PUNISHER_VIDEO_HASH];
    uint32_t cell_next,cell_entries;
    /* What each map entry in video memory currently shows: the four bytes of
     * the game's entry, all ones = unknown. [3] is the copy above sprites. */
    uint32_t shadow[4][4096];
    uint32_t high_layer;uint16_t high_mask[4];
    uint16_t sprite_key[PUNISHER_VIDEO_SPRITE_HASH],sprite_slot[PUNISHER_VIDEO_SPRITE_HASH];
    uint32_t sprite_next,sprite_entries;
    uint32_t raw_bytes[1536];           /* the six palette pages as last copied (game byte order) */
    uint32_t palette_dirty[6];          /* per page: groups of 16 colours to convert */
    uint32_t refresh;                   /* next group (0..191) of the rolling conversion: 8 groups more with every picture, so that a colour lost on the way to the screen comes back by itself */
    uint32_t cram_dirty[4];             /* groups of 16 entries written to cram since the owner last cleared them (cram may be a copy that goes to colour memory in the vertical blank) */
    uint32_t raw_valid;
    uint16_t line_shown[PUNISHER_VIDEO_LINE_TABLES][224];uint8_t line_valid[PUNISHER_VIDEO_LINE_TABLES];   /* line scroll tables as written */
    uint32_t line_table;                /* the last one written */
} PunisherVideo;
/* Pointers must stay valid; sprite_capacity is at most 4094 tiles. */
int punisher_video_init(PunisherVideo *,volatile uint16_t *vram2,volatile uint16_t *cram,
    volatile uint16_t *textures,volatile uint16_t *cluts,uint32_t sprite_capacity,
    PunisherVideoGet get,void *context);
/* video_ram: the game's 192 KiB; regs: CPS-A then CPS-B registers;
 * objects: the 2 KiB list copied at the previous vertical blank;
 * palette: the 6144 bytes copied at the last palette base write, or 0 when
 * the pages were handed over with punisher_video_palette as they were copied.
 * video_ram must be aligned to 4 bytes.
 * Returns 0; -1 arguments; -2 layer control without exactly one sprite
 * slot; -3 graphics unavailable; -4 one picture exceeds a resident store. */
int punisher_video_update(PunisherVideo *,const uint8_t *video_ram,const uint16_t regs[64],
    const uint8_t *objects,const uint8_t *palette,PunisherVideoFrame *out);
/* Everything a picture needs, copied at one moment so that the picture can
 * be prepared later or by the other processor while the game goes on: the
 * registers, the object list, the visible entries of each map (in the order
 * the plan scans them), the line positions and the colours that changed. After the copy the plan reads nothing else of the game. */
typedef struct {
    uint16_t regs[64],line_x[224],back_raw,map_first[3];
    uint8_t map_valid[3];
    uint32_t objects[0x200];
    uint32_t entries[46*29+64*15+64*8];  /* the most each layer can show: 8x8, 16x16 with line scroll, 32x32 */
    uint32_t colours[1536],marks[6];
} PunisherVideoLatch;
/* Same arguments as punisher_video_update; the palette pages must have been
 * handed over with punisher_video_palette. Touches only the palette part of
 * the plan state, so it may run while a picture is being prepared from
 * another latch. */
void punisher_video_latch(PunisherVideo *,const uint8_t *video_ram,const uint16_t regs[64],
    const uint8_t *objects,PunisherVideoLatch *latch);
/* The scroll 1 entries just outside the screen on each side, for the first `rows` visible rows, as the latch holds
 * its own (saturn/punisher_hudfit.h). 0: no scroll 1 map, or it does not stand on a cell boundary (then the latch
 * has more than 44 entries a row). */
int punisher_video_scroll1_edges(const uint8_t *video,const uint16_t regs[64],uint32_t *left,uint32_t *right,unsigned rows);
/* The picture of a latch: same result and return values as punisher_video_update. */
int punisher_video_update_latched(PunisherVideo *,const PunisherVideoLatch *latch,PunisherVideoFrame *out);
/* The board copied palette page 0..5 from source (1 KiB, game byte order). */
void punisher_video_palette(PunisherVideo *,const uint8_t *source,unsigned page);
uint16_t punisher_video_rgb555(uint16_t raw);
#endif
