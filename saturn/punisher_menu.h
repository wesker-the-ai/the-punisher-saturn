/* The menus of the Saturn version (Play Game / Options, after the Mega Drive
 * version), drawn with the game's own tall font into the scroll 1 cells of a
 * picture latch (punisher_video.h): the game's memory is neither read nor
 * written. Plain C, no hardware. */
#ifndef PUNISHER_MENU_H
#define PUNISHER_MENU_H
#include <stdint.h>
enum { PUNISHER_MENU_BUTTONS=6 };       /* A B C X Y Z */
enum { PUNISHER_ACTION_SPECIAL, PUNISHER_ACTION_ATTACK, PUNISHER_ACTION_JUMP, PUNISHER_ACTIONS };
typedef struct {
    /* The arcade's own settings, as it saves them (its system configuration menu); defaults 3, 1, 1, 1. */
    uint8_t difficulty;                 /* 0 (extra easy) .. 7 (hardest) */
    uint8_t lives;                      /* 0..3: one to four */
    uint8_t extend;                     /* 0 800000, 1 1800000, 2 2800000 points, 3 never */
    uint8_t player_select;              /* 0 or 1 */
    uint8_t credits;                    /* 0: free play, Start alone begins, joins and continues; 1..9: games each player may begin, join or continue from Play Game on (the game takes coins and the program puts one in for him each time) */
    uint8_t swap;                       /* 1: the first pad plays Nick Fury (the game's second player) and the second pad The Punisher */
    uint8_t voices;                     /* 0: the voices of the World version, 1: those of the Japanese one (the same sound ROM has both; the game asks by its region byte, punisher_sound_voices). Where hud_arcade was: a file saved before has 0 here */
    uint8_t button[PUNISHER_ACTIONS];   /* which button (0 A .. 5 Z) does each action */
    uint8_t language;                   /* punisher_lang.h: 0 English, 1 Spanish, 2 Japanese (texts of the story; the rest stays in English) */
    uint8_t region;                     /* REGION: the region byte of the program (punisher_lang.h: 0 Japan, 1 USA, 2 World = ETC, 8 Hispanic); only the regions the disc has (REGION.BIN) can be chosen */
} PunisherSettings;
typedef struct {
    uint8_t screen,row,changed;
    uint8_t stage_select;               /* the stage select page exists, to the right of the options pages */
    uint8_t stage;                      /* with PUNISHER_MENU_PLAY: the stage byte the game starts at (0..5; 7 the bonus stage) */
    uint8_t area;                       /* and the area of that stage, 0 the first (punisher_area_data.h has how many each stage has) */
    uint8_t stage_at;                   /* the stage select page: 0..5 the stages, 6 the bonus stage */
    PunisherSettings settings;
    /* The sound test: the game's codes, set by the caller after punisher_menu_open (none: the rows show dashes). */
    const uint16_t *music,*sound;
    uint16_t musics,sounds,music_at,sound_at;
    uint16_t play;                      /* with PUNISHER_MENU_SOUND: the code to sound */
    uint16_t play_sound;                /* and 0 for a music, or 1 + its place in sound[] */
    const uint8_t *sound_sets;          /* for each of sound[]: which of the game's sets of effects have it, a bit each (0: menu and attract mode, 1..6: the stages) */
    uint8_t sets;                       /* how many sets the disc has */
    uint8_t sound_set;                  /* the SOUND SET row: 0 every effect there is; n: only those of set n-1, as they sound in it (each set has its own quality: the caller plays them from that set) */
    uint8_t regions,region_id[4];       /* REGION: how many regions the disc has and their region bytes, set by the caller after punisher_menu_open; fewer than two: no such row */
    uint8_t memory_load;                /* the SYSTEM MEMORY row: 0 SAVE, 1 LOAD; with PUNISHER_MENU_MEMORY the one to do */
    uint8_t memory_note;                /* what the caller says of it: 0 nothing, 1 OK, 2 NO DATA, 3 NO SPACE, 4 FAILED, 5 NO MEMORY */
    uint8_t free_play;                  /* set by the caller: FREE PLAY is one more value of CREDITS, right of 9 (unlocked for good); otherwise only the hidden way puts it */
    uint8_t unlocked;                   /* set and taken away by the caller: the notice in place of Play Game / Options; bit 1 STAGE SELECT, bit 2 FREE PLAY */
    uint8_t arcade;                     /* set by the caller: the arcade mode is on (credits come from L and R: the CREDITS row says so and cannot be changed) */
    uint8_t arcade_note;                /* the sign at the bottom right, set and taken away by the caller: 0 none, 1 ARCADE MODE ENABLED, 2 ARCADE MODE DISABLED */
    /* The two hidden gestures of the options pages (punisher_menu_step). */
    uint8_t pages_held,pages_spoilt;    /* L and R as they were at the last call; held together, or used by a gesture: letting go turns no page */
    uint8_t arcade_count;               /* up, down, up... with L and R held: how many so far */
    uint8_t stages_at,stages_idle;      /* R Y L X A B R: how many so far, and calls since the last one */
} PunisherMenu;
enum { PUNISHER_MENU_UP=1, PUNISHER_MENU_DOWN=2, PUNISHER_MENU_LEFT=4, PUNISHER_MENU_RIGHT=8, PUNISHER_MENU_OK=16, PUNISHER_MENU_BACK=32, PUNISHER_MENU_PAGE_LEFT=64, PUNISHER_MENU_PAGE_RIGHT=128,
       PUNISHER_MENU_X=256, PUNISHER_MENU_Y=512, PUNISHER_MENU_A=1024 };   /* L, R; X, Y; A (which is also OK): only the gestures tell them apart */
/* SOUND, MEMORY, ARCADE, STAGES: the menu stays open. ARCADE: the gesture that turns the arcade mode on or off was made
 * (L and R held: up, down, six times each; the cursor stays where it is). STAGES: the one that opens the stage select
 * (R, Y, L, X, A, B, R, less than a second from one to the next): the page exists from now on and the menu is on it. */
enum { PUNISHER_MENU_STAY, PUNISHER_MENU_PLAY, PUNISHER_MENU_CLOSE, PUNISHER_MENU_SOUND, PUNISHER_MENU_MEMORY, PUNISHER_MENU_ARCADE, PUNISHER_MENU_STAGES };
void punisher_settings_default(PunisherSettings *);
void punisher_menu_open(PunisherMenu *,const PunisherSettings *,unsigned stage_select);
/* Called once a frame. pressed: buttons that went down since the last call; held: those that are down. L and R turn
 * the page when they are let go, and only if the other one was not pressed meanwhile.
 * PUNISHER_MENU_PLAY: start a game; PUNISHER_MENU_CLOSE:
 * back to the game's attract mode. In both cases menu->settings are the ones to use and menu->changed says
 * whether a setting the game reads at power on (difficulty) is different from the ones given at open. */
int punisher_menu_step(PunisherMenu *,unsigned pressed,unsigned held);
/* cells: the scroll 1 entries of the latch, per_row x rows of them (game byte order: tile code, attribute);
 * blank: the entry of an empty cell. Options hides everything that was in the layer (the logo). */
void punisher_menu_draw(const PunisherMenu *,uint32_t *cells,unsigned per_row,unsigned rows,uint32_t blank);
#endif
