#ifndef PUNISHER_LANG_H
#define PUNISHER_LANG_H
#include <stdint.h>
/* LANGUAGE with the World program alone (analysis/avance_106.md). The World ROM holds texts and drawing routines of
   every language; which ones are asked for is decided by a few tables and constants of its regional block. This
   changes them in the copy of the program in memory. Call it with the game stopped (before a reset of the game). */
#define PUNISHER_LANG_ENGLISH 0
#define PUNISHER_LANG_SPANISH 1
#define PUNISHER_LANG_JAPANESE 2
#define PUNISHER_LANGS 3
/* fit: also move in the texts that start or end outside the Saturn picture (352 of the board's 384 pixels). */
void punisher_lang_apply(uint8_t *program,int language,int fit);
/* REGION (analysis/avance_109.md): what else the program of another region has different, from that program itself:
   a file made from the ROMs the user has (tools/region_table.py), with the bytes of each region for a few places of
   the World program. The region byte ada75: 0 Japan, 1 USA, 2 World (ETC), 8 Hispanic. LANGUAGE does not touch it:
   the places of the game that look at it because of the text look at a byte of their own (punisher_lang_apply). */
#define PUNISHER_REGION_JAPAN 0u
#define PUNISHER_REGION_USA 1u
#define PUNISHER_REGION_WORLD 2u
#define PUNISHER_REGION_HISPANIC 8u
#define PUNISHER_REGION_FILE_BYTES 256u
unsigned punisher_region_count(const uint8_t *file);                 /* 0: no file, or not one */
unsigned punisher_region_id(const uint8_t *file,unsigned index);    /* the region byte of the index-th region of the file */
void punisher_region_apply(uint8_t *program,const uint8_t *file,unsigned region);   /* region: its region byte; after punisher_lang_apply or before, with the game stopped */
extern unsigned char punisher_lang_fit;    /* set by punisher_lang_apply; lives with the translated code (punisher_lang_code.h) */
#endif
