/* See punisher_sound.h. */
#include <yaul.h>
#include "punisher_sound.h"

#ifndef PUNISHER_SOUND_HOST        /* tools/host/sound_check.c puts plain memory there */
#define RAM16(o) (*(volatile uint16_t *)(0x25A00000u+(o)))
#define SLOT(n,r) (*(volatile uint16_t *)(0x25B00000u+0x20u*(n)+(r)))
#define MIXER (*(volatile uint16_t *)0x25B00400u)
#define CD_HIRQ (*(volatile uint16_t *)0x25890008u)
#define CD_CR1 (*(volatile uint16_t *)0x25890018u)
#define CD_CR2 (*(volatile uint16_t *)0x2589001cu)
#define CD_CR3 (*(volatile uint16_t *)0x25890020u)
#define CD_CR4 (*(volatile uint16_t *)0x25890024u)
#endif
#define HIRQ_CMOK 0x0001u
#define KEY_EXECUTE 0x1000u
#define KEY_ON 0x0800u
#define PCM8 0x0010u
#define LOOP_NORMAL 0x0020u
#define TABLE 0x20u                 /* 'PSND', version, clips, musics, 0; then 16 bytes per clip from 0x30, 4 per music */
#define CLIPS 0x30u
#define VOICES 14u                  /* slots 0..13; 16 and 17 carry the CD audio level */
#define QUEUE 16u
#define TWICE 8u                    /* 3 dB in steps of the slot's level */
#ifndef PUNISHER_VOICE_ATTR
#define PUNISHER_VOICE_ATTR __attribute__((section(".cart_data"),aligned(4)))
#endif
#include "punisher_voices_data.h"

volatile uint32_t punisher_sound_diag[13];
/* A voice is keyed on only if its slot has been keyed off since a frame before: on the console the SCSP looks at the
 * keys once per sample, and a key off and on inside one sample does not restart the voice (emulators restart it).
 * left: frames of sound to go; rest: frames until the slot can be keyed on; next: code waiting for that (0xffff none).
 * tracks, priority: what it holds, sounding or waiting, of the arcade's voices (below), and held for how many frames
 * more; tl: its level; twice: it holds the second half of its tracks too, and sounds 3 dB louder for that. */
static struct{uint32_t tracks;uint16_t code,left,next,held;uint8_t loop,rest,next_position,priority,tl,twice;}voice[VOICES];
#define FREE(n) (!voice[n].left&&!voice[n].loop&&voice[n].next==0xffffu)
static volatile uint16_t queue[QUEUE][2];
static volatile uint8_t queue_in,queue_out;
static uint16_t clips,musics,command[4];
static uint8_t ready,want,music_on,muted,level_now;
static uint32_t fade_level,fade_step;
static uint8_t fading;
/* The music that should be sounding, for the watch on the drive and to start it again after a set of effects is loaded. */
static uint16_t play_command[4];static uint8_t track_now,once_now,seen_play,watch,idle;
static volatile uint8_t hold;          /* 1 asked to fall silent, 2 silent (SCSP RAM may be rewritten) */
int punisher_sound_sounding(void)
{
    unsigned n;
    for(n=0;n<VOICES;n++)if((*(volatile uint16_t *)&voice[n].left&&!voice[n].loop)||*(volatile uint16_t *)&voice[n].next!=0xffffu)return 1;
    return 0;
}
static volatile uint8_t pause_wanted,pause_now,quiet_wanted;   /* pause_wanted: 1 pause, 2 resume */
void punisher_sound_pause(int on){if(ready)pause_wanted=(uint8_t)(on?1:2);}
static volatile uint8_t music_asked;   /* a music since the last punisher_sound_quiet */
static volatile uint8_t skipping;static volatile uint16_t skip_music;
static volatile uint16_t keep_music=0xffffu;static uint16_t keep_left;
void punisher_sound_quiet(void){music_asked=0;skipping=0;keep_music=0xffffu;if(ready)quiet_wanted=1;}
/* The music code is sounding already (the menu started it) and the game is about to ask for it: until it does, its
 * "everything off" stops the effects only, and its request for that music changes nothing. Any other music, a
 * music stop or ten seconds end this. */
void punisher_sound_keep(unsigned code){if(ready){keep_left=600u;keep_music=(uint16_t)code;}}
int punisher_sound_music_asked(void){return music_asked;}
/* With the menu open the game may be starting again behind it: a music it asks for then is not played (the menu's
 * own may be sounding: the sound test, the player select screen) but kept, and played when the menu closes. */
static volatile uint8_t menu_open,menu_closed;static volatile uint16_t held_music=0xffffu;
void punisher_sound_menu(int open,int drop)
{
    if(!ready)return;
    if(open){held_music=0xffffu;menu_open=1;}
    else{if(drop)held_music=0xffffu;if(menu_open){menu_open=0;menu_closed=1;}}
}
static volatile uint16_t test_wanted;  /* code + 1 */
void punisher_sound_test(unsigned code){if(ready)test_wanted=(uint16_t)(code+1u);}
static uint8_t voices_ja;
void punisher_sound_voices(int japanese){voices_ja=(uint8_t)(japanese!=0);}
static unsigned voice_code(unsigned code)
{
    if(code>=0x22u&&code<=0x30u)code+=0x8eu;
    if(code>=0xb0u&&code<=0xbeu&&voices_ja)code-=0x8eu;
    return code;
}

void punisher_sound_park(void)
{
    unsigned n,i;
    smpc_smc_sndoff_call();
    RAM16(0)=0x0007u;RAM16(2)=0xfffcu;      /* 68000 reset: stack pointer */
    RAM16(4)=0x0000u;RAM16(6)=0x0010u;      /* and program counter */
    RAM16(0x10)=0x60feu;                    /* bra.s to itself */
    smpc_smc_sndon_call();
    MIXER=0x0200u|0xfu;                     /* 512 KB of RAM, master volume full */
    for(n=0;n<32;n++)for(i=0;i<0x18;i+=2)SLOT(n,i)=0;
    SLOT(0,0)=KEY_EXECUTE;
}
void punisher_sound_ram(uint32_t offset,const uint8_t *data,uint32_t bytes)
{
    uint32_t i;
    for(i=0;i+1<bytes&&offset+i<PUNISHER_SOUND_RAM_BYTES;i+=2)RAM16(offset+i)=(uint16_t)((data[i]<<8)|data[i+1]);
}
static void cd_level(unsigned level)
{
    if(level==level_now)return;
    level_now=(uint8_t)level;
    SLOT(16,0x16)=(uint16_t)((level<<5)|0x1fu);   /* left input, hard left */
    SLOT(17,0x16)=(uint16_t)((level<<5)|0x0fu);   /* right input, hard right */
}
static unsigned cd_step(uint32_t level)        /* the arcade fades in a straight line; the SCSP has steps of 6 dB: the nearest */
{
    unsigned n=7;uint32_t least=46341u;       /* 65536 at -3 dB */
    while(n&&level<least){n--;least>>=1;}
    return n;
}
static uint16_t last_music,cue_set_music;static int cue_next(void);
int punisher_sound_start(void)
{
    if(RAM16(TABLE)!=0x5053u||RAM16(TABLE+2)!=0x4e44u||RAM16(TABLE+4)!=1u)return 1;
    clips=RAM16(TABLE+6);musics=RAM16(TABLE+8);
    {unsigned n;for(n=0;n<VOICES;n++)voice[n].next=0xffffu;}
    level_now=0xff;fade_level=0xffffu;cd_level(7);
    last_music=cue_set_music=0xffffu;cue_next();
    ready=1;return 0;
}
/* Skipping: the game runs unseen and unheard toward the area chosen in the stage select. Its codes are not sounded;
 * the music it last asked for, if it is one that repeats and nothing stopped it since, starts when the skip ends. */
/* skipping: 1 asked, 2 on (everything silent), 3 to end */
void punisher_sound_skip(int on){if(!ready)return;if(on){skip_music=0xffffu;skipping=1;}else if(skipping)skipping=3;}
void punisher_sound_packet(const uint8_t *shared)
{
    unsigned next=(queue_in+1u)%QUEUE;
    if(skipping==1u||skipping==2u){
        unsigned code=(unsigned)((shared[1]<<8)|shared[3]),n;
        if(code==0xff00u||code==0xff05u||code==0xff07u)skip_music=0xffffu;
        else if(code<0xff00u)for(n=0;n<musics;n++){
            uint32_t row=CLIPS+clips*16u+n*4u;
            if(RAM16(row)==code){skip_music=(uint16_t)((RAM16(row+2)&1u)?0xffffu:code);break;}   /* one that plays once would be over by now */
        }
        return;
    }
    if(next==queue_out){punisher_sound_diag[4]++;return;}
    {
        /* Bytes 3 and 4 are the step of a fade, byte 4 the track to silence; an effect has its position in byte 7 and
         * whether it takes twice its tracks in byte 6. */
        unsigned code=(unsigned)((shared[1]<<8)|shared[3]);
        queue[queue_in][0]=(uint16_t)code;
        queue[queue_in][1]=(uint16_t)(code==0xff07u?(shared[7]<<8)|shared[9]:code==0xff02u?shared[9]:(shared[13]<<8)|shared[15]);
    }
    queue_in=(uint8_t)next;
}
static void voice_stop(unsigned n)
{
    SLOT(n,0)=(uint16_t)((SLOT(n,0)&~KEY_ON)|KEY_EXECUTE);
    voice[n].left=0;voice[n].loop=0;voice[n].rest=1;voice[n].next=0xffffu;voice[n].tracks=0;
}
/* The arcade's sound program gives every effect fixed tracks, the voices of its chip, and a priority: an effect takes
 * a track unless one of higher priority still sounds there, and cuts what does. One that gets no track is not heard.
 * FF02 silences the track in its byte 4 (always the 11th: the long sounds, a flame, a lift). Measured with its
 * program running, 5274 pairs of effects without an exception (tools/sound_voices.py writes the table, with the time
 * each one holds its tracks). Here a clip holds all the parts of an effect: it sounds on while it has any of its tracks. */
static void tracks_free(uint32_t tracks)
{
    unsigned n;
    for(n=0;n<VOICES;n++){
        if(!(voice[n].tracks&tracks))continue;
        voice[n].tracks&=~tracks;
        if(!voice[n].tracks){voice_stop(n);continue;}
        if(voice[n].twice){                /* a half of it goes on */
            voice[n].twice=0;voice[n].tl=(uint8_t)(voice[n].tl>0xffu-TWICE?0xffu:voice[n].tl+TWICE);
            if(voice[n].left||voice[n].loop)SLOT(n,0x0c)=voice[n].tl;
        }
    }
}
/* Position 0..0x20 to the SCSP pan: bit 4 puts the sound on the left, the low bits take 3 dB each from the far side. The
 * level of both sides together goes down with it as on the arcade (within 0.3 dB, 1.5 kHz and up); the bass the arcade
 * adds at the sides, one channel against the other, is not there. */
static unsigned pan_word(unsigned position)
{
    unsigned steps;
    if(position>0x20u)position=0x10u;
    if(position<0x10u){steps=(0x10u-position+2u)>>2;return steps?0x10u|steps:0;}
    return (position-0x10u+2u)>>2;
}
static uint32_t clip_row(unsigned code)
{
    unsigned low=0,high=clips;
    while(low<high){unsigned mid=(low+high)>>1;unsigned key=RAM16(CLIPS+mid*16u);if(key==code)return CLIPS+mid*16u;if(key<code)low=mid+1;else high=mid;}
    return 0;
}
/* Key on: the slot is off since a frame before. */
static void voice_start(unsigned pick,unsigned code,unsigned position,uint32_t row)
{
    uint32_t start;uint16_t play,samples;          /* voice[pick] has its tracks, its priority and its level already */
    start=((uint32_t)RAM16(row+8)<<16)|RAM16(row+10);samples=RAM16(row+6);
    voice[pick].code=(uint16_t)code;voice[pick].loop=(uint8_t)(RAM16(row+2)&1u);voice[pick].left=RAM16(row+12);
    /* Bit 0: a loop, it sounds until it is stopped. Bit 1: a steady tone kept as a short loop, it ends after its time. */
    play=(uint16_t)(PCM8|((RAM16(row+2)&3u)?LOOP_NORMAL:0)|(start>>16));
    SLOT(pick,0x00)=play;
    SLOT(pick,0x02)=(uint16_t)start;
    SLOT(pick,0x04)=0;
    SLOT(pick,0x06)=samples;
    SLOT(pick,0x08)=0x001fu|(1u<<5);                     /* attack at once, then hold */
    SLOT(pick,0x0a)=0x001fu;                             /* release at once */
    SLOT(pick,0x0c)=voice[pick].tl;                      /* level */
    SLOT(pick,0x0e)=0;
    SLOT(pick,0x10)=RAM16(row+4);                        /* rate */
    SLOT(pick,0x12)=0;SLOT(pick,0x14)=0;
    SLOT(pick,0x16)=(uint16_t)((7u<<13)|(pan_word(position)<<8));
    SLOT(pick,0x00)=(uint16_t)(play|KEY_ON|KEY_EXECUTE);
    punisher_sound_diag[1]++;
}
static void effect(unsigned code,unsigned position,unsigned twice,unsigned force)
{
    unsigned n,pick=VOICES,least=0x10000u,priority=5u,made_twice=0,held=0,tl,whole;uint32_t row=clip_row(code),tracks=0x10000u;
    if(!row){punisher_sound_diag[3]++;return;}
    {unsigned low=0,high=PUNISHER_VOICE_ROWS;
        while(low<high){
            unsigned mid=(low+high)>>1;const uint16_t *t=punisher_voice_rows[mid];
            if(t[0]==code){tracks=t[1];priority=t[2]>>8;held=t[3];made_twice=t[2]&1u;if(force)twice=made_twice;if(twice)tracks=(tracks|(tracks<<1)|(tracks>>15))&0xffffu;break;}
            if(t[0]<code)low=mid+1;else high=mid;
        }}
    /* The same effect again restarts it: the old voice goes off, another one starts. */
    for(n=0;n<VOICES;n++)if(!FREE(n)&&(voice[n].next==0xffffu?voice[n].code:voice[n].next)==code)voice_stop(n);
    whole=tracks;
    if(!force)for(n=0;n<VOICES;n++)if(voice[n].priority>priority)tracks&=~voice[n].tracks;   /* no tracks: nothing kept */
    if(!tracks){punisher_sound_diag[12]++;return;}
    tracks_free(tracks);
    twice=twice&&tracks==whole;            /* without some of them it is as if it had asked for one of each */
    tl=RAM16(row+2)>>8;
    if(twice&&!made_twice)tl=tl>TWICE?tl-TWICE:0u;
    if(!twice&&made_twice)tl=tl>0xffu-TWICE?0xffu:tl+TWICE;
    for(n=0;n<VOICES&&pick==VOICES;n++)if(FREE(n)&&!voice[n].rest)pick=n;
    /* None free now: one that is resting takes it next frame, or the voice nearest its end is stopped for it. */
    for(n=0;n<VOICES&&pick==VOICES;n++)if(FREE(n))pick=n;
    if(pick==VOICES){
        for(n=0;n<VOICES;n++)if(!voice[n].loop&&voice[n].next==0xffffu&&voice[n].left<least){least=voice[n].left;pick=n;}
        punisher_sound_diag[2]++;
        if(pick==VOICES)return;
        voice_stop(pick);
    }
    voice[pick].tracks=tracks;voice[pick].held=(uint16_t)held;voice[pick].priority=(uint8_t)priority;voice[pick].tl=(uint8_t)tl;voice[pick].twice=(uint8_t)twice;
    if(!voice[pick].rest){voice_start(pick,code,position,row);return;}
    voice[pick].next=(uint16_t)code;voice[pick].next_position=(uint8_t)position;
}
static void cd_command(unsigned cr1,unsigned cr2,unsigned cr3,unsigned cr4)
{
    command[0]=(uint16_t)cr1;command[1]=(uint16_t)cr2;command[2]=(uint16_t)cr3;command[3]=(uint16_t)cr4;want=1;
}
/* The drive put at the start of the track of the music that usually comes next (tools/sound_next.py, from recorded
 * games), so that it sounds sooner when the game asks for it: on a console the seek takes most of a second. Seek
 * disc by track and index; the drive stays paused there, silent. 0: nothing known, nothing sent. */
#if __has_include("punisher_cue_data.h")
#include "punisher_cue_data.h"
#define CUES 1
#endif
static int cue(unsigned code)
{
    unsigned n;
    if(code==0xffffu)return 0;
    for(n=0;n<musics;n++){
        uint32_t row=CLIPS+clips*16u+n*4u;
        if(RAM16(row)==code){cd_command(0x1100u,(RAM16(row+2)&0xff00u)|1u,0,0);punisher_sound_diag[10]++;return 1;}
    }
    return 0;
}
static int cue_next(void)
{
#ifdef CUES
    unsigned n;
    if(cue_set_music!=0xffffu){unsigned code=cue_set_music;cue_set_music=0xffffu;return cue(code);}
    for(n=0;n<PUNISHER_CUE_ROWS;n++)if(punisher_cue_after[n][0]==last_music)return cue(punisher_cue_after[n][1]);
#endif
    return 0;
}
void punisher_sound_loaded(unsigned set)
{
#ifdef CUES
    cue_set_music=set&&set<8u?punisher_cue_first[set]:0xffffu;
#else
    (void)set;
#endif
}
static void music_stop(void)
{
    fading=0;muted=1;                    /* silent at once; the level comes back with the next music */
    if(music_on){music_on=0;if(!cue_next())cd_command(0x11ffu,0xffffu,0,0);}   /* on to the next track, or pause */
}
static int music(unsigned code)
{
    unsigned n;
    for(n=0;n<musics;n++){
        uint32_t row=CLIPS+clips*16u+n*4u;
        if(RAM16(row)==code){
            unsigned track=RAM16(row+2)>>8,once=RAM16(row+2)&1u;
            play_command[0]=0x1000u;play_command[1]=(uint16_t)((track<<8)|1u);play_command[2]=(uint16_t)(once?0u:0x0f00u);play_command[3]=(uint16_t)((track<<8)|99u);
            cd_command(play_command[0],play_command[1],play_command[2],play_command[3]);   /* play disc: this track, repeating unless it plays once */
            track_now=(uint8_t)track;once_now=(uint8_t)once;seen_play=0;watch=0;idle=0;last_music=(uint16_t)code;cue_set_music=0xffffu;music_asked=1;
            fading=0;muted=0;fade_level=0xffffu;music_on=1;punisher_sound_diag[6]++;
            return 1;
        }
    }
    return 0;
}
static void cd_send(void)
{
    if(want&&(CD_HIRQ&HIRQ_CMOK)){
        CD_HIRQ=(uint16_t)~HIRQ_CMOK;
        CD_CR1=command[0];CD_CR2=command[1];CD_CR3=command[2];CD_CR4=command[3];   /* CR4 starts the command */
        want=0;punisher_sound_diag[5]++;
    }
}
/* About twice a second, with no command on its way: what the drive reports. A music that should be sounding and
 * is not (the drive paused or stopped, or playing another track, three looks running) is asked for again: on a
 * console a command sent while the drive was still seeking may be lost. A music that plays once is left alone
 * after it has been seen playing. */
static void cd_watch(void)
{
    unsigned status,track;
    if(!music_on||pause_now||want||!(CD_HIRQ&HIRQ_CMOK)){watch=0;return;}
    if(++watch<32u)return;
    watch=0;status=(CD_CR1>>8)&0x0fu;track=CD_CR2&0xffu;punisher_sound_diag[9]=(status<<8)|track;
    if(status==3u&&track==track_now){seen_play=1;idle=0;return;}
    if(status!=1u&&status!=2u&&status!=3u){idle=0;return;}          /* busy, seeking: wait */
    if(once_now&&seen_play)return;
    if(++idle<3u)return;
    idle=0;cd_command(play_command[0],play_command[1],play_command[2],play_command[3]);punisher_sound_diag[8]++;
}
void punisher_sound_hold(void)
{
    if(!ready)return;
    hold=1;while(hold!=2){}
}
void punisher_sound_resume(void)
{
    unsigned n;
    if(hold!=2)return;
    clips=RAM16(TABLE+6);musics=RAM16(TABLE+8);
    for(n=0;n<VOICES;n++){voice[n].code=0xffffu;voice[n].next=0xffffu;voice[n].tracks=0;}
    /* The music starts again, except one that plays once and was already heard playing (the stage clear tune when
     * the next stage loads its effects): on the board it ended long ago, so it stays silent. */
    if(music_on&&once_now)music_on=0;   /* whether or not the watch had seen it playing: on the console it was still heard for a moment at the next stage */
    if(music_on){cd_command(play_command[0],play_command[1],play_command[2],play_command[3]);seen_play=0;watch=0;idle=0;}
    else cue_next();                    /* the data read left the drive far from any music */
    punisher_sound_diag[11]++;
    hold=0;
}
void punisher_sound_frame(void)
{
    unsigned n;
    if(!ready)return;
    if(hold){
        if(hold==1){
            static uint8_t asked;
            if(!asked){asked=1;for(n=0;n<VOICES;n++)voice_stop(n);if(music_on)cd_command(0x11ffu,0xffffu,0,0);}
            cd_send();
            if(!want){asked=0;hold=2;}
        }
        return;
    }
    if(skipping==1u){queue_out=queue_in;for(n=0;n<VOICES;n++)voice_stop(n);music_stop();skipping=2;}
    if(skipping==3u){skipping=0;if(skip_music!=0xffffu)music(skip_music);}
    if(quiet_wanted){quiet_wanted=0;queue_out=queue_in;for(n=0;n<VOICES;n++)voice_stop(n);music_stop();last_music=0xffffu;cue_next();}   /* the game starts again from its reset */
    if(pause_wanted==1&&!pause_now){
        pause_now=1;MIXER=0x0200u;                           /* master volume 0: the voices run on, unheard */
        if(music_on)cd_command(0x11ffu,0xffffu,0,0);
    }else if(pause_wanted==2&&pause_now){
        pause_now=0;MIXER=0x0200u|0xfu;
        if(music_on)cd_command(0x10ffu,0xffffu,0xffffu,0xffffu);   /* play on from where it is, mode unchanged */
    }
    pause_wanted=0;
    if(test_wanted){                    /* the sound test of the menu: out of the pause, whatever sounded before it gone */
        unsigned code=voice_code(test_wanted-1u);
        test_wanted=0;
        if(pause_now){pause_now=0;MIXER=0x0200u|0xfu;for(n=0;n<VOICES;n++)voice_stop(n);music_stop();}
        {uint8_t asked=music_asked;if(!music(code))effect(code,0x10u,0,1);music_asked=asked;}   /* not a music of the game's */
    }
    if(menu_closed){menu_closed=0;if(held_music!=0xffffu){unsigned code=held_music;held_music=0xffffu;if(!music_on)music(code);}}
    if(keep_music!=0xffffu&&!--keep_left)keep_music=0xffffu;
    for(n=0;n<VOICES;n++){
        if(voice[n].rest)voice[n].rest--;
        if(voice[n].left&&!voice[n].loop&&!--voice[n].left)voice_stop(n);   /* ended: key off, ready for the next use */
        if(voice[n].tracks&&voice[n].held!=0xffffu&&!--voice[n].held)voice[n].tracks=0;   /* the end of the clip rings out without them */
        if(!voice[n].rest&&voice[n].next!=0xffffu){unsigned code=voice[n].next;uint32_t row=clip_row(code);voice[n].next=0xffffu;if(row)voice_start(n,code,voice[n].next_position,row);else voice[n].tracks=0;}
    }
    while(queue_out!=queue_in){
        unsigned code=voice_code(queue[queue_out][0]),more=queue[queue_out][1];
        queue_out=(uint8_t)((queue_out+1u)%QUEUE);
        punisher_sound_diag[0]++;punisher_sound_diag[7]=code;
        if(keep_music!=0xffffu){
            if(code==0xff00u){for(n=0;n<VOICES;n++)voice_stop(n);continue;}
            if(code==keep_music){keep_music=0xffffu;music_asked=1;continue;}
            if(code==0xff05u||code==0xff07u)keep_music=0xffffu;
            else if(code<0xff00u){unsigned m;for(m=0;m<musics;m++)if(RAM16(CLIPS+clips*16u+m*4u)==code)keep_music=0xffffu;}
        }
        if(menu_open){              /* the game's musics wait */
            unsigned m;
            if(code==0xff00u){for(n=0;n<VOICES;n++)voice_stop(n);held_music=0xffffu;continue;}
            if(code==0xff05u||code==0xff07u){held_music=0xffffu;continue;}
            for(m=0;m<musics&&RAM16(CLIPS+clips*16u+m*4u)!=code;m++){}
            if(m<musics){held_music=(uint16_t)((RAM16(CLIPS+clips*16u+m*4u+2u)&1u)?0xffffu:code);music_asked=1;continue;}
        }
        if(code==0xff00u){for(n=0;n<VOICES;n++)voice_stop(n);music_stop();}
        else if(code==0xff02u)tracks_free(1u<<(more&15u));
        else if(code==0xff05u)music_stop();
        else if(code==0xff07u){if(music_on){fading=1;fade_step=more?more:0x222u;}}      /* off its level sixty times a second: 0x0222 two seconds, 0x0444 one */
        else if(code>=0xff00u)punisher_sound_diag[3]++;
        else if(!music(code))effect(code,more&0xffu,(more>>8)==7u,0);
    }
    if(fading){
        if(fade_level>fade_step)fade_level-=fade_step;
        else{fade_level=0;music_stop();}
    }
    cd_send();
    cd_watch();
    cd_level(muted?0u:cd_step(fade_level));
}
