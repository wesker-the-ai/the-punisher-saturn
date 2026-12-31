/* The game's status display on a 352-pixel screen. The board shows 384
 * pixels and keeps the display 8 pixels from each side; the Saturn picture
 * is the middle 352, so one column of scroll 1 cells is lost on each side:
 * the left third of the first player's and his enemy's portraits, the first
 * letter of the enemy's name, the end of the second player's score and
 * energy bar, half of each grenade count. This moves those rows one cell
 * towards the middle, in a copy of the visible cells (the picture latch):
 * the game's memory is not touched. Plain C, no hardware.
 *
 * cells: 44 x rows visible scroll 1 entries (tile code << 16 | attribute).
 * left, right: 2 x rows entries: for each row the entry of the column just
 * outside the screen on that side, then (from [rows] on) of the column two
 * outside: weapon icons are two cells out. Only with the game's display on
 * (the best score, CAP-n or HI-n, on the top row): any other screen is left
 * as it is. On each row and side, what is outside comes in and the side's
 * first blank cells from the edge go, so only what touches the edge moves;
 * where a side has no blank cell (an energy bar that reaches the clock, a
 * boss's bar) cells of the bar are left out instead: a player's bar is 16
 * cells long instead of 17. A line of dialogue is never touched (those that
 * do not fit are moved in the program's text tables, saturn/punisher_lang.c). */
#ifndef PUNISHER_HUDFIT_H
#define PUNISHER_HUDFIT_H
#include <stdint.h>
enum { PUNISHER_HUDFIT_COLUMNS=44, PUNISHER_HUDFIT_ROWS=28 };
void punisher_hud_fit(uint32_t *cells,const uint32_t *left,const uint32_t *right);
/* "n STAGE CLEAR" as "STAGE n CLEAR", in the same cells (the home version's wording). */
void punisher_clear_fit(uint32_t *cells);
/* "n PLAYER PROFILE" (the character pages of the attract mode) as "PLAYER n PROFILE": the digit after the first word,
 * with the same gaps and in the same cells. swap: the other digit (the pads are exchanged). */
void punisher_profile_fit(uint32_t *cells,int swap);
/* The big signs of the player select screen, over the portrait of whoever is not playing: INSERT COIN / FOR nP (one
 * cell outside the 352 pixels on each side) or PRESS / nP START. Each is written again whole inside the picture, the
 * player named "nP", as there. mode_left, mode_right: PUNISHER_SIGN_KEEP the sign the game wrote, or another one in its place.
 * swap: the other digit. */
enum { PUNISHER_SIGN_KEEP, PUNISHER_SIGN_PRESS, PUNISHER_SIGN_INSERT, PUNISHER_SIGN_BLANK };
void punisher_select_fit(uint32_t *cells,unsigned mode_left,unsigned mode_right,int swap);
#endif
