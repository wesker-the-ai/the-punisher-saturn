#include "punisher_menu.h"
enum { MAIN, OPTIONS1, OPTIONS2, STAGES };  /* the last three are pages: left and right on their heading go from one to the next */
enum { MAIN_ROWS=2 };
enum { ROW_HEADING, ROW_DIFFICULTY, ROW_LIVES, ROW_EXTEND, ROW_CREDITS, ROW_SELECT, ROW_CHARACTER, ROW_LANGUAGE, ROW_VOICES, ROW_REGION, ROW_EXIT1, OPTION1_ROWS };
enum { ROW_SPECIAL=1, ROW_ATTACK, ROW_JUMP, ROW_MUSIC, ROW_SOUND, ROW_SET, ROW_MEMORY, ROW_EXIT2, OPTION2_ROWS };
enum { ROW_STAGE=1, ROW_AREA, ROW_START, ROW_BACK, STAGE_ROWS };   /* the stage select page, after the Mega Drive version: stage, area, go back */
static const uint8_t stage_areas[7]={3,3,3,4,4,5,1};                /* as punisher_area_count; the bonus stage is one piece */
enum { SELECTED=2, PLAIN=0 };           /* colour groups of the title screen: white with a blue edge, white */
void punisher_settings_default(PunisherSettings *s)
{
    s->difficulty=3;s->lives=1;s->extend=1;s->player_select=1;s->credits=4;s->swap=0;s->voices=0;s->region=2;s->language=0;s->button[PUNISHER_ACTION_SPECIAL]=0;s->button[PUNISHER_ACTION_ATTACK]=1;s->button[PUNISHER_ACTION_JUMP]=2;
}
void punisher_menu_open(PunisherMenu *m,const PunisherSettings *s,unsigned stage_select)
{
    m->screen=MAIN;m->row=0;m->changed=0;m->stage=0;m->area=0;m->stage_at=0;m->stage_select=(uint8_t)(stage_select!=0);m->settings=*s;
    m->memory_load=0;m->memory_note=0;m->unlocked=0;m->arcade_note=0;m->pages_held=0;m->pages_spoilt=1;m->arcade_count=0;m->stages_at=0;m->stages_idle=0;m->sound_sets=0;m->sets=m->sound_set=0;m->music=m->sound=0;m->musics=m->sounds=m->music_at=m->sound_at=m->play=m->play_sound=0;
}
/* The next effect of the list, or the one before, that the set chosen has. */
static void turn_sound(PunisherMenu *m,int back)
{
    unsigned n=m->sounds;
    do m->sound_at=(uint16_t)((m->sound_at+(back?m->sounds-1u:1u))%m->sounds);
    while(--n&&m->sound_set&&!((m->sound_sets[m->sound_at]>>(m->sound_set-1u))&1u));
}
static void turn_page(PunisherMenu *m,unsigned pressed)
{
    unsigned pages=m->stage_select?3u:2u,page=(unsigned)m->screen-OPTIONS1;
    if(pressed&PUNISHER_MENU_LEFT)page=(page+pages-1u)%pages;
    if(pressed&PUNISHER_MENU_RIGHT)page=(page+1u)%pages;
    m->screen=(uint8_t)(OPTIONS1+page);m->row=ROW_HEADING;
}
/* L and R, and the two gestures. Leaves in *pressed what the menu is to act on: L or R when one is let go (a page
 * turn), nothing while both are held, not the A and B of the second gesture. Returns 0 or the gesture completed. */
static int gestures(PunisherMenu *m,unsigned *pressed,unsigned held)
{
    static const uint16_t order[7]={PUNISHER_MENU_PAGE_RIGHT,PUNISHER_MENU_Y,PUNISHER_MENU_PAGE_LEFT,PUNISHER_MENU_X,PUNISHER_MENU_A,PUNISHER_MENU_BACK,PUNISHER_MENU_PAGE_RIGHT};
    const unsigned both=PUNISHER_MENU_PAGE_LEFT|PUNISHER_MENU_PAGE_RIGHT,hidden=PUNISHER_MENU_X|PUNISHER_MENU_Y|PUNISHER_MENU_A;
    unsigned pages=held&both,let_go=m->pages_held&~pages,keys=*pressed,act=keys&~(both|hidden);
    int done=0;
    m->pages_held=(uint8_t)pages;
    if(keys&PUNISHER_MENU_A)keys&=~(unsigned)PUNISHER_MENU_OK;      /* A alone, for the gesture; Start and C are OK without it */
    if(m->screen==MAIN){m->pages_spoilt=1;m->arcade_count=0;m->stages_at=0;*pressed=act;return 0;}
    if(pages==both){                    /* the arcade mode: up, down, up, down... twelve in all; anything else starts the count again */
        m->pages_spoilt=1;m->stages_at=0;act=0;
        if(m->screen==STAGES)m->arcade_count=0;
        else if(m->screen==OPTIONS1&&m->row==ROW_CREDITS&&!m->arcade&&(keys&~both)==PUNISHER_MENU_RIGHT&&m->settings.credits==9u){m->settings.credits=0;m->arcade_count=0;}   /* the hidden FREE PLAY: right of 9, with L and R held */
        else if(keys&~both){
            unsigned want=(m->arcade_count&1u)?PUNISHER_MENU_DOWN:PUNISHER_MENU_UP;
            if((keys&~both)==want)m->arcade_count++;else m->arcade_count=(uint8_t)((keys&~both)==PUNISHER_MENU_UP);
            if(m->arcade_count>=12u){m->arcade_count=0;done=PUNISHER_MENU_ARCADE;}
        }
    }else{
        m->arcade_count=0;
        if(m->stages_at&&++m->stages_idle>60u)m->stages_at=0;
        if(keys&&!m->stage_select&&m->screen!=STAGES){
            if(keys==order[m->stages_at]){
                if(m->stages_at>=4u)act&=~(unsigned)(PUNISHER_MENU_OK|PUNISHER_MENU_BACK);   /* after R Y L X, the A and the B are the gesture's */
                m->stages_idle=0;
                if(++m->stages_at>=7u){m->stages_at=0;m->pages_spoilt=1;done=PUNISHER_MENU_STAGES;}
            }else{m->stages_at=(uint8_t)(keys==order[0]);m->stages_idle=0;}
        }
        if(!m->pages_spoilt&&!done)act|=let_go;
        if(!pages)m->pages_spoilt=0;
    }
    *pressed=act;return done;
}
int punisher_menu_step(PunisherMenu *m,unsigned pressed,unsigned held)
{
    PunisherSettings *s=&m->settings;
    unsigned sideways,back,rows;
    int gesture=gestures(m,&pressed,held);
    sideways=pressed&(PUNISHER_MENU_LEFT|PUNISHER_MENU_RIGHT);back=(pressed&PUNISHER_MENU_LEFT)!=0;
    if(gesture==PUNISHER_MENU_STAGES){m->stage_select=1;m->screen=STAGES;m->row=ROW_STAGE;return gesture;}
    if(gesture)return gesture;
    if(m->screen==MAIN){
        if(m->unlocked)return PUNISHER_MENU_STAY;                       /* the notice: the caller takes it away */
        if(pressed&PUNISHER_MENU_UP)m->row=(uint8_t)(m->row?m->row-1:MAIN_ROWS-1);
        if(pressed&PUNISHER_MENU_DOWN)m->row=(uint8_t)(m->row+1<MAIN_ROWS?m->row+1:0);
        if(pressed&PUNISHER_MENU_BACK)return PUNISHER_MENU_CLOSE;
        if(pressed&PUNISHER_MENU_OK){
            if(!m->row){m->stage=0;m->area=0;return PUNISHER_MENU_PLAY;}
            m->screen=OPTIONS1;m->row=ROW_DIFFICULTY;
        }
        return PUNISHER_MENU_STAY;
    }
    if(pressed&PUNISHER_MENU_BACK){m->screen=MAIN;m->row=1;return PUNISHER_MENU_STAY;}
    if(pressed&(PUNISHER_MENU_PAGE_LEFT|PUNISHER_MENU_PAGE_RIGHT)){     /* L and R: the page before, the next one, from any row */
        turn_page(m,((pressed&PUNISHER_MENU_PAGE_LEFT)?PUNISHER_MENU_LEFT:0u)|((pressed&PUNISHER_MENU_PAGE_RIGHT)?PUNISHER_MENU_RIGHT:0u));return PUNISHER_MENU_STAY;
    }
    if(m->screen==STAGES){
        if(pressed&PUNISHER_MENU_UP)m->row=(uint8_t)(m->row?m->row-1u:STAGE_ROWS-1u);
        if(pressed&PUNISHER_MENU_DOWN)m->row=(uint8_t)(m->row+1u<STAGE_ROWS?m->row+1u:0u);
        if(sideways){
            if(m->row==ROW_HEADING)turn_page(m,pressed);
            else if(m->row==ROW_STAGE){m->stage_at=(uint8_t)((m->stage_at+(back?6u:1u))%7u);m->area=0;}
            else if(m->row==ROW_AREA){unsigned n=stage_areas[m->stage_at];m->area=(uint8_t)((m->area+(back?n-1u:1u))%n);}
            return PUNISHER_MENU_STAY;
        }
        if(pressed&PUNISHER_MENU_OK){
            if(m->row==ROW_BACK){m->screen=MAIN;m->row=1;return PUNISHER_MENU_STAY;}
            if(m->row!=ROW_HEADING){m->stage=(uint8_t)(m->stage_at==6u?7u:m->stage_at);return PUNISHER_MENU_PLAY;}   /* the game's stage byte: 0..5, bonus 7 */
        }
        return PUNISHER_MENU_STAY;
    }
    rows=m->screen==OPTIONS1?OPTION1_ROWS-(m->regions>1u?0u:1u):OPTION2_ROWS;   /* without regions to choose from, EXIT is where REGION would be */
    if(pressed&PUNISHER_MENU_UP)m->row=(uint8_t)(m->row?m->row-1u:rows-1u);
    if(pressed&PUNISHER_MENU_DOWN)m->row=(uint8_t)(m->row+1u<rows?m->row+1u:0u);
    if(sideways){
        if(m->row==ROW_HEADING)turn_page(m,pressed);
        else if(m->screen==OPTIONS1){
            if(m->row==ROW_DIFFICULTY){s->difficulty=(uint8_t)((s->difficulty+(back?7:1))&7);m->changed=1;}
            else if(m->row==ROW_LIVES){s->lives=(uint8_t)((s->lives+(back?3:1))&3);m->changed=1;}
            else if(m->row==ROW_EXTEND){s->extend=(uint8_t)((s->extend+(back?3:1))&3);m->changed=1;}
            else if(m->row==ROW_CREDITS){if(!m->arcade)s->credits=(uint8_t)(back?(s->credits>1u?s->credits-1u:s->credits==1u&&m->free_play?0u:9u):(s->credits&&s->credits<9u?s->credits+1u:s->credits==9u&&m->free_play?0u:1u));}   /* 1..9, round; FREE PLAY (0) is in the round, between 9 and 1, only once unlocked (free_play): otherwise gestures() puts it, and left of it is 9, right of it 1. The caller restarts the game when it goes to or from free play */
            else if(m->row==ROW_SELECT){s->player_select^=1;m->changed=1;}
            else if(m->row==ROW_CHARACTER)s->swap^=1;
            else if(m->row==ROW_LANGUAGE){static const uint8_t next[3]={1,2,0},before[3]={2,0,1};s->language=(back?before:next)[s->language<3u?s->language:0u];m->changed=1;}   /* shown as JAPANESE, ENGLISH, SPANISH */
            else if(m->row==ROW_VOICES)s->voices^=1;
            else if(m->row==ROW_REGION&&m->regions>1u){   /* in the order JAPAN, USA, HISPANIC, ETC, those the disc has */
                static const uint8_t order[4]={0,1,8,2};unsigned at=0,n,k;
                for(n=0;n<4u;n++)if(order[n]==s->region)at=n;
                for(n=0;n<4u;n++){at=(at+(back?3u:1u))&3u;for(k=0;k<m->regions&&k<4u;k++)if(m->region_id[k]==order[at])break;if(k<m->regions&&k<4u)break;}
                s->region=order[at];m->changed=1;
            }   /* no restart: the caller loads the other set of effects */
        }else if(m->row<=ROW_JUMP){uint8_t *b=&s->button[m->row-ROW_SPECIAL];*b=(uint8_t)((*b+(back?PUNISHER_MENU_BUTTONS-1:1))%PUNISHER_MENU_BUTTONS);}
        else if(m->row==ROW_MUSIC&&m->musics)m->music_at=(uint16_t)((m->music_at+(back?m->musics-1u:1u))%m->musics);
        else if(m->row==ROW_SOUND&&m->sounds)turn_sound(m,(int)back);
        else if(m->row==ROW_SET&&m->sounds&&m->sets){       /* the effect stays, if the set has it, to compare one set with another */
            m->sound_set=(uint8_t)((m->sound_set+(back?m->sets:1u))%(m->sets+1u));
            if(m->sound_set&&!((m->sound_sets[m->sound_at]>>(m->sound_set-1u))&1u))turn_sound(m,0);
        }
        else if(m->row==ROW_MEMORY){m->memory_load^=1;m->memory_note=0;}
        return PUNISHER_MENU_STAY;
    }
    if((pressed&PUNISHER_MENU_OK)&&m->screen==OPTIONS2){
        if(m->row==ROW_MUSIC&&m->musics){m->play=m->music[m->music_at];m->play_sound=0;return PUNISHER_MENU_SOUND;}
        if(m->row==ROW_SOUND&&m->sounds){m->play=m->sound[m->sound_at];m->play_sound=(uint16_t)(m->sound_at+1u);return PUNISHER_MENU_SOUND;}
        if(m->row==ROW_MEMORY)return PUNISHER_MENU_MEMORY;
    }
    if((pressed&PUNISHER_MENU_OK)&&m->row==rows-1u){m->screen=MAIN;m->row=1;}
    return PUNISHER_MENU_STAY;
}
/* The tall font: two cells a character, the lower one 0x10 further on. 0: no such character (a space). */
static unsigned tall(char c)
{
    static const char marks[]="?!\1\2\3:,.-\4';";unsigned i;
    if(c>='A'&&c<='P')return 0x100u+(unsigned)(c-'A');
    if(c>='Q'&&c<='Z')return 0x180u+(unsigned)(c-'Q');
    if(c>='a'&&c<='p')return 0x120u+(unsigned)(c-'a');
    if(c>='q'&&c<='z')return 0x1a0u+(unsigned)(c-'q');
    if(c>='0'&&c<='3')return 0x14cu+(unsigned)(c-'0');
    if(c>='4'&&c<='9')return 0x1c0u+(unsigned)(c-'4');
    for(i=0;marks[i];i++)if(marks[i]==c)return 0x140u+i;
    return 0;
}
typedef struct{uint32_t *cells;unsigned per_row,rows;}Grid;
static void text(const Grid *g,unsigned x,unsigned y,const char *s,unsigned group)
{
    for(;*s&&x<g->per_row&&y+1<g->rows;s++,x++){
        unsigned code=tall(*s);
        if(!code)continue;
        g->cells[y*g->per_row+x]=(uint32_t)code<<16|group;g->cells[(y+1)*g->per_row+x]=(uint32_t)(code+0x10u)<<16|group;
    }
}
static void hex4(char *out,unsigned v){unsigned i;for(i=0;i<4;i++){unsigned d=(v>>(12u-4u*i))&15u;out[i]=(char)(d<10?'0'+d:'A'+d-10);}out[4]=0;}
static unsigned length(const char *s){unsigned n=0;while(s[n])n++;return n;}
static void centred(const Grid *g,unsigned y,const char *s,unsigned group){text(g,(g->per_row-length(s))/2,y,s,group);}
void punisher_menu_draw(const PunisherMenu *m,uint32_t *cells,unsigned per_row,unsigned rows,uint32_t blank)
{
    static const char *const level[8]={"EXTRA EASY","VERY EASY","EASY","NORMAL","HARD","VERY HARD","EXTRA HARD","HARDEST"};
    static const char *const action[PUNISHER_ACTIONS]={"SPECIAL MOVES","ATTACK","JUMP"};
    static const char *const extend[4]={"800000","1800000","2800000","NO EXTEND"},*const lives[4]={"1","2","3","4"},*const onoff[2]={"OFF","ON"};
    static const char button[PUNISHER_MENU_BUTTONS][2]={"A","B","C","X","Y","Z"};
    Grid g;unsigned i,n;
    g.cells=cells;g.per_row=per_row;g.rows=rows;
    if(m->screen==MAIN){
        for(n=17*per_row;n<rows*per_row;n++)cells[n]=blank;            /* the copyright lines under the logo */
        if(m->unlocked){
            if((m->unlocked&6u)==6u){centred(&g,19,"FREE PLAY UNLOCKED",SELECTED);centred(&g,22,"STAGE SELECT UNLOCKED",SELECTED);}
            else centred(&g,20,(m->unlocked&2u)?"STAGE SELECT UNLOCKED":"FREE PLAY UNLOCKED",SELECTED);
            return;
        }
        centred(&g,19,"Play Game",m->row==0?SELECTED:PLAIN);
        centred(&g,22,"Options",m->row==1?SELECTED:PLAIN);
        text(&g,m->row==0?14:15,19+m->row*3,"-",SELECTED);
        return;
    }
    for(n=0;n<rows*per_row;n++)cells[n]=blank;
    if(m->screen==STAGES){
        static const char *const stage[7]={"1","2","3","4","5","LAST","BONUS"};
        static const char *const name[7]={"Back to the War","Raid on Pantaber","Waterfront Warfare","Death on Rails","Kingpin's Wrath","Final Punishment",""};
        char area[2];
        area[0]=(char)(m->stage_at==6u?'-':'1'+m->area);area[1]=0;
        centred(&g,1,"- STAGE SELECT -",m->row==ROW_HEADING?SELECTED:PLAIN);
        text(&g,6,6,"STAGE",m->row==ROW_STAGE?SELECTED:PLAIN);text(&g,24,6,stage[m->stage_at],m->row==ROW_STAGE?SELECTED:PLAIN);
        text(&g,24,8,name[m->stage_at],PLAIN);
        text(&g,6,11,"AREA",m->row==ROW_AREA?SELECTED:PLAIN);text(&g,24,11,area,m->row==ROW_AREA?SELECTED:PLAIN);
        text(&g,6,16,"START",m->row==ROW_START?SELECTED:PLAIN);
        text(&g,6,23,"GO BACK",m->row==ROW_BACK?SELECTED:PLAIN);
        if(m->row!=ROW_HEADING)text(&g,4,m->row==ROW_STAGE?6u:m->row==ROW_AREA?11u:m->row==ROW_START?16u:23u,"-",SELECTED);
        return;
    }
    centred(&g,1,m->screen==OPTIONS1?"- OPTIONS 1 -":"- OPTIONS 2 -",m->row==ROW_HEADING?SELECTED:PLAIN);
    if(m->screen==OPTIONS1){
        const char *const name[9]={"DIFFICULTY","LIVES","EXTEND","CREDITS","PLAYER SELECT","PLAYER 1","LANGUAGE","VOICES","REGION"};unsigned shown=m->regions>1u?9u:8u;static const char *const language[3]={"ENGLISH","SPANISH","JAPANESE"};
        const char *value[9];
        value[0]=level[m->settings.difficulty&7];value[1]=lives[m->settings.lives&3];value[2]=extend[m->settings.extend&3];{static const char *const credits[10]={"FREE PLAY","1","2","3","4","5","6","7","8","9"};value[3]=credits[m->settings.credits%10];}value[4]=onoff[m->settings.player_select&1];value[5]=m->settings.swap?"NICK FURY":"PUNISHER";
        value[6]=language[m->settings.language<3u?m->settings.language:0u];value[7]=m->settings.voices?"JAPAN":"EXPORT";   /* both sets are spoken in English: named by where the version was sold */value[8]=m->settings.region==0u?"JAPAN":m->settings.region==1u?"USA":m->settings.region==8u?"HISPANIC":"ETC";
        for(i=0;i<shown;i++){unsigned group=m->row==ROW_DIFFICULTY+i?SELECTED:PLAIN;if(m->arcade&&i==3u){text(&g,6,4+i*2,"ADD CREDITS WITH L OR R",group);continue;}text(&g,6,4+i*2,name[i],group);text(&g,24,4+i*2,value[i],group);}
        if(m->row>=ROW_DIFFICULTY&&m->row<ROW_DIFFICULTY+shown)text(&g,4,4+(m->row-ROW_DIFFICULTY)*2,"-",SELECTED);
    }else{
        char code[5];
        text(&g,6,4,"CONTROLS",PLAIN);
        for(i=0;i<PUNISHER_ACTIONS;i++){
            unsigned group=m->row==ROW_SPECIAL+i?SELECTED:PLAIN;
            text(&g,10,6+i*2,button[m->settings.button[i]],group);text(&g,24,6+i*2,action[i],group);
            if(group)text(&g,8,6+i*2,"-",SELECTED);
        }
        for(i=0;i<2;i++){               /* the sound test, by the game's own codes */
            unsigned group=m->row==ROW_MUSIC+i?SELECTED:PLAIN,count=i?m->sounds:m->musics;
            if(count)hex4(code,i?m->sound[m->sound_at]:m->music[m->music_at]);
            text(&g,6,14+i*2,i?"SOUNDS":"MUSIC",group);text(&g,24,14+i*2,count?code:"----",group);
            if(group)text(&g,4,14+i*2,"-",SELECTED);
        }
        {   /* the effects SOUNDS goes through */
            static const char *const set[8]={"ALL","MENU","STAGE 1","STAGE 2","STAGE 3","STAGE 4","STAGE 5","LAST STAGE"};
            unsigned group=m->row==ROW_SET?SELECTED:PLAIN;
            text(&g,6,18,"SOUND SET",group);text(&g,24,18,m->sounds?set[m->sound_set&7u]:"----",group);
            if(group)text(&g,4,18,"-",SELECTED);
        }
        {   /* the console's memory: settings and the score table */
            static const char *const note[6]={"","OK","NO DATA","NO SPACE","FAILED","NO MEMORY"};
            unsigned group=m->row==ROW_MEMORY?SELECTED:PLAIN;
            text(&g,6,20,"SYSTEM MEMORY",group);text(&g,24,20,m->memory_load?"LOAD":"SAVE",group);text(&g,30,20,note[m->memory_note<6u?m->memory_note:0u],PLAIN);
            if(group)text(&g,4,20,"-",SELECTED);
        }
    }
    n=m->screen==OPTIONS1?(m->regions>1u?ROW_EXIT1:ROW_REGION):ROW_EXIT2;
    text(&g,6,23,"EXIT",m->row==n?SELECTED:PLAIN);
    if(m->arcade_note){const char *note=m->arcade_note==1u?"ARCADE MODE ENABLED":"ARCADE MODE DISABLED";text(&g,per_row-2u-length(note),24,note,SELECTED);}   /* where PLEASE WAIT goes: two cells from the right edge */
    if(m->row==n)text(&g,4,23,"-",SELECTED);
}
