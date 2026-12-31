/* Sound on the Saturn: the game's sound packets become SCSP clips and CD audio.
 *
 * The arcade board has a sound CPU that reads 16-byte packets from shared RAM
 * (F18001..F1801F, odd bytes; the 68000 writes byte 15 last). Bytes 0-1 are a
 * code and byte 7 a position (0 left .. 0x10 centre .. 0x20 right). Here there
 * is no sound CPU: each effect was recorded once from MAME and is a PCM clip
 * in SCSP RAM, and each music is a CD audio track (tools/sound_pack.py writes
 * both, and the tables this file reads at the start of SCSP RAM).
 *
 *   FF00  everything stops          FF05  the music stops
 *   FF02  one track goes silent     FF07  the music fades out (in one or two seconds)
 *   a music code replaces the music; an effect code restarts that effect if it
 *   is still sounding, and takes its fixed tracks from the others by priority,
 *   as on the arcade (punisher_sound.c, tracks_free).
 * Measured on the arcade sound board in MAME (analysis/avance_81.md).
 *
 * The SCSP driver core and the CD commands follow saturn/audio/sat_scsp.c and
 * sat_cdda.c of the cps2saturn kit (MIT, (c) 2026 lamb2k and cps2saturn
 * contributors). */
#ifndef PUNISHER_SOUND_H
#define PUNISHER_SOUND_H
#include <stdint.h>
#define PUNISHER_SOUND_RAM_BYTES 0x80000u
/* Sound CPU parked on one instruction, SCSP on, every slot silent. Call it
 * before anything else uses the SMPC (it sends two SMPC commands). */
void punisher_sound_park(void);
/* Part of SND.BIN into SCSP RAM (offset and bytes even). */
void punisher_sound_ram(uint32_t offset,const uint8_t *data,uint32_t bytes);
/* After the whole of SND.BIN: 0 if its tables are there. */
int punisher_sound_start(void);
/* The packet the game has just completed: the 32 bytes at F18000 (odd ones count). Only queues it. */
void punisher_sound_packet(const uint8_t *shared);
/* Once per vertical blank: queued packets, voices, the fade and the CD command. */
void punisher_sound_frame(void);
/* [0] packets [1] effects started [2] voices taken from a sounding effect [3] codes without sound
 * [4] queue overflows [5] CD commands sent [6] musics started [7] last code [8] musics asked for again by the watch
 * [9] last drive report (status<<8|track) [10] free [11] sets of effects loaded [12] effects without a track of their own. */
extern volatile uint32_t punisher_sound_diag[13];
/* Pause of the Saturn version: silence and the CD held, then both back. Taken at the next vertical blank. */
void punisher_sound_pause(int on);
/* As the game's FF00, for a reset: taken at the next vertical blank. */
void punisher_sound_quiet(void);
/* Whether an effect that ends by itself is still sounding, or about to. */
int punisher_sound_sounding(void);
/* The menu's sound test: this code (a music or an effect of the set loaded) sounds from the next frame, pause or not. */
void punisher_sound_test(unsigned code);
/* Which voices sound, whatever the game asks for: the game picks the code by its region byte (0x22-0x2F Japan,
 * 0xB0-0xBD elsewhere, one for one: ROM 51c0-5340 and 10d0e); the set of effects loaded has one of the two. */
void punisher_sound_voices(int japanese);
/* Another set of effects (tools/sound_pack.py --sets): hold returns once every voice is off and the music paused;
 * then the caller rewrites SCSP RAM with punisher_sound_ram; resume reads the new tables and starts the music that
 * was wanted again. Call both from the game's context, not from an interrupt. */
void punisher_sound_hold(void);
void punisher_sound_resume(void);
/* Before punisher_sound_resume: which set of effects was loaded (0: the attract mode's), for the music that usually
 * comes first with it: the drive goes to its track at once (punisher_cue_data.h of tools/sound_next.py, if there). */
void punisher_sound_loaded(unsigned set);
/* Whether the game has asked for a music since the last punisher_sound_quiet (after its reset: the attract mode has begun). */
int punisher_sound_music_asked(void);
/* 1: from now on nothing the game asks for sounds (it runs unseen toward the area chosen in the stage select).
 * 0: sound again, starting the repeating music it last asked for meanwhile, if nothing stopped it. */
void punisher_sound_skip(int on);
/* A music the menu started goes on when the game asks for it (punisher_sound.c). */
void punisher_sound_keep(unsigned code);
/* The menu opens (1) or closes (0): while it is open the game's musics are kept, not played; the last one sounds when
 * it closes, unless drop. */
void punisher_sound_menu(int open,int drop);
#endif
