/* The arcade's sound board on its own, with integer arithmetic only: the Z80 with its program (Kabuki
 * encrypted), the shared RAM where the 68000 leaves its 16-byte packets, and the QSound chip.
 *
 * The chip follows MAME's high-level model (src/devices/sound/qsoundhle.cpp, BSD-3-Clause, superctr and
 * Valley Bell) and the decryption MAME's kabuki.cpp; both read from the user's own files.
 *
 *   sound_board --program ps_q.5k --samples qsound.samples.bin --dsp dl-1425.bin --code HEX --seconds N
 *               [--trace F] [--raw F] [--bytes "b3 b4 b6 b7 b8 b9 b10 b11 b12"] [--boot SECONDS]
 * --trace: "seconds register value" per write to the chip, as tools/mame/qsound_trace.lua.
 * --raw: stereo, 16 bit, little endian, at the chip's own rate (60 MHz / 2 / 1248 = 24038.46 Hz), from the send. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef int8_t s8;typedef int16_t s16;typedef int32_t s32;typedef uint64_t u64;

/* ---------------------------------------------------------------- QSound */
enum{DATA_PAN_TAB=0x110,DATA_ADPCM_TAB=0x9dc,DATA_FILTER_TAB=0xd53,STATE_INIT1=0x288,STATE_INIT2=0x61a,STATE_REFRESH1=0x039,STATE_REFRESH2=0x04f,
     STATE_NORMAL1=0x314,STATE_NORMAL2=0x6b2,PAN_TABLE_DRY=0,PAN_TABLE_WET=98,PAN_TABLE_CH_OFFSET=196,FILTER_ENTRY_SIZE=95,DELAY_BASE_OFFSET=0x554,DELAY_BASE_OFFSET2=0x53c};
typedef struct{u16 bank;s16 addr;u16 phase,rate;s16 loop_len,end_addr,volume,echo;}Voice;
typedef struct{u16 start_addr,end_addr,bank;s16 volume;u16 flag;s16 cur_vol,step_size;u16 cur_addr;}Adpcm;
typedef struct{int tap_count,delay_pos;u16 table_pos;s16 taps[95],delay_line[95];}Fir;
typedef struct{s16 delay,volume,write_pos,read_pos,delay_line[51];}Delay;
typedef struct{u16 end_pos;s16 feedback,length,last_sample,delay_line[1024],delay_pos;}Echo;
static struct{
    Voice voice[16];Adpcm adpcm[3];u16 voice_pan[19];s16 voice_output[19];Echo echo;Fir filter[2],alt_filter[2];Delay wet[2],dry[2];
    u16 state,next_state,delay_update;int state_counter;u8 ready_flag;u16 data_latch;s16 out[2];u16 *map[256];
}q;
static u16 dsp_rom[0x1000];static u8 *samples;static u32 samples_mask;
static s32 clamp(s32 v,s32 lo,s32 hi){return v<lo?lo:v>hi?hi:v;}
static u16 dsp(u16 a){return dsp_rom[a&0xfff];}
static s16 read_sample(u16 bank,u16 address){return (s16)(samples[(((u32)(bank&0x7fff)<<16)|address)&samples_mask]<<8);}
static void q_map(void)
{
    int i;memset(q.map,0,sizeof q.map);
    for(i=0;i<16;i++){
        q.map[(i<<3)+0]=&q.voice[(i+1)%16].bank;q.map[(i<<3)+1]=(u16 *)&q.voice[i].addr;q.map[(i<<3)+2]=&q.voice[i].rate;q.map[(i<<3)+3]=&q.voice[i].phase;
        q.map[(i<<3)+4]=(u16 *)&q.voice[i].loop_len;q.map[(i<<3)+5]=(u16 *)&q.voice[i].end_addr;q.map[(i<<3)+6]=(u16 *)&q.voice[i].volume;
        q.map[i+0x80]=&q.voice_pan[i];q.map[i+0xba]=(u16 *)&q.voice[i].echo;
    }
    for(i=0;i<3;i++){
        q.map[(i<<2)+0xca]=&q.adpcm[i].start_addr;q.map[(i<<2)+0xcb]=&q.adpcm[i].end_addr;q.map[(i<<2)+0xcc]=&q.adpcm[i].bank;q.map[(i<<2)+0xcd]=(u16 *)&q.adpcm[i].volume;
        q.map[i+0xd6]=&q.adpcm[i].flag;q.map[i+0x90]=&q.voice_pan[16+i];
    }
    q.map[0x93]=(u16 *)&q.echo.feedback;q.map[0xd9]=&q.echo.end_pos;q.map[0xe2]=&q.delay_update;q.map[0xe3]=&q.next_state;
    for(i=0;i<2;i++){
        q.map[(i<<1)+0xda]=&q.filter[i].table_pos;q.map[(i<<1)+0xde]=(u16 *)&q.wet[i].delay;q.map[(i<<1)+0xe4]=(u16 *)&q.wet[i].volume;
        q.map[(i<<1)+0xdb]=&q.alt_filter[i].table_pos;q.map[(i<<1)+0xdf]=(u16 *)&q.dry[i].delay;q.map[(i<<1)+0xe5]=(u16 *)&q.dry[i].volume;
    }
}
static void q_init(void)
{
    int mode=q.state==STATE_INIT2,i;
    if(q.state_counter>=2){q.state_counter=0;q.state=q.next_state;return;}
    if(q.state_counter==1){q.state_counter++;return;}
    memset(q.voice,0,sizeof q.voice);memset(q.adpcm,0,sizeof q.adpcm);memset(q.filter,0,sizeof q.filter);memset(q.alt_filter,0,sizeof q.alt_filter);
    memset(q.wet,0,sizeof q.wet);memset(q.dry,0,sizeof q.dry);memset(&q.echo,0,sizeof q.echo);
    for(i=0;i<19;i++){q.voice_pan[i]=DATA_PAN_TAB+0x10;q.voice_output[i]=0;}
    for(i=0;i<16;i++)q.voice[i].bank=0x8000;
    for(i=0;i<3;i++)q.adpcm[i].bank=0x8000;
    if(!mode){
        q.wet[0].delay=0;q.dry[0].delay=46;q.wet[1].delay=0;q.dry[1].delay=48;
        q.filter[0].table_pos=DATA_FILTER_TAB+FILTER_ENTRY_SIZE*1;q.filter[1].table_pos=DATA_FILTER_TAB+FILTER_ENTRY_SIZE*2;
        q.echo.end_pos=DELAY_BASE_OFFSET+6;q.next_state=STATE_REFRESH1;
    }else{
        q.wet[0].delay=1;q.dry[0].delay=0;q.wet[1].delay=0;q.dry[1].delay=0;
        q.filter[0].table_pos=0xf73;q.filter[1].table_pos=0xfa4;q.alt_filter[0].table_pos=0xf73;q.alt_filter[1].table_pos=0xfa4;
        q.echo.end_pos=DELAY_BASE_OFFSET2+6;q.next_state=STATE_REFRESH2;
    }
    q.wet[0].volume=q.dry[0].volume=q.wet[1].volume=q.dry[1].volume=0x3fff;
    q.delay_update=1;q.ready_flag=0;q.state_counter=1;
}
static s16 voice_update(Voice *v,s32 *echo_out)
{
    const s16 output=(s16)((v->volume*read_sample(v->bank,(u16)v->addr))>>14);s32 new_phase;
    *echo_out+=(s32)((u32)(output*v->echo)<<2);
    new_phase=v->rate+(s32)(((u32)(s32)v->addr<<12)|(v->phase>>4));
    if((new_phase>>12)>=v->end_addr)new_phase-=(s32)((u32)(s32)v->loop_len<<12);
    new_phase=clamp(new_phase,-0x8000000,0x7FFFFFF);
    v->addr=(s16)(new_phase>>12);v->phase=(u16)(((u32)new_phase<<4)&0xffff);
    return output;
}
static s16 adpcm_update(Adpcm *a,s16 curr_sample,int nibble)
{
    s8 step;s32 delta;
    if(!nibble){
        if(a->cur_addr==a->end_addr)a->cur_vol=0;
        if(a->flag){curr_sample=0;a->flag=0;a->step_size=10;a->cur_vol=a->volume;a->cur_addr=a->start_addr;}
        step=(s8)(read_sample(a->bank,a->cur_addr)>>8);
    }else step=(s8)(read_sample(a->bank,a->cur_addr++)>>4);
    step>>=4;
    delta=((1+abs(step<<1))*a->step_size)>>1;
    if(step<=0)delta=-delta;
    delta+=curr_sample;delta=clamp(delta,-32768,32767);
    a->step_size=(s16)((dsp((u16)(DATA_ADPCM_TAB+8+step))*a->step_size)>>6);
    a->step_size=(s16)clamp(a->step_size,1,2000);
    return (s16)((delta*a->cur_vol)>>16);
}
static s16 echo_apply(Echo *e,s32 input)
{
    s32 old_sample=e->delay_line[e->delay_pos],new_sample;const s32 last_sample=e->last_sample;
    e->last_sample=(s16)old_sample;old_sample=(old_sample+last_sample)>>1;
    new_sample=input+(s32)((u32)(old_sample*e->feedback)<<2);
    e->delay_line[e->delay_pos++]=(s16)(new_sample>>16);
    if(e->delay_pos>=e->length)e->delay_pos=0;
    return (s16)old_sample;
}
static s32 fir_apply(Fir *f,s16 input)
{
    s32 output=0;int tap=0;
    for(;tap<f->tap_count-1;tap++){
        output-=(s32)((u32)(f->taps[tap]*f->delay_line[f->delay_pos++])<<2);
        if(f->delay_pos>=f->tap_count-1)f->delay_pos=0;
    }
    output-=(s32)((u32)(f->taps[tap]*input)<<2);
    f->delay_line[f->delay_pos++]=input;
    if(f->delay_pos>=f->tap_count-1)f->delay_pos=0;
    return output;
}
static s32 delay_apply(Delay *d,s32 input)
{
    s32 output;
    d->delay_line[d->write_pos++]=(s16)(input>>16);if(d->write_pos>=51)d->write_pos=0;
    output=d->delay_line[d->read_pos++]*d->volume;if(d->read_pos>=51)d->read_pos=0;
    return output;
}
static void delay_update(Delay *d){const s16 n=(s16)((d->write_pos-d->delay)%51);d->read_pos=(s16)(n<0?n+51:n);}
static void q_normal(void)
{
    s32 echo_input=0;int i,ch,adpcm_voice;s16 echo_output;
    q.ready_flag=0x80;
    q.echo.length=(s16)(q.echo.end_pos-(q.state==STATE_NORMAL2?DELAY_BASE_OFFSET2:DELAY_BASE_OFFSET));
    q.echo.length=(s16)clamp(q.echo.length,0,1024);
    for(i=0;i<16;i++)q.voice_output[i]=voice_update(&q.voice[i],&echo_input);
    adpcm_voice=q.state_counter%3;
    q.voice_output[16+adpcm_voice]=adpcm_update(&q.adpcm[adpcm_voice],q.voice_output[16+adpcm_voice],q.state_counter/3);
    echo_output=echo_apply(&q.echo,echo_input);
    for(ch=0;ch<2;ch++){
        s32 wet=ch==1?(s32)((u32)(s32)echo_output<<14):0,dry=ch==0?(s32)((u32)(s32)echo_output<<14):0,output;
        for(i=0;i<19;i++){
            u16 pan_index=(u16)(q.voice_pan[i]+ch*PAN_TABLE_CH_OFFSET);
            dry-=q.voice_output[i]*(s16)dsp((u16)(pan_index+PAN_TABLE_DRY));
            wet-=q.voice_output[i]*(s16)dsp((u16)(pan_index+PAN_TABLE_WET));
        }
        dry=(s32)((u32)clamp(dry,-0x1fffffff,0x1fffffff)<<2);wet=(s32)((u32)clamp(wet,-0x1fffffff,0x1fffffff)<<2);
        wet=fir_apply(&q.filter[ch],(s16)(wet>>16));
        if(q.state==STATE_NORMAL2)dry=fir_apply(&q.alt_filter[ch],(s16)(dry>>16));
        output=(s32)((u32)delay_apply(&q.wet[ch],wet)+(u32)delay_apply(&q.dry[ch],dry));
        output=(s32)(((u32)output+0x2000u)&~0x3fffu);
        q.out[ch]=(s16)clamp(output>>14,-0x7fff,0x7fff);
        if(q.delay_update){delay_update(&q.wet[ch]);delay_update(&q.dry[ch]);}
    }
    q.delay_update=0;
    if(++q.state_counter>5){q.state_counter=0;q.state=q.next_state;}
}
static void q_sample(void)
{
    int ch,i;
    switch(q.state){
    case STATE_REFRESH1:
        for(ch=0;ch<2;ch++){q.filter[ch].delay_pos=0;q.filter[ch].tap_count=95;for(i=0;i<95;i++)q.filter[ch].taps[i]=(s16)dsp((u16)(q.filter[ch].table_pos+i));}
        q.state=q.next_state=STATE_NORMAL1;break;
    case STATE_REFRESH2:
        for(ch=0;ch<2;ch++){
            q.filter[ch].delay_pos=0;q.filter[ch].tap_count=45;for(i=0;i<45;i++)q.filter[ch].taps[i]=(s16)dsp((u16)(q.filter[ch].table_pos+i));
            q.alt_filter[ch].delay_pos=0;q.alt_filter[ch].tap_count=44;for(i=0;i<44;i++)q.alt_filter[ch].taps[i]=(s16)dsp((u16)(q.alt_filter[ch].table_pos+i));
        }
        q.state=q.next_state=STATE_NORMAL2;break;
    case STATE_NORMAL1:case STATE_NORMAL2:q_normal();break;
    default:q_init();break;
    }
}

/* ---------------------------------------------------------------- the board */
static u8 rom_op[0x8000],rom_data[0x8000],rom_file[0x20000],ram1[0x1000],ram2[0x1000];static unsigned bank;
static u64 now;                           /* in 1/120 000 000 s: a Z80 cycle is 15, a sample 4992 */
static u64 sampled;static FILE *raw,*trace;static int recording;static double sent_at;static u32 writes;
static void q_run(void)
{
    while(sampled+4992<=now){
        q_sample();sampled+=4992;
        if(recording&&raw){u8 b[4]={(u8)q.out[0],(u8)(q.out[0]>>8),(u8)q.out[1],(u8)(q.out[1]>>8)};fwrite(b,1,4,raw);}
    }
}
static u8 rb(u16 a)
{
    if(a<0x8000)return rom_data[a];
    if(a<0xc000)return rom_file[0x8000+bank*0x4000+(a-0x8000)];
    if(a<0xd000)return ram1[a-0xc000];
    if(a==0xd007){q_run();return q.ready_flag;}
    if(a>=0xf000)return ram2[a-0xf000];
    return 0xff;
}
static u8 rop(u16 a){return a<0x8000?rom_op[a]:rb(a);}
static void wb(u16 a,u8 v)
{
    if(a>=0xc000&&a<0xd000)ram1[a-0xc000]=v;
    else if(a>=0xf000)ram2[a-0xf000]=v;
    else if(a==0xd000)q.data_latch=(u16)((q.data_latch&0x00ff)|(v<<8));
    else if(a==0xd001)q.data_latch=(u16)((q.data_latch&0xff00)|v);
    else if(a==0xd002){
        q_run();if(q.map[v])*q.map[v]=q.data_latch;q.ready_flag=0;writes++;
        if(trace)fprintf(trace,"%.6f %02x %04x\n",(double)now/120000000.0,v,q.data_latch);
    }else if(a==0xd003)bank=v&0x0f;
}

/* Kabuki (MAME's kabuki.cpp) */
static int bitswap1(int src,int key,int select)
{
    if(select&(1<<((key>>0)&7)))src=(src&0xfc)|((src&0x01)<<1)|((src&0x02)>>1);
    if(select&(1<<((key>>4)&7)))src=(src&0xf3)|((src&0x04)<<1)|((src&0x08)>>1);
    if(select&(1<<((key>>8)&7)))src=(src&0xcf)|((src&0x10)<<1)|((src&0x20)>>1);
    if(select&(1<<((key>>12)&7)))src=(src&0x3f)|((src&0x40)<<1)|((src&0x80)>>1);
    return src;
}
static int bitswap2(int src,int key,int select)
{
    if(select&(1<<((key>>12)&7)))src=(src&0xfc)|((src&0x01)<<1)|((src&0x02)>>1);
    if(select&(1<<((key>>8)&7)))src=(src&0xf3)|((src&0x04)<<1)|((src&0x08)>>1);
    if(select&(1<<((key>>4)&7)))src=(src&0xcf)|((src&0x10)<<1)|((src&0x20)>>1);
    if(select&(1<<((key>>0)&7)))src=(src&0x3f)|((src&0x40)<<1)|((src&0x80)>>1);
    return src;
}
static int bytedecode(int src,int k1,int k2,int xor_key,int select)
{
    src=bitswap1(src,k1&0xffff,select&0xff);src=((src&0x7f)<<1)|((src&0x80)>>7);
    src=bitswap2(src,k1>>16,select&0xff);src^=xor_key;src=((src&0x7f)<<1)|((src&0x80)>>7);
    src=bitswap2(src,k2&0xffff,select>>8);src=((src&0x7f)<<1)|((src&0x80)>>7);
    src=bitswap1(src,k2>>16,select>>8);return src;
}
static void decode(void)                  /* The Punisher's keys */
{
    int a;
    for(a=0;a<0x8000;a++){
        rom_op[a]=(u8)bytedecode(rom_file[a],0x67452103,0x75316024,0x22,a+0x2222);
        rom_data[a]=(u8)bytedecode(rom_file[a],0x67452103,0x75316024,0x22,(a^0x1fc0)+0x2222+1);
    }
}

/* ---------------------------------------------------------------- Z80 */
enum{FC=1,FN=2,FP=4,FX=8,FH=16,FY=32,FZ=64,FS=128};
static u8 R8[8];                          /* B C D E H L F A */
#define rB R8[0]
#define rC R8[1]
#define rD R8[2]
#define rE R8[3]
#define rH R8[4]
#define rL R8[5]
#define rF R8[6]
#define rA R8[7]
static u8 alt[8];static u16 IX,IY,SP,PC;static u8 I,Rr,iff1,iff2,im,halted,ei_wait;static int irq_line;
static u8 szp[256];
static u16 BC(void){return (u16)(rB<<8|rC);}static u16 DE(void){return (u16)(rD<<8|rE);}static u16 HL(void){return (u16)(rH<<8|rL);}
static void sBC(u16 v){rB=(u8)(v>>8);rC=(u8)v;}static void sDE(u16 v){rD=(u8)(v>>8);rE=(u8)v;}static void sHL(u16 v){rH=(u8)(v>>8);rL=(u8)v;}
static u8 arg(void){return rb(PC++);}
static u16 arg16(void){u16 l=arg();return (u16)(l|arg()<<8);}
static u8 fetch(void){Rr=(u8)((Rr&0x80)|((Rr+1)&0x7f));return rop(PC++);}
static u16 r16(u16 a){return (u16)(rb(a)|rb((u16)(a+1))<<8);}
static void w16(u16 a,u16 v){wb(a,(u8)v);wb((u16)(a+1),(u8)(v>>8));}
static void push(u16 v){SP-=2;w16(SP,v);}
static u16 pop(void){u16 v=r16(SP);SP+=2;return v;}
static void add8(u8 v,int c){unsigned r=rA+v+c;rF=(u8)((r&0xa8)|(((u8)r)?0:FZ)|((rA^v^r)&FH)|((((rA^~v)&(rA^r))&0x80)?FP:0)|(r>>8));rA=(u8)r;}
static void sub8(u8 v,int c,int keep){unsigned r=rA-v-c;u8 f=(u8)((r&0x80)|(((u8)r)?0:FZ)|((rA^v^r)&FH)|((((rA^v)&(rA^r))&0x80)?FP:0)|FN|((r>>8)&1));
    if(keep)f|=v&0x28;else{f|=r&0x28;rA=(u8)r;}rF=f;}
static void and8(u8 v){rA&=v;rF=(u8)(szp[rA]|FH);}static void xor8(u8 v){rA^=v;rF=szp[rA];}static void or8(u8 v){rA|=v;rF=szp[rA];}
static u8 inc8(u8 v){v++;rF=(u8)((rF&FC)|(v&0xa8)|(v?0:FZ)|((v&15)?0:FH)|(v==0x80?FP:0));return v;}
static u8 dec8(u8 v){v--;rF=(u8)((rF&FC)|FN|(v&0xa8)|(v?0:FZ)|((v&15)==15?FH:0)|(v==0x7f?FP:0));return v;}
static void alu(int y,u8 v){switch(y){case 0:add8(v,0);break;case 1:add8(v,rF&FC);break;case 2:sub8(v,0,0);break;case 3:sub8(v,rF&FC,0);break;case 4:and8(v);break;case 5:xor8(v);break;case 6:or8(v);break;default:sub8(v,0,1);}}
static u16 add16(u16 a,u16 b){u32 r=(u32)a+b;rF=(u8)((rF&(FS|FZ|FP))|((r>>8)&0x28)|(((a^b^r)>>8)&FH)|(r>>16));return (u16)r;}
static u8 rot(int y,u8 v)
{
    u8 c=rF&FC,r;
    switch(y){case 0:r=(u8)(v<<1|v>>7);c=v>>7;break;case 1:r=(u8)(v>>1|v<<7);c=v&1;break;case 2:r=(u8)(v<<1|c);c=v>>7;break;case 3:r=(u8)(v>>1|c<<7);c=v&1;break;
        case 4:r=(u8)(v<<1);c=v>>7;break;case 5:r=(u8)((v>>1)|(v&0x80));c=v&1;break;case 6:r=(u8)(v<<1|1);c=v>>7;break;default:r=v>>1;c=v&1;}
    rF=(u8)(szp[r]|c);return r;
}
static int cond(int y){switch(y){case 0:return !(rF&FZ);case 1:return rF&FZ;case 2:return !(rF&FC);case 3:return rF&FC;case 4:return !(rF&FP);case 5:return rF&FP;case 6:return !(rF&FS);default:return rF&FS;}}
static const u8 cyc[256]={
 4,10,7,6,4,4,7,4,4,11,7,6,4,4,7,4, 8,10,7,6,4,4,7,4,12,11,7,6,4,4,7,4, 7,10,16,6,4,4,7,4,7,11,16,6,4,4,7,4, 7,10,13,6,11,11,10,4,7,11,13,6,4,4,7,4,
 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 7,7,7,7,7,7,4,7,4,4,4,4,4,4,7,4,
 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4, 4,4,4,4,4,4,7,4,4,4,4,4,4,4,7,4,
 5,10,10,10,10,11,7,11,5,10,10,0,10,17,7,11, 5,10,10,11,10,11,7,11,5,4,10,11,10,0,7,11, 5,10,10,19,10,11,7,11,5,4,10,4,10,0,7,11, 5,10,10,4,10,11,7,11,5,6,10,4,10,0,7,11};
static u8 port_in(u16 p){(void)p;return 0xff;}static void port_out(u16 p,u8 v){(void)p;(void)v;}
static int cb(int mode,u16 xy)            /* mode 0: plain; else (IX/IY+d), displacement already taken */
{
    u8 op=mode?arg():fetch();int x=op>>6,y=(op>>3)&7,z=op&7,idx=z^1?0:0;u8 v;u16 a=mode?xy:HL();int mem=mode||z==6,t;
    (void)idx;
    v=mem?rb(a):R8[z==7?7:z];
    if(x==1){rF=(u8)((rF&FC)|FH|(szp[v&(1<<y)]&~FP)|((v&(1<<y))?0:(FZ|FP))|(mem?(a>>8)&0x28:v&0x28));if((v&(1<<y)))rF&=~(FZ);return mode?20:mem?12:8;}
    if(x==0)v=rot(y,v);else if(x==2)v&=(u8)~(1<<y);else v|=(u8)(1<<y);
    if(mem)wb(a,v);
    if(!mem||(mode&&z!=6))R8[z==7?7:z]=v;
    t=mode?23:mem?15:8;return t;
}
static int ed(void)
{
    u8 op=fetch();int y=(op>>3)&7,p=y>>1;u16 t;u32 r;u8 v;
    switch(op){
    case 0x40:case 0x48:case 0x50:case 0x58:case 0x60:case 0x68:case 0x70:case 0x78:v=port_in(BC());if(y!=6)R8[y==7?7:y]=v;rF=(u8)((rF&FC)|szp[v]);return 12;
    case 0x41:case 0x49:case 0x51:case 0x59:case 0x61:case 0x69:case 0x71:case 0x79:port_out(BC(),y==6?0:R8[y==7?7:y]);return 12;
    case 0x42:case 0x52:case 0x62:case 0x72:case 0x4a:case 0x5a:case 0x6a:case 0x7a:{
        u16 h=HL(),o=p==0?BC():p==1?DE():p==2?h:SP;int c=rF&FC;
        if(op&8){r=(u32)h+o+c;rF=(u8)(((r>>8)&0xa8)|(((u16)r)?0:FZ)|(((h^o^r)>>8)&FH)|((((h^~o)&(h^r))&0x8000)?FP:0)|(r>>16));}
        else{r=(u32)h-o-c;rF=(u8)(((r>>8)&0xa8)|(((u16)r)?0:FZ)|(((h^o^r)>>8)&FH)|((((h^o)&(h^r))&0x8000)?FP:0)|FN|((r>>16)&1));}
        sHL((u16)r);return 15;}
    case 0x43:w16(arg16(),BC());return 20;case 0x53:w16(arg16(),DE());return 20;case 0x63:w16(arg16(),HL());return 20;case 0x73:w16(arg16(),SP);return 20;
    case 0x4b:sBC(r16(arg16()));return 20;case 0x5b:sDE(r16(arg16()));return 20;case 0x6b:sHL(r16(arg16()));return 20;case 0x7b:SP=r16(arg16());return 20;
    case 0x44:case 0x4c:case 0x54:case 0x5c:case 0x64:case 0x6c:case 0x74:case 0x7c:v=rA;rA=0;sub8(v,0,0);return 8;
    case 0x45:case 0x4d:case 0x55:case 0x5d:case 0x65:case 0x6d:case 0x75:case 0x7d:PC=pop();iff1=iff2;return 14;
    case 0x46:case 0x4e:case 0x66:case 0x6e:im=0;return 8;case 0x56:case 0x76:im=1;return 8;case 0x5e:case 0x7e:im=2;return 8;
    case 0x47:I=rA;return 9;case 0x4f:Rr=rA;return 9;
    case 0x57:rA=I;rF=(u8)((rF&FC)|(szp[rA]&~FP)|(iff2?FP:0));return 9;case 0x5f:rA=Rr;rF=(u8)((rF&FC)|(szp[rA]&~FP)|(iff2?FP:0));return 9;
    case 0x67:v=rb(HL());wb(HL(),(u8)(v>>4|rA<<4));rA=(u8)((rA&0xf0)|(v&15));rF=(u8)((rF&FC)|szp[rA]);return 18;
    case 0x6f:v=rb(HL());wb(HL(),(u8)(v<<4|(rA&15)));rA=(u8)((rA&0xf0)|(v>>4));rF=(u8)((rF&FC)|szp[rA]);return 18;
    case 0xa0:case 0xa8:case 0xb0:case 0xb8:{       /* LDI LDD LDIR LDDR */
        int d=(op&8)?-1:1;v=rb(HL());wb(DE(),v);sHL((u16)(HL()+d));sDE((u16)(DE()+d));sBC((u16)(BC()-1));v=(u8)(v+rA);
        rF=(u8)((rF&(FS|FZ|FC))|(v&FX)|((v&2)?FY:0)|(BC()?FP:0));
        if((op&0x10)&&BC()){PC-=2;return 21;}return 16;}
    case 0xa1:case 0xa9:case 0xb1:case 0xb9:{       /* CPI CPD CPIR CPDR */
        int d=(op&8)?-1:1;u8 c=rF&FC,res;v=rb(HL());res=(u8)(rA-v);sHL((u16)(HL()+d));sBC((u16)(BC()-1));
        rF=(u8)(c|FN|(res&FS)|(res?0:FZ)|((rA^v^res)&FH)|(BC()?FP:0));{u8 n=(u8)(res-((rF&FH)?1:0));rF|=(n&FX)|((n&2)?FY:0);}
        if((op&0x10)&&BC()&&res){PC-=2;return 21;}return 16;}
    case 0xa2:case 0xaa:case 0xb2:case 0xba:{int d=(op&8)?-1:1;wb(HL(),port_in(BC()));sHL((u16)(HL()+d));rB--;rF=(u8)((rF&FC)|FN|(rB?0:FZ));if((op&0x10)&&rB){PC-=2;return 21;}return 16;}
    case 0xa3:case 0xab:case 0xb3:case 0xbb:{int d=(op&8)?-1:1;port_out(BC(),rb(HL()));sHL((u16)(HL()+d));rB--;rF=(u8)((rF&FC)|FN|(rB?0:FZ));if((op&0x10)&&rB){PC-=2;return 21;}return 16;}
    default:(void)t;return 8;
    }
}
static int step(void)
{
    int mode=0,extra=0;u8 op;u16 *xy=0;
    if(irq_line&&iff1&&!ei_wait){
        halted=0;iff1=iff2=0;irq_line=0;Rr=(u8)((Rr&0x80)|((Rr+1)&0x7f));
        if(im==2){push(PC);PC=r16((u16)(I<<8|0xff));return 19;}
        push(PC);PC=0x38;return 13;
    }
    ei_wait=0;
    if(halted)return 4;
again:
    op=fetch();
    if(op==0xdd){mode=1;xy=&IX;extra+=4;goto again;}
    if(op==0xfd){mode=2;xy=&IY;extra+=4;goto again;}
    {
        int x=op>>6,y=(op>>3)&7,z=op&7,p=y>>1,t=cyc[op]+extra;u16 hl=mode?*xy:HL(),a,v16;u8 v;
#define SETHL(v) do{if(mode)*xy=(u16)(v);else sHL((u16)(v));}while(0)
#define EA() (mode?(extra+=0,(u16)(*xy+(s8)arg())):HL())
#define GET8X(i) ((i)==4&&mode?(u8)(*xy>>8):(i)==5&&mode?(u8)*xy:R8[(i)==7?7:(i)])
#define SET8X(i,v) do{if((i)==4&&mode)*xy=(u16)((*xy&0xff)|((v)<<8));else if((i)==5&&mode)*xy=(u16)((*xy&0xff00)|(u8)(v));else R8[(i)==7?7:(i)]=(u8)(v);}while(0)
        if(x==1){
            if(op==0x76){halted=1;return t;}
            if(z==6){a=EA();R8[y==7?7:y]=rb(a);return t+(mode?8:0);}
            if(y==6){a=EA();wb(a,R8[z==7?7:z]);return t+(mode?8:0);}
            v=GET8X(z);SET8X(y,v);return t;
        }
        if(x==2){
            if(z==6){a=EA();alu(y,rb(a));return t+(mode?8:0);}
            alu(y,GET8X(z));return t;
        }
        if(x==0)switch(z){
        case 0:
            if(y==0)return t;
            if(y==1){u8 s[2]={rA,rF};rA=alt[7];rF=alt[6];alt[7]=s[0];alt[6]=s[1];return t;}
            if(y==2){s8 d=(s8)arg();if(--rB){PC=(u16)(PC+d);return 13;}return 8;}
            if(y==3){s8 d=(s8)arg();PC=(u16)(PC+d);return t;}
            {s8 d=(s8)arg();if(cond(y-4)){PC=(u16)(PC+d);return 12;}return 7;}
        case 1:
            if(y&1){v16=p==0?BC():p==1?DE():p==2?hl:SP;SETHL(add16(hl,v16));return t;}
            v16=arg16();if(p==0)sBC(v16);else if(p==1)sDE(v16);else if(p==2)SETHL(v16);else SP=v16;return t;
        case 2:
            switch(y){case 0:wb(BC(),rA);break;case 1:rA=rb(BC());break;case 2:wb(DE(),rA);break;case 3:rA=rb(DE());break;
                case 4:w16(arg16(),hl);break;case 5:SETHL(r16(arg16()));break;case 6:wb(arg16(),rA);break;default:rA=rb(arg16());}
            return t;
        case 3:
            v16=(u16)((y&1)?-1:1);
            if(p==0)sBC((u16)(BC()+v16));else if(p==1)sDE((u16)(DE()+v16));else if(p==2)SETHL(hl+v16);else SP=(u16)(SP+v16);return t;
        case 4:if(y==6){a=EA();wb(a,inc8(rb(a)));return t+(mode?8:0);}v=inc8(GET8X(y));SET8X(y,v);return t;
        case 5:if(y==6){a=EA();wb(a,dec8(rb(a)));return t+(mode?8:0);}v=dec8(GET8X(y));SET8X(y,v);return t;
        case 6:if(y==6){a=EA();wb(a,arg());return t+(mode?5:0);}v=arg();SET8X(y,v);return t;
        default:
            switch(y){
            case 0:rA=(u8)(rA<<1|rA>>7);rF=(u8)((rF&(FS|FZ|FP))|(rA&0x29));break;
            case 1:rF=(u8)((rF&(FS|FZ|FP))|(rA&1));rA=(u8)(rA>>1|rA<<7);rF|=rA&0x28;break;
            case 2:v=rA>>7;rA=(u8)(rA<<1|(rF&FC));rF=(u8)((rF&(FS|FZ|FP))|v|(rA&0x28));break;
            case 3:v=rA&1;rA=(u8)(rA>>1|(rF&FC)<<7);rF=(u8)((rF&(FS|FZ|FP))|v|(rA&0x28));break;
            case 4:{u8 c=rF&FC,h=rF&FH,n=rF&FN,add=0,nc=c,lo=rA&15;
                if(h||lo>9)add=6;if(c||rA>0x99){add|=0x60;nc=1;}
                if(n){h=(u8)(h&&lo<6?FH:0);rA=(u8)(rA-add);}else{h=(u8)(lo>9?FH:0);rA=(u8)(rA+add);}
                rF=(u8)(szp[rA]|nc|n|h);break;}
            case 5:rA=(u8)~rA;rF=(u8)((rF&(FS|FZ|FP|FC))|FH|FN|(rA&0x28));break;
            case 6:rF=(u8)((rF&(FS|FZ|FP))|FC|(rA&0x28));break;
            default:rF=(u8)((rF&(FS|FZ|FP))|((rF&FC)?FH:FC)|(rA&0x28));
            }
            return t;
        }
        switch(z){                         /* x==3 */
        case 0:if(cond(y)){PC=pop();return 11;}return 5;
        case 1:
            if(!(y&1)){v16=pop();if(p==0)sBC(v16);else if(p==1)sDE(v16);else if(p==2)SETHL(v16);else{rA=(u8)(v16>>8);rF=(u8)v16;}return t;}
            if(p==0){PC=pop();return t;}
            if(p==1){u8 s[6];memcpy(s,R8,6);memcpy(R8,alt,6);memcpy(alt,s,6);return t;}
            if(p==2){PC=hl;return t;}
            SP=hl;return t;
        case 2:a=arg16();if(cond(y))PC=a;return t;
        case 3:
            switch(y){
            case 0:PC=arg16();return t;
            case 1:if(mode){a=(u16)(*xy+(s8)arg());return cb(mode,a);}return cb(0,0);
            case 2:port_out((u16)(rA<<8|arg()),rA);return t;
            case 3:rA=port_in((u16)(rA<<8|arg()));return t;
            case 4:v16=r16(SP);w16(SP,hl);SETHL(v16);return t;
            case 5:{u16 d=DE();sDE(HL());sHL(d);return t;}
            case 6:iff1=iff2=0;return t;
            default:iff1=iff2=1;ei_wait=1;return t;
            }
        case 4:a=arg16();if(cond(y)){push(PC);PC=a;return 17;}return 10;
        case 5:
            if(!(y&1)){push(p==0?BC():p==1?DE():p==2?hl:(u16)(rA<<8|rF));return t;}
            if(p==0){a=arg16();push(PC);PC=a;return t;}
            if(p==2)return ed()+extra;
            return t;                      /* DD/FD handled above */
        case 6:alu(y,arg());return t;
        default:push(PC);PC=(u16)(y*8);return t;
        }
    }
}

/* ---------------------------------------------------------------- main */
static void load(const char *path,u8 *to,size_t size)
{
    FILE *f=fopen(path,"rb");if(!f||fread(to,1,size,f)!=size){fprintf(stderr,"cannot read %s\n",path);exit(1);}fclose(f);
}
static int dbg,released;static u64 release_at=60000000;
/* The program keeps 0x40 bytes per track (a voice of the chip) at 0xF200: +2 in use, +0x32 its priority. */
static FILE *tracks;
static void track_changes(void)
{
    static u8 was[16][2];int n;
    for(n=0;n<16;n++){
        const u8 *t=ram2+0x200+n*0x40;
        if(t[2]!=was[n][0]||t[0x32]!=was[n][1]){was[n][0]=t[2];was[n][1]=t[0x32];if(recording)fprintf(tracks,"%.4f %d %d %d\n",(double)now/120000000.0-sent_at,n,t[2],t[0x32]);}
    }
}
static void run(double seconds)
{
    static u64 next_irq=480000;u64 until=now+(u64)(seconds*120000000.0);
    while(now<until){
        if(now>=next_irq){irq_line=1;next_irq+=480000;if(tracks)track_changes();}
        if(!released&&now>=release_at){released=1;memset(ram1,0xff,sizeof ram1);ram1[0xffd]=0x88;}   /* the 68000, once it has started */      /* 250 Hz, held until taken */
        if(dbg){dbg--;fprintf(stderr,"%04x %02x%02x%02x A%02x F%02x BC%04x DE%04x HL%04x SP%04x\n",PC,rop(PC),rb(PC+1),rb(PC+2),rA,rF,BC(),DE(),HL(),SP);}
        now+=(u64)step()*15u;
    }
    q_run();
}
static void send(unsigned code,const u8 *b)
{
    static const int at[9]={3,4,6,7,8,9,10,11,12};int i;
    ram1[0]=(u8)(code>>8);ram1[1]=(u8)code;for(i=0;i<9;i++)ram1[at[i]]=b?b[i]:0;ram1[15]=0;
}
int main(int argc,char **argv)
{
    const char *program=0,*sample_path=0,*dsp_path=0,*trace_path=0,*raw_path=0,*bytes=0,*list_path=0;unsigned code=0;double seconds=10,boot=11.7376;int i;
    u8 packet[9]={0,0,0,0x10,0,0,0,0,0},dspfile[0x2000];FILE *f;long size;
    for(i=1;i<argc;i++){
        if(!strcmp(argv[i],"--program")&&i+1<argc)program=argv[++i];else if(!strcmp(argv[i],"--samples")&&i+1<argc)sample_path=argv[++i];
        else if(!strcmp(argv[i],"--dsp")&&i+1<argc)dsp_path=argv[++i];else if(!strcmp(argv[i],"--trace")&&i+1<argc)trace_path=argv[++i];
        else if(!strcmp(argv[i],"--raw")&&i+1<argc)raw_path=argv[++i];else if(!strcmp(argv[i],"--code")&&i+1<argc)code=(unsigned)strtoul(argv[++i],0,16);
        else if(!strcmp(argv[i],"--seconds")&&i+1<argc)seconds=atof(argv[++i]);else if(!strcmp(argv[i],"--boot")&&i+1<argc)boot=atof(argv[++i]);
        else if(!strcmp(argv[i],"--bytes")&&i+1<argc)bytes=argv[++i];else if(!strcmp(argv[i],"--list")&&i+1<argc)list_path=argv[++i];
        else if(!strcmp(argv[i],"--tracks")&&i+1<argc)tracks=fopen(argv[++i],"w");
        else if(!strcmp(argv[i],"--release")&&i+1<argc)release_at=(u64)(atof(argv[++i])*120000000.0);else{fprintf(stderr,"unknown option %s\n",argv[i]);return 2;}
    }
    if(!program||!sample_path||!dsp_path){fprintf(stderr,"usage: sound_board --program F --samples F --dsp F --code HEX | --list F --seconds N [--trace F] [--raw F] [--tracks F]\n");return 2;}
    if(bytes){unsigned b[9];if(sscanf(bytes,"%x %x %x %x %x %x %x %x %x",b,b+1,b+2,b+3,b+4,b+5,b+6,b+7,b+8)==9)for(i=0;i<9;i++)packet[i]=(u8)b[i];}
    load(program,rom_file,sizeof rom_file);decode();
    load(dsp_path,dspfile,sizeof dspfile);for(i=0;i<0x1000;i++)dsp_rom[i]=(u16)(dspfile[2*i]|dspfile[2*i+1]<<8);
    f=fopen(sample_path,"rb");if(!f){fprintf(stderr,"cannot read %s\n",sample_path);return 1;}
    fseek(f,0,SEEK_END);size=ftell(f);fseek(f,0,SEEK_SET);samples_mask=1;while(samples_mask<(u32)size)samples_mask<<=1;
    samples=calloc(samples_mask,1);if(fread(samples,1,(size_t)size,f)!=(size_t)size)return 1;fclose(f);samples_mask--;
    for(i=0;i<256;i++){int b,par=0;for(b=0;b<8;b++)par^=i>>b&1;szp[i]=(u8)((i&0xa8)|(i?0:FZ)|(par?0:FP));}
    if(getenv("SB_DEBUG"))dbg=atoi(getenv("SB_DEBUG"));
    q_map();memset(R8,0xff,sizeof R8);SP=0xffff;ram1[15]=0xff;
    if(trace_path)trace=fopen(trace_path,"w");
    if(raw_path)raw=fopen(raw_path,"wb");
    run(boot);send(0xff00,0);run(0.67072);
    if(list_path){                         /* several, as a game asks for them: each line a time in seconds from the first, the code and its nine bytes */
        char line[256];double at,last=0;unsigned c,b[9];int n=0;
        f=fopen(list_path,"r");if(!f){fprintf(stderr,"cannot read %s\n",list_path);return 1;}
        while(fgets(line,sizeof line,f)){
            if(sscanf(line,"%lf %x %x %x %x %x %x %x %x %x %x",&at,&c,b,b+1,b+2,b+3,b+4,b+5,b+6,b+7,b+8)!=11)continue;
            if(n++)run(at-last);else{sent_at=(double)now/120000000.0;recording=1;}
            for(i=0;i<9;i++)packet[i]=(u8)b[i];
            send(c,packet);code=c;last=at;if(trace)fprintf(trace,"%.6f send %04x\n",(double)now/120000000.0,c);
        }
        fclose(f);
    }else{
    send(code,packet);sent_at=(double)now/120000000.0;recording=1;
    if(trace)fprintf(trace,"%.6f send %04x\n",sent_at,code);
    }
    {u32 before=writes;run(seconds);if(trace)fprintf(trace,"%.6f end %u\n",(double)now/120000000.0,writes);
     printf("{\"code\":\"%04x\",\"seconds\":%.3f,\"writes_before_send\":%u,\"writes_after_send\":%u,\"packet_taken\":%d,\"pc\":\"%04x\"}\n",code,seconds,before,writes-before,ram1[15]!=0,PC);}
    if(trace)fclose(trace);
    if(raw)fclose(raw);
    if(tracks)fclose(tracks);
    if(getenv("SB_RAM")&&(f=fopen(getenv("SB_RAM"),"wb"))){fwrite(ram1,1,sizeof ram1,f);fwrite(ram2,1,sizeof ram2,f);fclose(f);}   /* the board's two memories, to study its program */
    return 0;
}
