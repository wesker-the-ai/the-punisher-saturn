/* The Saturn sound code (saturn/punisher_sound.c, included whole) on the PC, over a recorded list of the game's
 * sound packets, with the slots it sets mixed as the SCSP mixes them: to compare what is heard with the arcade's
 * board (tools/host/sound_board.c) for the same packets.
 *
 *   sound_check --packs DIR --log FILE [--from IRQ] [--to IRQ] --raw FILE [--events FILE]
 * --log: punisher_host --sound-log. --raw: stereo, 16 bit, 44100 Hz, 735 samples per interrupt. CD audio is not there. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
static uint16_t ram16[0x40000],slots[0x200],cd_regs[8],mixer;static uint8_t image[0x80000];
#define PUNISHER_SOUND_HOST 1
#define PUNISHER_VOICE_ATTR
#define RAM16(o) ram16[(o)>>1]
#define SLOT(n,r) slots[(n)*16u+(r)/2u]
#define MIXER mixer
#define CD_HIRQ cd_regs[0]
#define CD_CR1 cd_regs[1]
#define CD_CR2 cd_regs[2]
#define CD_CR3 cd_regs[3]
#define CD_CR4 cd_regs[4]
static void smpc_smc_sndoff_call(void){}static void smpc_smc_sndon_call(void){}
#define _YAUL_H_
#include "punisher_sound.c"
static struct{double at;int on;}mix[VOICES];
static void load(const char *dir,int set)
{
    char name[512];FILE *f;unsigned i;
    snprintf(name,sizeof name,"%s/SND%d.BIN",dir,set);f=fopen(name,"rb");if(!f){fprintf(stderr,"cannot read %s\n",name);exit(1);}
    memset(image,0,sizeof image);if(!fread(image,1,sizeof image,f))exit(1);fclose(f);
    for(i=0;i<0x40000;i++)ram16[i]=(uint16_t)(image[2*i]<<8|image[2*i+1]);
}
static void frame(FILE *raw,FILE *events,long irq)
{
    static int32_t out[735*2];unsigned n;int i;
    cd_regs[0]|=HIRQ_CMOK;punisher_sound_frame();
    memset(out,0,sizeof out);
    for(n=0;n<VOICES;n++){
        uint16_t r0=SLOT(n,0);uint32_t start=((uint32_t)(r0&15u)<<16)|SLOT(n,2);unsigned end=SLOT(n,6),first=SLOT(n,4),pan=(SLOT(n,0x16)>>8)&31u;int oct=(SLOT(n,0x10)>>11)&15;double step,level,l,r;
        if(!(r0&KEY_ON)){if(mix[n].on&&events)fprintf(events,"%ld off %u %04x\n",irq,n,voice[n].code);mix[n].on=0;continue;}
        if(!mix[n].on){mix[n].on=1;mix[n].at=0;if(events)fprintf(events,"%ld on %u %04x\n",irq,n,voice[n].code);}
        if(oct>7)oct-=16;step=ldexp(1.0+(SLOT(n,0x10)&1023)/1024.0,oct);level=pow(10.0,-(SLOT(n,0x0c)&255)*0.375/20)*(SLOT(n,0x16)>>13?pow(10.0,-6.0*(7-(SLOT(n,0x16)>>13))/20):0);
        l=r=level;{double away=(pan&15u)==15u?0:pow(10.0,-3.0*(pan&15u)/20);if(pan&16u)r*=away;else l*=away;}
        for(i=0;i<735;i++){
            unsigned at=(unsigned)mix[n].at;double part=mix[n].at-at,a,b;unsigned next=at+1;
            if(at>=end&&!(r0&LOOP_NORMAL))break;
            if(next>=end)next=(r0&LOOP_NORMAL)?first:at;
            a=(int8_t)image[(start+at)&0x7ffff];b=(int8_t)image[(start+next)&0x7ffff];a=(a+(b-a)*part)*256.0;
            out[2*i]+=(int32_t)(a*l);out[2*i+1]+=(int32_t)(a*r);
            mix[n].at+=step;if((r0&LOOP_NORMAL)&&mix[n].at>=end)mix[n].at-=end-first;
        }
    }
    if(raw)for(i=0;i<735*2;i++){int32_t v=out[i]>32767?32767:out[i]<-32768?-32768:out[i];int16_t w=(int16_t)v;fwrite(&w,2,1,raw);}
}
int main(int argc,char **argv)
{
    const char *packs=0,*log=0,*raw_name=0,*events_name=0;long from=0,to=0x7fffffff,now;int i,set=-1;FILE *f,*raw=0,*events=0;char line[128];uint8_t shared[32]={0};
    long at;char what[16],value[16];int have;
    for(i=1;i+1<argc;i+=2){
        if(!strcmp(argv[i],"--packs"))packs=argv[i+1];else if(!strcmp(argv[i],"--log"))log=argv[i+1];else if(!strcmp(argv[i],"--raw"))raw_name=argv[i+1];
        else if(!strcmp(argv[i],"--events"))events_name=argv[i+1];else if(!strcmp(argv[i],"--from"))from=atol(argv[i+1]);else if(!strcmp(argv[i],"--to"))to=atol(argv[i+1]);else{fprintf(stderr,"unknown option %s\n",argv[i]);return 2;}
    }
    if(!packs||!log){fprintf(stderr,"usage: sound_check --packs DIR --log FILE [--from IRQ] [--to IRQ] [--raw FILE] [--events FILE]\n");return 2;}
    f=fopen(log,"r");if(!f){fprintf(stderr,"cannot read %s\n",log);return 1;}
    if(raw_name)raw=fopen(raw_name,"wb");
    if(events_name)events=fopen(events_name,"w");
    load(packs,0);if(punisher_sound_start())return 1;
    now=0;have=fgets(line,sizeof line,f)!=0;
    while(have&&now<=to){
        while(have&&sscanf(line,"%ld %15s %15s",&at,what,value)==3&&at<=now){
            if(!strcmp(what,"stage")){
                int stage=(int)strtol(value,0,16),want=stage>=0x100&&(stage&15)<6?(stage&15)+1:stage==0x107?3:stage>=0x100?set:0;
                if(want!=set&&want>=0){hold=1;while(hold!=2){cd_regs[0]|=HIRQ_CMOK;punisher_sound_frame();}for(i=0;i<(int)VOICES;i++)mix[i].on=0;load(packs,want);punisher_sound_resume();set=want;}
            }else{unsigned a=(unsigned)strtoul(what,0,16)&31u;shared[a]=(uint8_t)strtoul(value,0,16);if(a==31u)punisher_sound_packet(shared);}
            have=fgets(line,sizeof line,f)!=0;
        }
        frame(now>=from?raw:0,now>=from?events:0,now);now++;
    }
    fclose(f);if(raw)fclose(raw);
    if(events)fclose(events);
    printf("{\"interrupts\":%ld,\"packets\":%u,\"effects_started\":%u,\"voices_taken\":%u,\"without_sound\":%u,\"overflows\":%u}\n",now,punisher_sound_diag[0],punisher_sound_diag[1],punisher_sound_diag[2],punisher_sound_diag[3],punisher_sound_diag[4]);
    return 0;
}
