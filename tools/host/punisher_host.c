/* Host check: run the statically lifted arcade program on the PC against a
 * MAME golden (tools/golden_capture.py), from reset.
 *
 * - I/O reads are replayed in order from the golden's log.
 * - Each vblank IRQ is taken at the instruction MAME took it (interrupted PC
 *   and D0-D7/A0-A6 must match), and work RAM plus graphics RAM are compared
 *   with MAME at that moment.
 * - The arcade task kernel (0x884..0xaa5) is native, instruction by
 *   instruction, with one native stack (fiber) per task.
 *
 * Test tool only. Windows fibers. The kernel itself is
 * saturn/punisher_kernel_body.h, the same source the Saturn runtime uses.
 *
 * --model-io  board reads come from saturn/punisher_board.c and must equal
 *             MAME's log (checks the model the Saturn runtime uses).
 * --free N    no golden: board model, idle inputs, and one interrupt each
 *             time the scanner has gone through the 16 slots. Writes one hash of
 *             work RAM + graphics RAM per interrupt (--hash-out FILE) for
 *             comparison with the Saturn build of the same policy. Needs
 *             an executable built with -DNOPOISON.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_cpu.h"
#include "punisher_lang.h"
#include "punisher_board.h"
static Cpu cpu;Cpu *R=&cpu;
u8 *PAGE[256];u8 RAMB[0x10000];u8 ROMB[1];u8 *OPB;
u32 punisher_lift_return_pc,irq_pc;int p_watch=1;
static u8 ROM[0x180000],GFX[0x30000],JUNK[0x10000];
extern void f_dispatch(u32);extern void f_aa6(void);extern void f_578(void);
extern unsigned punisher_abcd(unsigned,unsigned,int*),punisher_sbcd(unsigned,unsigned,int*);

/* ---- diagnostics ---- */
#define TRACE 65536
static u32 trace[TRACE];static unsigned trace_show=48;static unsigned long long icount,irq_icount;static unsigned trace_at;
static u32 SR=0x2700,usp,ssp;static int cur_slot=-1,in_irq;
/* PUNISHER_PROFILE_HEAVY=N: the profile counts only the stretches between interrupts of N instructions or more (the loaded frames of a free run). PUNISHER_LOAD_OUT=FILE: instructions of every stretch, 32-bit little endian. */
#define FRAME_MAX 0x100000u
static unsigned profile_heavy,frame_n;static u32 frame_at[FRAME_MAX];static FILE *load_file;
static unsigned start_area;   /* PUNISHER_START_AREA=N: that game begins at area N (0 first) of its stage: the stage script is entered by its own table (e372) for that area */
static unsigned start_stage;   /* PUNISHER_START_STAGE=N: a new game begins at stage byte N (0..5, 7 bonus), written where the game itself would with its test flag (7c72) */
static unsigned top_returns,candidates;static u8 covered[0x180000];static u32 profile[0xc0000];static const char *profile_path;static unsigned profile_from;   /* PUNISHER_PROFILE=FILE [PUNISHER_PROFILE_FROM=IRQ]: executions of each instruction */static const char *cover_path;static unsigned irqs_taken,cold_resumes,io_warnings,mismatch_frames;
static const char *phase="boot";
static PunisherBoard board;static u8 PAGE_F1[0x10000];static int model_io,free_run;static unsigned model_bad,eeprom_busy_polls;
static int io_sites;static struct{u32 pc,lo,hi;unsigned n;char kind;}site[512];static unsigned site_count;
static void state_dump(void)
{
    unsigned i;
    fprintf(stderr,"  irqs %u  instructions %llu (since irq %llu)  slot %d  sr %04x  phase %s\n",irqs_taken,icount,icount-irq_icount,cur_slot,SR,phase);
    fprintf(stderr,"  d:");for(i=0;i<8;i++)fprintf(stderr," %08x",cpu.d[i]);
    fprintf(stderr,"\n  a:");for(i=0;i<8;i++)fprintf(stderr," %08x",cpu.a[i]);
    fprintf(stderr,"\n  tasks (state.timer pc):");
    for(i=0;i<16;i++){const u8 *t=RAMB+0x4e00+i*0x20;if(t[0]|t[1])fprintf(stderr," %u:%x.%x@%02x%02x%02x",i,t[1],t[2]<<8|t[3],t[7],t[8],t[9]);}
    fprintf(stderr,"\n  flags 5008=%02x 5b48=%02x 5b4f=%02x 5b20=%02x 5b1e=%02x 5b56=%02x 5ade=%02x%02x",RAMB[0x5008],RAMB[0x5b48],RAMB[0x5b4f],RAMB[0x5b20],RAMB[0x5b1e],RAMB[0x5b56],RAMB[0x5ade],RAMB[0x5adf]);
    fprintf(stderr,"\n  trace (oldest first):");
    for(i=0;i<trace_show;i++){if(i%12==0)fprintf(stderr,"\n   ");fprintf(stderr," %06x",trace[(trace_at-trace_show+i)%TRACE]);}
    fprintf(stderr,"\n");
}
/* Per task slot: entries and instructions; entries of every slot each 600 interrupts
 * (the main loop of the game is the slot with most instructions: its entries are game steps). */
static unsigned slot_entries[16],slot_series[64][16],slot_series_n;static unsigned long long slot_instructions[16],slot_began;
static void slot_snapshot(void){if(irqs_taken/600>slot_series_n&&slot_series_n<64){memcpy(slot_series[slot_series_n++],slot_entries,sizeof slot_entries);}}
static void summary(const char *verdict)
{
    unsigned n=0,i;for(i=0;i<sizeof covered;i++)n+=covered[i];
    if(profile_path){FILE *f=fopen(profile_path,"w");if(f){for(i=0;i<0xc0000;i++)if(profile[i])fprintf(f,"%x %u\n",i*2,profile[i]);fclose(f);}}
    if(cover_path){FILE *f=fopen(cover_path,"w");if(f){for(i=0;i<sizeof covered;i++)if(covered[i])fprintf(f,"%x\n",i);fclose(f);}}
    for(i=0;i<site_count;i++)printf("io %c pc %06x %06x-%06x x%u\n",site[i].kind,site[i].pc,site[i].lo,site[i].hi,site[i].n);
    if(model_io)printf("{\"board_model_mismatches\":%u,\"eeprom_busy_polls_not_modelled\":%u,\"unknown_reads\":%u,\"unknown_writes\":%u,\"last_unknown\":\"%x\"}\n",model_bad,eeprom_busy_polls,board.unknown_reads,board.unknown_writes,board.last_unknown);
    {unsigned main_slot=0,k;for(k=1;k<16;k++)if(slot_instructions[k]>slot_instructions[main_slot])main_slot=k;
     printf("{\"main_task_slot\":%u,\"its_entries\":%u,\"its_instructions\":%llu,\"entries_per_600_interrupts\":[",main_slot,slot_entries[main_slot],slot_instructions[main_slot]);
     for(k=0;k<slot_series_n;k++)printf("%s%u",k?",":"",slot_series[k][main_slot]-(k?slot_series[k-1][main_slot]:0));
     printf("]}\n");}
    printf("{\"distinct_instructions\":%u,\"top_returns\":%u,\"candidates\":%u}\n",n,top_returns,candidates);printf("{\"verdict\":\"%s\",\"irqs\":%u,\"instructions\":%llu,\"mismatch_frames\":%u,\"cold_resumes\":%u,\"io_warnings\":%u}\n",verdict,irqs_taken,icount,mismatch_frames,cold_resumes,io_warnings);fflush(stdout);}
static void fail(const char *why,u32 value)
{fprintf(stderr,"STOP: %s %x\n",why,value);state_dump();summary(why);exit(2);}
void f_badjump(u32 a){fail("badjump",a);}
/* A flag was loaded that the last boundary did not store (punisher_flags_abi). */
void f_flagpoison(u32 a){fail("flag read that no boundary stored, at",a);}
void f_unhandled(u32 a){fail("unhandled",a);}
void f_sysreg(void){fail("sysreg",trace[(trace_at-1)%TRACE]);}

/* Lifted code stores only the flags the other side of a boundary can read
 * and (in this build) poisons the rest. A poisoned flag has no value: it
 * reads as 0 here, and the CCR bits it would occupy in a saved SR word are
 * marked "not carried" so the comparison takes MAME's bits for them. Bits
 * that are carried are still compared. */
#define CCPOISON 0x5a5au
#define FLAG(x) ((x)!=CCPOISON&&(x)!=0)
#define K_FLAG(x) FLAG(x)
#include "punisher_kernel_mem.h"
static u32 ccr_missing(void){return (u32)(cpu.ccx==CCPOISON)<<4|(u32)(cpu.ccn==CCPOISON)<<3|(u32)(cpu.ccz==CCPOISON)<<2|(u32)(cpu.ccv==CCPOISON)<<1|(u32)(cpu.ccc==CCPOISON);}
static u8 sr_missing[0x10000];static u16 sr_marked[64];static unsigned sr_marks;
static void sr_mark(u32 a,u32 missing)
{
    a=(a+1)&0xffff;
    if(!missing){sr_missing[a]=0;return;}
    if(!sr_missing[a]){if(sr_marks==64)fail("too many saved SR words between two interrupts",a);sr_marked[sr_marks++]=(u16)a;}
    sr_missing[a]=(u8)missing;
}
/* A saved SR word written by the kernel, and one copied by it. */
static void w16sr(u32 a,u32 word,u32 missing){w16(a,word);sr_mark(a,missing);}
static void copy16sr(u32 to,u32 from){w16(to,r16(from));sr_mark(to,sr_missing[(from+1)&0xffff]);}

/* ---- arithmetic helpers the lifter leaves external ---- */
u32 f_abcd(u32 d,u32 s,int *x){return punisher_abcd(d,s,x);}
u32 f_sbcd(u32 d,u32 s,int *x){return punisher_sbcd(d,s,x);}
u32 f_roxl(u32 v,int n,int width,int *x)
{
    u32 b,mask;int right=width<0;if(right)width=-width;
    mask=width==32?~0u:(1u<<width)-1;v&=mask;
    while(n-->0){if(right){b=v&1;v=(v>>1)|((u32)(*x!=0)<<(width-1));}
      else{b=v>>(width-1);v=((v<<1)|(u32)(*x!=0))&mask;}*x=(int)b;}
    return v;
}
u32 f_divu(u32 n,u32 d,int *ov){d&=0xffff;if(!d)fail("divide by zero",0);{u32 q=n/d;if(q>0xffff){*ov=1;return n;}return ((n%d)<<16)|q;}}
u32 f_divs(u32 n,u32 d,int *ov){int dv=(s16)d;if(!dv)fail("divide by zero",0);{long long nn=(int)n,q=nn/dv;if(q>32767||q<-32768){*ov=1;return n;}return ((u32)((nn%dv)&0xffff)<<16)|(u32)(q&0xffff);}}

/* ---- golden ---- */
static FILE *golden;static u32 g_irq,g_regs[16];static u8 gold[0x40000];static int g_valid;
static unsigned max_irqs=~0u,log_from=~0u,poke_irq=~0u,poke_at,poke_value;static unsigned long long watchdog=4000000ull;
static struct{u32 lo,hi;}masks[32];static unsigned mask_count;
static u32 be32p(const u8 *p){return (u32)p[0]<<24|(u32)p[1]<<16|(u32)p[2]<<8|p[3];}
static void golden_next(void)
{
    u8 h[76];u32 runs,i;
    g_valid=0;irq_pc=~0u;
    if(fread(h,1,76,golden)!=76)return;
    if(memcmp(h,"VBLK",4))fail("bad golden record",0);
    g_irq=be32p(h+4);for(i=0;i<16;i++)g_regs[i]=be32p(h+8+i*4);
    runs=be32p(h+72);
    for(i=0;i<runs;i++){
        u8 r[4];u32 first,words;
        if(fread(r,1,4,golden)!=4)fail("truncated golden",0);
        first=(u32)r[0]<<8|r[1];words=(u32)r[2]<<8|r[3];
        if((first+words)*4>sizeof gold||fread(gold+first*4,4,words,golden)!=words)fail("truncated golden",0);
    }
    g_valid=1;irq_pc=g_regs[0];
}
static int masked(u32 a){unsigned i;for(i=0;i<mask_count;i++)if(a>=masks[i].lo&&a<=masks[i].hi)return 1;return 0;}
/* Returns the number of differing bytes; keeps the report of the closest
 * rejected candidate for the watchdog. */
static unsigned io_rejects,near_diff=99;static Cpu near_cpu;static unsigned long long near_at;static char best_report[4096];static unsigned best_bad=~0u;
static unsigned compare(void)
{
    unsigned i,bad=0,shown=0;char text[4096];size_t used=0;
    /* CCR bits no boundary carried: take MAME's. */
    for(i=0;i<sr_marks;i++){u32 a=sr_marked[i];u8 m=sr_missing[a];RAMB[a]=(u8)((RAMB[a]&~m)|(gold[a]&m));}
    if(!mask_count&&!memcmp(RAMB,gold,0x10000)&&!memcmp(GFX,gold+0x10000,0x30000))return 0;
    for(i=0;i<0x40000;i++){
        u8 host=i<0x10000?RAMB[i]:GFX[i-0x10000];u32 address=i<0x10000?0xff0000u+i:0x900000u+i-0x10000;
        if(host==gold[i]||masked(address))continue;
        if(shown<40){used+=(size_t)sprintf(text+used,"  %06x host %02x mame %02x\n",address,host,gold[i]);shown++;}
        bad++;
    }
    if(bad&&bad<best_bad){best_bad=bad;sprintf(best_report,"closest candidate: %u differing bytes, %llu instructions after the previous IRQ\n%s",bad,icount-irq_icount,text);}
    return bad;
}
/* ---- I/O replay ---- */
typedef struct{u32 offset,data,mask;}IoEntry;
static IoEntry *io_log;static size_t io_count,io_at;   /* offset 0xffffffff marks an IRQ */
static void io_load(const char *path)
{
    FILE *f=fopen(path,"r");char line[128];size_t cap=1<<20;
    if(!f)fail("cannot open io log",0);
    io_log=malloc(cap*sizeof *io_log);
    while(fgets(line,sizeof line,f)){
        if(io_count==cap){cap*=2;io_log=realloc(io_log,cap*sizeof *io_log);}
        if(line[0]=='V'){io_log[io_count++].offset=~0u;continue;}
        if(sscanf(line,"%x %x %x",&io_log[io_count].offset,&io_log[io_count].data,&io_log[io_count].mask)==3)io_count++;
    }
    fclose(f);
}
static u32 io_word(u32 a)
{
    IoEntry *e;u32 model=punisher_board_read16(&board,a);
    if(free_run)return model;
    if(io_at>=io_count)fail("I/O log exhausted at",a);
    e=&io_log[io_at];
    if(e->offset==~0u)fail("host reads I/O where MAME took the IRQ first, address",a);
    if((e->offset&~1u)!=(a&~1u)){
        if(io_warnings<20)fprintf(stderr,"I/O order: host reads %06x, MAME read %06x (irq %u, pc %06x)\n",a,e->offset,irqs_taken,trace[(trace_at-1)%TRACE]);
        io_warnings++;fail("I/O read order differs at",a);
    }
    /* MAME holds the EEPROM output low while a write is being programmed; the
     * model is ready at once. Those polls (not data reads) are counted apart. */
    if(model_io&&(a&~1u)==0xf1c006u&&model==1&&e->data==0&&board.eeprom.phase!=1)eeprom_busy_polls++;
    else if(model_io&&(a&~1u)!=0x800000u&&(a&~1u)!=0x800018u&&((model^e->data)&e->mask&0xffff)){   /* inputs are the stimulus */
        fprintf(stderr,"board model: %06x reads %04x, MAME read %04x (mask %04x, irq %u, pc %06x)\n",a,model,e->data,e->mask,irqs_taken,trace[(trace_at-1)%TRACE]);
        if(++model_bad>=10)fail("board model differs from MAME at",a);
    }
    io_at++;return e->data;
}
/* --io-sites: every instruction that touched board I/O, with the range it touched. */
static void io_site(char kind,u32 a)
{
    unsigned i;u32 pc=trace[(trace_at-1)%TRACE];
    if(!io_sites)return;
    for(i=0;i<site_count;i++)if(site[i].pc==pc&&site[i].kind==kind){if(a<site[i].lo)site[i].lo=a;if(a>site[i].hi)site[i].hi=a;site[i].n++;return;}
    if(site_count<512){site[site_count].pc=pc;site[site_count].kind=kind;site[site_count].lo=site[site_count].hi=a;site[site_count++].n=1;}
}
u32 IOR8(u32 a){u32 w=io_word(a);io_site('r',a);return (a&1)?w&0xff:(w>>8)&0xff;}
u32 IOR16(u32 a){io_site('R',a);return io_word(a)&0xffff;}
u32 IOR32(u32 a){u32 h=io_word(a);io_site('L',a);return h<<16|(io_word(a+2)&0xffff);}
/* --sound-log FILE: every write to the sound CPU's shared RAM (interrupt, address, value). */
static FILE *sound_log;static void sound_write(u32 a,u32 v);static FILE *ram_out;static unsigned ram_every=250,dip_c=0xff,demo_sound,gfx_at;static const char *gfx_out;
void IOW8(u32 a,u32 v){io_site('w',a);sound_write(a,v&0xffu);punisher_board_write(&board,a,v,1);}
/* --picture-dir DIR --picture-graphics GFX [--picture-snap N]: see picture.c. */
int picture_begin(const char *graphics,const char *folder,unsigned snap);
void picture_palette(const u8 *video_ram,unsigned base,unsigned control);
void picture_frame(unsigned irq,const u8 *video_ram,const uint16_t *regs);
static const char *picture_dir,*picture_graphics;static unsigned picture_snap=100;
/* --video-model [--video-pack PGFZ --video-slots N] [--video-every N] [--video-tiles N]: see video_model.c. */
int picture_model(const char *pack,unsigned slots,unsigned compare_every,unsigned tiles);void video_model_end(void);
static int video_model;static const char *video_pack;static unsigned video_slots=64,video_every=1,video_tiles;
static void palette_base(u32 a,u32 v){if((a&0xffffffu)==0x80010au&&picture_graphics)picture_palette(GFX,v&0xffffu,board.registers[0x4c/2]);}
void IOW16(u32 a,u32 v){io_site('W',a);sound_write(a,v&0xffffu);punisher_board_write(&board,a,v,2);palette_base(a,v);}
void IOW32(u32 a,u32 v){io_site('M',a);punisher_board_write(&board,a,v>>16,2);punisher_board_write(&board,a+2,v,2);palette_base(a,v>>16);palette_base(a+2,v);}

/* --gfx-use FILE: which 64-byte blocks of the 4 MiB graphics set the video
 * state refers to at each interrupt, with the first interrupt that used each
 * (formats as in saturn/cpsdash_objects.c and cpsdash_scroll.c). Every object
 * of the table and the whole map of each enabled scroll layer are counted,
 * visible or not. kind: 1 objects, 2 scroll1, 4 scroll2, 8 scroll3. */
static const char *gfx_use_path;static u32 gfx_first[65536];static u8 gfx_kind[65536];
/* --gfx-trace FILE: per interrupt, a 16-bit count and that many 16-bit numbers
 * (little endian) of the 2 KiB graphics blocks the video state refers to. */
static FILE *gfx_trace;static u8 gfx_frame[2048];
/* --video-check GRAPHICS [--video-rows FILE] [--video-trace FILE]: see video_check.c. */
int video_check_begin(const char *graphics,const char *rows,const char *trace);
void video_check_frame(unsigned irq,const u8 *video_ram,const uint16_t *regs);void video_check_end(void);
static const char *video_graphics,*video_rows,*video_trace;
static u32 gw(u32 offset){return (u32)GFX[offset]<<8|GFX[offset+1];}
static void gfx_mark(u32 byte_offset,u32 bytes,u8 kind)
{
    u32 b;
    for(b=(byte_offset&0x3fffffu)/64;bytes;b=(b+1)&0xffff,bytes-=64){gfx_frame[b>>5]=1;if(!gfx_kind[b])gfx_first[b]=irqs_taken;gfx_kind[b]|=kind;}
}
static void gfx_use(void)
{
    static const unsigned masks[3]={4,2,32};
    const uint16_t *r=board.registers;u32 at=(((u32)r[0]<<8)&~0x7ffu)&0x3ffffu,entry,layer,control=r[32+0x12/2];
    for(entry=0;entry<0x800&&at+entry+8<=0x30000;entry+=8){
        u32 attr=gw(at+entry+6),code=gw(at+entry+4),w,h,row,col;
        if((attr&0xff00)==0xff00)break;
        w=((attr>>8)&15)+1;h=((attr>>12)&15)+1;
        for(row=0;row<h;row++)for(col=0;col<w;col++)gfx_mark((((code&~15u)+((code+col)&15u)+row*16u)&32767u)*128u,128,1);
    }
    for(layer=0;layer<3;layer++){
        u32 base=(((u32)r[1+layer]<<8)&~0x3fffu)&0x3ffffu,i;
        if(!(control&masks[layer])||(layer&&!(r[0x22/2]&(1u<<(layer+1))))||base>0x30000-0x4000)continue;
        for(i=0;i<4096;i++){
            u32 code=gw(base+i*4);
            if(layer==0)gfx_mark(code*64u,64,2);else if(layer==1)gfx_mark(code*128u,128,4);else gfx_mark((code&0x3fff)*512u,512,8);
        }
    }
    if(gfx_trace){
        uint16_t n=0,i;
        for(i=0;i<2048;i++)n+=gfx_frame[i];
        fwrite(&n,2,1,gfx_trace);
        for(i=0;i<2048;i++)if(gfx_frame[i]){fwrite(&i,2,1,gfx_trace);gfx_frame[i]=0;}
    }
}
static void gfx_use_write(void)
{
    FILE *f;unsigned i;
    if(!gfx_use_path)return;
    f=fopen(gfx_use_path,"w");if(!f)return;
    for(i=0;i<65536;i++)if(gfx_kind[i])fprintf(f,"%x %u %u\n",i,gfx_kind[i],gfx_first[i]);
    fclose(f);
}
/* ---- IRQ ---- */
/* MAME gives the interrupted PC and registers but not the cycle. A loop can
 * pass the same PC with the same registers many times, so a candidate is
 * accepted only when the I/O log is at the IRQ mark and memory equals
 * MAME's. A wrong translation therefore shows as "no IRQ matched". */
static void take_irq(u32 pc)
{
    int user=!(SR&0x2000);u32 old=SR,old_a7=cpu.a[7],frame;Cpu saved=cpu;u8 under[6];
    if(io_at>=io_count||io_log[io_at].offset!=~0u){io_rejects++;return;}
    frame=(user?ssp:cpu.a[7])-6;memcpy(under,RAMB+(frame&0xffff),6);
    w16(frame,(SR&0xff00)|ccr());w32(frame+2,pc);
    /* The CCR byte of the frame is not compared: lifted code keeps flags in C
     * locals between boundaries. MAME's value is adopted so the stack residue
     * stays equal; the flags themselves are restored from the host copy. */
    RAMB[(frame+1)&0xffff]=gold[(frame+1)&0xffff];
    candidates++;
    /* PUNISHER_GOLD_POKE=irq:addr:hexbytes[,...]: the writes tools/mame/golden_poke.lua made in MAME on entry to these
     * interrupts, made here at the same point; taken back if this is not the place. */
    {
        static const char *all_;static int asked_;u16 at_[64];u8 was_[64];unsigned n_=0,bad_;const char *p_;
        if(!asked_){asked_=1;all_=getenv("PUNISHER_GOLD_POKE");}
        for(p_=all_;p_&&*p_;){unsigned q=0,ad=0,b;int used=0;
            if(sscanf(p_,"%u:%x:%n",&q,&ad,&used)>=2&&used&&q==irqs_taken){const char *h=p_+used;while(n_<64u&&sscanf(h,"%2x",&b)==1&&h[0]!=','&&h[1]!=','){at_[n_]=(u16)ad;was_[n_++]=RAMB[ad&0xffffu];RAMB[ad++&0xffffu]=(u8)b;h+=2;if(!*h||*h==',')break;}}
            p_=strchr(p_,',');if(p_)p_++;}
        bad_=compare();
        if(bad_){while(n_){n_--;RAMB[at_[n_]]=was_[n_];}memcpy(RAMB+(frame&0xffff),under,6);return;}
    }
    io_at++;best_bad=~0u;
    if(gfx_use_path||gfx_trace)gfx_use();
    if(picture_graphics){static int begun;if(!begun){begun=1;if(picture_begin(picture_graphics,picture_dir,picture_snap)||(video_model&&picture_model(video_pack,video_slots,video_every,video_tiles)))fail("cannot set up --picture-graphics",0);}picture_frame(irqs_taken,GFX,board.registers);}
    if(video_graphics){static int begun;if(!begun){begun=1;if(video_check_begin(video_graphics,video_rows,video_trace))fail("cannot read graphics for --video-check",0);}video_check_frame(irqs_taken,GFX,board.registers);}
    while(sr_marks)sr_missing[sr_marked[--sr_marks]]=0;    /* adopted above; equal from now on */
    if(user)usp=cpu.a[7];
    cpu.a[7]=frame;
    if(irqs_taken>=log_from)fprintf(stderr,"irq %u pc %06x +%llu insns slot %d | before 5b56=%02x 5b4f=%02x 5b20=%02x 5b48=%02x",irqs_taken,pc,icount-irq_icount,cur_slot,RAMB[0x5b56],RAMB[0x5b4f],RAMB[0x5b20],RAMB[0x5b48]);
    SR=0x2200;in_irq=1;f_aa6();in_irq=0;
    if(irqs_taken>=log_from)fprintf(stderr," | after 5b56=%02x 5b4f=%02x 5008=%02x\n",RAMB[0x5b56],RAMB[0x5b4f],RAMB[0x5008]);
    cpu.a[7]+=6;SR=old;
    if(user){ssp=cpu.a[7];cpu.a[7]=usp;}
    if(cpu.a[7]!=old_a7)fail("IRQ handler moved the stack",cpu.a[7]);
    cpu.ccz=saved.ccz;cpu.ccn=saved.ccn;cpu.ccc=saved.ccc;cpu.ccv=saved.ccv;cpu.ccx=saved.ccx;
    if(gfx_out&&irqs_taken==gfx_at){FILE *g=fopen(gfx_out,"wb");unsigned r;if(g){fwrite(GFX,1,0x30000,g);for(r=0;r<64;r++){fputc(board.registers[r]>>8,g);fputc(board.registers[r]&255,g);}fclose(g);}}   /* --gfx-out FILE --gfx-at IRQ: graphics memory and the 64 video registers at that interrupt */
    if(ram_out&&irqs_taken%ram_every==0)fwrite(RAMB,1,sizeof RAMB,ram_out);   /* --ram-out: work RAM every --ram-every interrupts */
    if(load_file){u32 n_=(u32)(icount-irq_icount);fwrite(&n_,4,1,load_file);}if(profile_heavy){if(icount-irq_icount>=profile_heavy){unsigned k_;for(k_=0;k_<frame_n;k_++)profile[frame_at[k_]]++;}frame_n=0;}irqs_taken++;irq_icount=icount;
    if(irqs_taken==poke_irq){fprintf(stderr,"self-test: poking %06x=%02x after irq %u\n",0xff0000u+poke_at,poke_value,irqs_taken-1);RAMB[poke_at]=(u8)poke_value;}
    golden_next();
    if(!g_valid||irqs_taken>=max_irqs){gfx_use_write();video_check_end();if(video_model)video_model_end();summary("pass");exit(0);}
}
static unsigned start_jump;    /* PUNISHER_START_JUMP=hex: with PUNISHER_START_AREA, the stage script goes on from that address instead of its table entry */
static unsigned stage_began,poll_state=0xffffu;
void host_note(u32 a){static u32 last;static unsigned n;if(a!=last&&n<400){last=a;n++;fprintf(stderr,"note %x irq %u a7 %x a6 %x\n",a,irqs_taken,R->a[7],R->a[6]);}}
static void host_env(void){static int done;const char *e;if(done)return;done=1;if((e=getenv("PUNISHER_START_STAGE")))start_stage=(unsigned)atoi(e)+1u;if((e=getenv("PUNISHER_START_AREA")))start_area=(unsigned)atoi(e);if((e=getenv("PUNISHER_POLL_STATE")))poll_state=(unsigned)strtoul(e,0,16);if((e=getenv("PUNISHER_START_JUMP")))start_jump=(unsigned)atoi(e);}
void host_stage_hook(void){host_env();if(getenv("PUNISHER_HOOK_SAY"))fprintf(stderr,"stage hook %u %u irq %u was %u\n",start_stage,start_area,irqs_taken,RAMB[0x5bb9]);if(start_stage&&RAMB[0x5b40]){RAMB[0x5bb9]=(u8)(start_stage-1);stage_began=irqs_taken;}}
/* Where the script of each stage changes area (addq.b #1,FF5F96), from its fade out when it has the usual one. */
#include "../../saturn/punisher_area_data.h"
static const u32 area_entry[6][4]={{0xe5a2,0xe83c},{0xebfa,0xed56},{0xf0e0,0xf2f6},{0xf406,0xf5fa,0xf68e},{0xf966,0xfb2e,0xfcc4},{0xffe0,0x1018e,0x10368,0x1044e}};
static int area_armed,area_slide;
void host_area_hook(void){}
u32 host_area_sp;
#define SRD32(a) (((u32)RAMB[(a)&0xffffu]<<24)|((u32)RAMB[((a)+1u)&0xffffu]<<16)|((u32)RAMB[((a)+2u)&0xffffu]<<8)|RAMB[((a)+3u)&0xffffu])
static unsigned k_irqs;
/* an area that must make its scenery before it is left: how many frames it runs */
static unsigned area_settle(unsigned stage,unsigned area){unsigned k;for(k=0;k<sizeof punisher_area_settle/sizeof punisher_area_settle[0];k++)if(punisher_area_settle[k][0]==stage&&punisher_area_settle[k][1]==area)return getenv("PUNISHER_SETTLE")?(unsigned)atoi(getenv("PUNISHER_SETTLE")):punisher_area_settle[k][2];return 0;}
static void host_area_poll(void)
{
    unsigned v=((unsigned)RAMB[0x5ace]<<8)|RAMB[0x5acf];host_env();
    if(getenv("PUNISHER_HOOK_SAY")){static unsigned prev=~0u,pa=~0u;if(v!=prev||pa!=RAMB[0x5f96]){prev=v;pa=RAMB[0x5f96];fprintf(stderr,"state %x irq %u area %u phase %u fa0 %u b3d %u\n",v,k_irqs,RAMB[0x5f96],RAMB[0x6012],RAMB[0x5fa0],RAMB[0x5b3d]);}}
    /* PUNISHER_DUMP=irq:addr:len[,...]: work RAM in hexadecimal at that interrupt. */
    {const char*dn=getenv("PUNISHER_DUMP");while(dn&&*dn){unsigned q=0,ad=0,ln=0,i;if(sscanf(dn,"%u:%x:%x",&q,&ad,&ln)==3&&q==k_irqs){fprintf(stderr,"dump %u %x ",q,ad);for(i=0;i<ln;i++)fprintf(stderr,"%02x%s",RAMB[(ad+i)&0xffffu],(i&1)?" ":"");fprintf(stderr,"\n");}dn=strchr(dn,',');if(dn)dn++;}}
    /* PUNISHER_POKE=irq:addr:hexbytes[,...]: write work RAM at that interrupt (experiments). */
    {const char*dn=getenv("PUNISHER_POKE");while(dn&&*dn){unsigned q=0,ad=0;int used=0;if(sscanf(dn,"%u:%x:%n",&q,&ad,&used)>=2&&used&&q==k_irqs){const char*h=dn+used;unsigned b;while(sscanf(h,"%2x",&b)==1&&h[0]!=','&&h[1]!=','){RAMB[ad++&0xffffu]=(u8)b;h+=2;}}dn=strchr(dn,',');if(dn)dn++;}}
    /* PUNISHER_WAVE_OUT=F: the wave manager (FF7656) and the director (FF7716) as each area ends in a real game. */
    {static unsigned was=~0u;static FILE*wf;const char*wn=getenv("PUNISHER_WAVE_OUT");
     if(wn&&v==0xcu&&was!=0xcu&&RAMB[0x5b40]){unsigned i;if(!wf)wf=fopen(wn,"w");
      if(wf){fprintf(wf,"%u %u %u %u ",RAMB[0x5bb9],RAMB[0x5f96],RAMB[0x6012],k_irqs);for(i=0;i<0x180u;i++)fprintf(wf,"%02x",RAMB[0x7656u+i]);fprintf(wf," ");for(i=0;i<0x200u;i++)fprintf(wf,"%02x",RAMB[0x7340u+i]);fprintf(wf," ");for(i=0;i<12u;i++)fprintf(wf,"%02x",RAMB[0x8e88u+i]);for(i=0;i<12u;i++)fprintf(wf,"%02x",RAMB[0x8f88u+i]);fprintf(wf,"\n");fflush(wf);}}
     /* and how camera and players are left when the change of area is over (state C back to 8) */
     if(wn&&v==8u&&was==0xcu&&RAMB[0x5b40]){unsigned i;if(!wf)wf=fopen(wn,"w");
      if(wf){fprintf(wf,"E %u %u %u %u ",RAMB[0x5bb9],RAMB[0x5f96],RAMB[0x6012],k_irqs);for(i=0;i<0x200u;i++)fprintf(wf,"%02x",RAMB[0x7340u+i]);fprintf(wf," ");for(i=0;i<12u;i++)fprintf(wf,"%02x",RAMB[0x8e88u+i]);fprintf(wf,"%02x",RAMB[0x8e87u]);fprintf(wf,"\n");fflush(wf);}}
     was=v;}
    if(!start_area||!RAMB[0x5b40]||RAMB[0x5bb9]!=start_stage-1u)return;
    /* The game's own way on: the stage director (object FF7716, routines 9b6c8.. by stage, step in FF771E) sets
     * state C "area done" (7d90) from one step per area; state C starts the piece of the stage script for the phase
     * (e3b2, table e372) once the players stand still, the script signals FF5F98 and the director goes on; it ends
     * back in state 8. A start at an area puts the director on that step, so that director and script agree. */
    /* The script waits for the players to walk to the way out (1077a: FF5FF6; 107b6: FF5FFA; against FF5FA0). */
    /* (forced where the script asks, by host_area_force) */
    {static unsigned since;
     /* before play (state 4) the wave manager must not bring the first enemies of the stage: they would stay behind */
     if(v==4u&&RAMB[0x765eu]==0&&RAMB[0x765fu]==2)RAMB[0x765fu]=4;
     if(v!=8u){since=k_irqs;return;}
     if(RAMB[0x5f96]>=start_area){start_area=0;return;}
     if(k_irqs-since>=start_jump+area_settle(start_stage-1u,RAMB[0x5f96])){{unsigned i,ar=RAMB[0x5f96]&3u;if(!getenv("PUNISHER_NO_WAVE")){for(i=0;i<32u;i++)RAMB[0x7656u+i]=punisher_area_wave[start_stage-1u][ar][i];for(i=0;i<6u;i++)RAMB[0x73b4u+i]=punisher_area_wave[start_stage-1u][ar][32u+i];}/* a change without fade keeps the camera of the end of the area: put it and the players there */
      {unsigned k,p;area_slide=0;for(k=0;k<sizeof punisher_area_slide/sizeof punisher_area_slide[0];k++)if(punisher_area_slide[k][0]==start_stage-1u&&punisher_area_slide[k][1]==ar&&!getenv("PUNISHER_NO_SLIDE")){
        area_slide=!punisher_area_place[k][3];for(i=0;i<512u;i++)RAMB[0x7340u+i]=punisher_area_camera[k][i];
        /* as 106ca: both scroll objects start again, so that they draw their whole maps at the new place */
        if(!getenv("PUNISHER_NO_REDRAW"))for(i=0;i<2u;i++){RAMB[0x735eu+i]=0;RAMB[0x741eu+i]=0;}
        for(p=0;p<2u;p++)if(RAMB[0x8e68u+p*0x100u]&&!getenv("PUNISHER_NO_PLACE")){u8*o=&RAMB[0x8e88u+p*0x100u];unsigned x=punisher_area_place[k][0]-p*0x30u,y=punisher_area_place[k][1];
          o[0]=(u8)(x>>8);o[1]=(u8)x;o[2]=o[3]=0;o[4]=(u8)(punisher_area_place[k][4]>>8);o[5]=(u8)punisher_area_place[k][4];o[6]=o[7]=0;o[8]=(u8)(y>>8);o[9]=(u8)y;o[10]=o[11]=0;o[-1]=(u8)punisher_area_place[k][2];}break;}
       if(k==sizeof punisher_area_slide/sizeof punisher_area_slide[0]&&!getenv("PUNISHER_NO_FROM")){const unsigned short*f=punisher_area_from[start_stage-1u][ar];   /* a change with fade: the players where the area ends, the walk out of it is short */
        if(f[0]&&!getenv("PUNISHER_NO_CAM0")){for(i=0;i<512u;i++)RAMB[0x7340u+i]=punisher_area_cam0[punisher_area_cam0_at[start_stage-1u][ar]][i];for(i=0;i<2u;i++){RAMB[0x735eu+i]=0;RAMB[0x741eu+i]=0;}}
        for(p=0;p<2u;p++)if(RAMB[0x8e68u+p*0x100u]&&f[0]){u8*o=&RAMB[0x8e88u+p*0x100u];unsigned x=f[0]-p*0x30u;o[0]=(u8)(x>>8);o[1]=(u8)x;o[2]=o[3]=0;o[4]=(u8)(f[2]>>8);o[5]=(u8)f[2];o[6]=o[7]=0;o[8]=(u8)(f[1]>>8);o[9]=(u8)f[1];o[10]=o[11]=0;}}}
      /* not the last one: the wave manager stays still (step 4 does nothing), or it would bring enemies along */if(ar+1u<start_area&&!area_settle(start_stage-1u,ar+1u))RAMB[0x765fu]=4;RAMB[0x771e]=0;RAMB[0x771f]=punisher_area_step[start_stage-1u][ar];RAMB[0x7718]=0;}since=k_irqs;fprintf(stderr,"area request at irq %u area %u\n",k_irqs,RAMB[0x5f96]);}}
}
/* 7da2: state C starts the script only with the players standing (801a); a start at an area does not wait for that. */
/* the waits for the players (10790, 107ae, 107cc): not in a change without fade, where the script walks them in */
int host_area_force(void);int host_area_arrived(void){return host_area_force()&&!area_slide;}
int host_area_hurry(void){return host_area_force()&&!getenv("PUNISHER_NO_HURRY")&&RAMB[0x5acf]==0xc&&RAMB[0x5f96]+1u<start_area;   /* not in the change that enters the area asked for: its scenes are set up at their own pace */}
int host_area_force(void){host_env();return start_area&&RAMB[0x5b40]&&RAMB[0x5bb9]==start_stage-1u&&!getenv("PUNISHER_NO_FORCE");}
u32 host_area_jump(u32 sp)
{
    return 0;
    u32 t=0,ret=SRD32(sp),k;unsigned stage=RAMB[0x5bb9];host_env();
    /* The wait may come from a helper of the scripts (106ca..): the script's own return address is a little further up. */
    if(getenv("PUNISHER_HOOK_SAY")&&RAMB[0x5b40]&&irqs_taken>3300){static u32 seen[64];static unsigned n;unsigned i;for(i=0;i<n&&seen[i]!=ret;i++){}if(i==n&&n<64){seen[n++]=ret;fprintf(stderr,"a06 from %x irq %u stack %x %x %x %x\n",ret,irqs_taken,SRD32(sp+4),SRD32(sp+6),SRD32(sp+8),SRD32(sp+10));}}
    host_area_sp=sp+4u;
    if((ret>=0x10480u&&ret<0x10c00u)||(ret>=0xd000u&&ret<0xe438u))for(k=4;k<=40u;k+=2u){u32 v=SRD32(sp+k);if(v>=0xe438u&&v<0x10480u&&(v&0xfffu)){ret=v;host_area_sp=sp+k+4u;break;}}
    if(start_jump&&start_area&&ret>=0xe438u&&ret<0x10480u&&RAMB[0x5b40]&&stage==start_stage-1u&&stage<6u&&start_area<=4u&&(start_jump==1u||area_entry[stage][start_area-1u])){
        if(irqs_taken-stage_began<start_jump)return 0;      /* PUNISHER_START_JUMP=N: at the Nth wait of the script */
        RAMB[0x5f96]=RAMB[0x6012]=(u8)(start_area-1u);t=area_entry[stage][start_area-1u];start_area=0;
        fprintf(stderr,"area jump to %x from %x at irq %u\n",t,ret,irqs_taken);
    }
    return t;
}
void irq_check(u32 a)
{
    unsigned i;
    trace[trace_at++%TRACE]=a;icount++;if(a<sizeof covered){covered[a]=1;if(profile_path&&irqs_taken>=profile_from){if(profile_heavy){if(frame_n<FRAME_MAX)frame_at[frame_n++]=a>>1;}else profile[a>>1]++;}}
    if(free_run){if(icount-irq_icount>watchdog)fail("free run: no interrupt point reached; last instruction",a);return;}
    if(icount-irq_icount>watchdog){
        fprintf(stderr,"NO IRQ MATCHED: MAME irq %u at pc %06x; %u candidates rejected\n%s",g_irq,irq_pc,candidates,best_bad==~0u?"no candidate had the same PC and registers\n":best_report);
        fprintf(stderr,"  rejected because MAME read more I/O first: %u (next logged read %06x)\n",io_rejects,io_at<io_count?io_log[io_at].offset:0);
        if(near_diff<99){fprintf(stderr,"  nearest PC match (%u registers differ, %llu instructions after the IRQ)\n  host d:",near_diff,near_at);for(i=0;i<8;i++)fprintf(stderr," %08x",near_cpu.d[i]);fprintf(stderr,"\n  host a:");for(i=0;i<7;i++)fprintf(stderr," %08x",near_cpu.a[i]);fprintf(stderr,"\n");}
        fprintf(stderr,"  mame d:");for(i=0;i<8;i++)fprintf(stderr," %08x",g_regs[1+i]);
        fprintf(stderr,"\n  mame a:");for(i=0;i<7;i++)fprintf(stderr," %08x",g_regs[9+i]);fprintf(stderr,"\n");
        fail("no IRQ matched; MAME expected it at pc",irq_pc);
    }
    if(a!=irq_pc||in_irq||(SR&0x700)>=0x200)return;
    {unsigned diff=0;
    for(i=0;i<8;i++)diff+=cpu.d[i]!=g_regs[1+i];
    for(i=0;i<7;i++)diff+=cpu.a[i]!=g_regs[9+i];
    if(diff){if(diff<near_diff){near_diff=diff;near_cpu=cpu;near_at=icount-irq_icount;}return;}}
    near_diff=99;take_irq(a);
}
/* ---- native task kernel (shared source) ---- */
static void *kernel_fiber,*fiber[16];
static void k_task_main(int slot);
static void CALLBACK task_main(void *p){k_task_main((int)(INT_PTR)p);}
static void co_create(int slot)
{
    fiber[slot]=CreateFiber(1<<20,task_main,(void *)(INT_PTR)slot);
    if(!fiber[slot])fail("CreateFiber",0);
}
/* Free run: one interrupt each time the scanner has gone through the 16 slots
 * (a task that yields runs on every pass, so there is no pass without work),
 * delivered where the original opens interrupts between tasks. */
static int free_pending;static FILE *hash_out;
/* --free-pad FILE: pad schedule for the free run. Lines "first last players
 * system": interrupts first..last, hexadecimal bits pressed in the players
 * word (800000) and in the system word (800018). */
static struct{unsigned first,last,players,system;}free_pad[256];static unsigned free_pads;
static void free_pad_load(const char *path)
{
    FILE *f=fopen(path,"r");char line[128];
    if(!f)fail("cannot open pad schedule",0);
    while(free_pads<256&&fgets(line,sizeof line,f))
        if(sscanf(line,"%u %u %x %x",&free_pad[free_pads].first,&free_pad[free_pads].last,&free_pad[free_pads].players,&free_pad[free_pads].system)==4)free_pads++;
    fclose(f);
}
static void free_hook(void);
static void k_irq(u32 pc);
#define K(pc) irq_check(pc)
#define K_FAIL(text,value) fail(text,value)
#define K_W16SR(a,word) w16sr(a,word,ccr_missing())
#define K_COPY16SR(to,from) copy16sr(to,from)
#define K_CO_CREATE(slot) co_create(slot)
#define K_CO_ENTER(slot) (phase="task",slot_entries[slot]++,slot_began=icount,SwitchToFiber(fiber[slot]),slot_instructions[slot]+=icount-slot_began,slot_snapshot(),phase="kernel")
#define K_CO_LEAVE() SwitchToFiber(kernel_fiber)
#define K_CO_DELETE(slot) (DeleteFiber(fiber[slot]),fiber[slot]=0)
#define K_COLD(slot,pc) (cold_resumes++,fprintf(stderr,"cold resume: slot %d pc %06x (irq %u)\n",slot,pc,irqs_taken))
#define K_TOP_RETURN() (top_returns++)
#define K_KERNEL_BEGIN() do{if(kernel_fiber)fail("kernel entered twice",0);kernel_fiber=GetCurrentFiber();phase="kernel";}while(0)
/* --free-windows N: instead, one interrupt every N interrupt windows (16 per
 * pass), so that it arrives in the middle of a pass and after several
 * passes, as on the paced Saturn build and on the board. */
static unsigned free_windows,free_window_count,free_fuzz,free_fuzz_players=1;
#define K_PASS(ran) do{if(free_run&&!free_windows)free_pending=1;}while(0)
#define K_WINDOW(pc) do{if(free_windows&&++free_window_count>=free_windows){free_window_count=0;free_pending=1;}if(free_pending){free_pending=0;k_irq(pc);}}while(0)
#define K_STOP(next) do{if(free_run)k_irq(next);else{unsigned before=irqs_taken;while(irqs_taken==before)irq_check(next);}}while(0)
#define K_IRQ_HOOK() free_hook()
#include "punisher_kernel_body.h"
static void sound_write(u32 a,u32 v){if(sound_log&&(a&0xffffffu)>=0xf18000u&&(a&0xffffffu)<0xf1a000u)fprintf(sound_log,"%u %06x %x\n",irqs_taken,a&0xffffffu,v);}
static void free_hook(void)
{
    u32 h=2166136261u;unsigned i;
    host_area_poll();
    for(i=0;i<0x10000;i+=4)h=(h^be32p(RAMB+i))*16777619u;
    for(i=0;i<0x30000;i+=4)h=(h^be32p(GFX+i))*16777619u;
    if(hash_out)fprintf(hash_out,"%u %08x\n",k_irqs,h);
    {   /* PUNISHER_GOLD_POKE in the free run: the writes are made after the hash of that interrupt (boot_main.c does the same with PUNISHER_POKE_TEST) */
        static const char *all_;static int asked_;const char *p_;
        if(!asked_){asked_=1;all_=getenv("PUNISHER_GOLD_POKE");}
        for(p_=all_;p_&&*p_;){unsigned q=0,ad=0,b;int used=0;
            if(sscanf(p_,"%u:%x:%n",&q,&ad,&used)>=2&&used&&q==k_irqs){const char *h_=p_+used;while(h_[0]&&h_[0]!=','&&sscanf(h_,"%2x",&b)==1){RAMB[ad++&0xffffu]=(u8)b;h_+=2;}}
            p_=strchr(p_,',');if(p_)p_++;}
    }
    if(free_fuzz){   /* --free-fuzz SEED[,2]: seeded random pad (one or two players), a coin and Start every 300 interrupts */
        static u32 seed;static unsigned hold[2],word[2];unsigned players=0,system=0,p,at=k_irqs%300u;
        static const u8 ways[13]={0,0,1,1,1,2,2,4,8,5,9,6,10},times[10]={1,1,2,3,4,6,8,12,20,30};
        /* PUNISHER_FUZZ_STYLE, the sum of: 1 hands off outside the levels (scenes seen whole, as a person sees them); 2 Start only every
         * 6000 interrupts once the game has begun (CONTINUE runs out, game over); 4 hands off 900 of every 2700 interrupts (dialogues inside
         * the levels). Without it every scene is skipped and every CONTINUE accepted. */
        static int style=-1;if(style<0)style=getenv("PUNISHER_FUZZ_STYLE")?atoi(getenv("PUNISHER_FUZZ_STYLE")):0;
        if((style&2)&&k_irqs>=900u)at=k_irqs%6000u;
        if(!seed)seed=free_fuzz*2654435761u|1u;
        for(p=0;p<free_fuzz_players;p++){
            if(!hold[p]){
                seed=seed*1664525u+1013904223u;word[p]=ways[(seed>>16)%13u];
                seed=seed*1664525u+1013904223u;if((seed>>16)%100u<55u)word[p]|=0x10u;
                seed=seed*1664525u+1013904223u;if((seed>>16)%100u<25u)word[p]|=0x20u;
                seed=seed*1664525u+1013904223u;hold[p]=times[(seed>>16)%10u];
            }
            hold[p]--;if(k_irqs>=700u)players|=word[p]<<(8u*p);
            if(k_irqs>=600u&&at<4u)system|=0x0100u<<p;
            if(k_irqs>=600u&&at>=60u&&at<64u)system|=0x1000u<<p;
        }
        if(((style&1)&&!((RAMB[0x5acf]==8u||RAMB[0x5acf]==12u)&&!RAMB[0x5ace]))||((style&4)&&k_irqs%2700u<900u))players=0;
        board.players=(uint16_t)~players;board.system=(uint16_t)~system;
    }
    if(ram_out&&k_irqs%ram_every==0)fwrite(RAMB,1,sizeof RAMB,ram_out);{static int asked_;static unsigned at_[16],n_;static u8 was_[16];unsigned w_;if(!asked_){const char *e=getenv("PUNISHER_WATCH");asked_=1;while(e&&*e&&n_<16){at_[n_++]=(unsigned)strtoul(e,0,16)&0xffffu;e=strchr(e,',');if(e)e++;}}for(w_=0;w_<n_;w_++)if(RAMB[at_[w_]]!=was_[w_]){printf("watch %u %04x %02x %02x\n",k_irqs,at_[w_],was_[w_],RAMB[at_[w_]]);was_[w_]=RAMB[at_[w_]];}}   /* PUNISHER_WATCH=5bb9,5f96,...: work RAM bytes (hex), a line whenever one changes (free run) */
    if(sound_log){static int stage=-1;int now=(RAMB[0x5b40]?0x100:0)|RAMB[0x5bb9];   /* playing flag and stage number */if(now!=stage){stage=now;fprintf(sound_log,"%u stage %x\n",k_irqs,now);}}
    if(free_pads){
        unsigned players=0,system=0;
        for(i=0;i<free_pads;i++)if(k_irqs>=free_pad[i].first&&k_irqs<=free_pad[i].last){players|=free_pad[i].players;system|=free_pad[i].system;}
        board.players=(uint16_t)~players;board.system=(uint16_t)~system;
    }
    /* Free run pictures (--picture-graphics): the reference for the Saturn video test. */
    if(picture_graphics){static int begun;if(!begun){begun=1;if(picture_begin(picture_graphics,picture_dir,picture_snap)||(video_model&&picture_model(video_pack,video_slots,video_every,video_tiles)))fail("cannot set up --picture-graphics",0);}picture_frame(k_irqs,GFX,board.registers);}
    if(gfx_out&&k_irqs==gfx_at){FILE *g=fopen(gfx_out,"wb");unsigned r;if(g){fwrite(GFX,1,0x30000,g);for(r=0;r<64;r++){fputc(board.registers[r]>>8,g);fputc(board.registers[r]&255,g);}fclose(g);}}   /* --gfx-out in the free run too */
    {   /* PUNISHER_GFX_LIST=irq,irq,... with PUNISHER_GFX_DIR=DIR: the same dump at several interrupts, DIR/gNNNNNN.dump */
        static int asked_;static unsigned list_[256],n_;unsigned k_;
        if(!asked_){const char *e=getenv("PUNISHER_GFX_LIST");asked_=1;while(e&&*e&&n_<256){list_[n_++]=(unsigned)strtoul(e,0,10);e=strchr(e,',');if(e)e++;}}
        for(k_=0;k_<n_;k_++)if(list_[k_]==k_irqs){char name_[600];FILE *g;unsigned r;sprintf(name_,"%s/g%06u.dump",getenv("PUNISHER_GFX_DIR")?getenv("PUNISHER_GFX_DIR"):".",k_irqs);g=fopen(name_,"wb");if(g){fwrite(GFX,1,0x30000,g);for(r=0;r<64;r++){fputc(board.registers[r]>>8,g);fputc(board.registers[r]&255,g);}fclose(g);}}
    }
    {   /* PUNISHER_CELLS_OUT=FILE: the 48x28 cells of scroll 1 the arcade shows (the Saturn picture is columns 2-45), one
         * record per layout not seen before (digits and energy bars do not count): interrupt, 48*28 entries. For
         * tools/host/fit_survey.c: what is left outside 352 pixels. */
        static FILE *out_;static int asked_;static u32 *seen_;enum{SEEN_=1u<<22};
        if(!asked_){const char *e=getenv("PUNISHER_CELLS_OUT");asked_=1;if(e){out_=fopen(e,"wb");seen_=calloc(SEEN_,4);}}
        if(out_&&seen_){
            u32 at_=(((u32)board.registers[1]<<8)&~0x3fffu)&0x3ffffu;unsigned sx_=(80u+board.registers[6])&511u,sy_=(16u+board.registers[7])&511u,r_,c_;u32 h_=2166136261u;static u32 grid_[28*48];
            if(at_<=0x30000u-0x4000u&&!(sx_&7u)&&(board.registers[32+0x12/2]&4u)){
                for(r_=0;r_<28;r_++)for(c_=0;c_<48;c_++){
                    unsigned col_=((sx_>>3)+c_+62u)&63u,tr_=((sy_>>3)+r_)&63u,code_;u32 v_=be32p(GFX+at_+4u*((tr_&31u)+((tr_&32u)<<6))+col_*128u);
                    grid_[r_*48+c_]=v_;code_=v_>>16;if(code_<10u)code_=0;else if(code_>=0x160u&&code_<=0x169u)code_=0x160u;else if(code_>=0x14cu&&code_<=0x14fu)code_=0x14cu;else if(code_>=0x1c0u&&code_<=0x1c5u)code_=0x14cu;else if(code_>=0x15cu&&code_<=0x15fu)code_=0x15cu;else if(code_>=0x1d0u&&code_<=0x1d5u)code_=0x15cu;
                    h_=(h_^code_)*16777619u;
                }
                h_|=1u;for(c_=h_&(SEEN_-1u);seen_[c_]&&seen_[c_]!=h_;c_=(c_+1u)&(SEEN_-1u)){}
                if(!seen_[c_]){u32 n_=k_irqs;seen_[c_]=h_;fwrite(&n_,4,1,out_);fwrite(grid_,4,28*48,out_);fflush(out_);}
            }
        }
    }
    if(load_file){u32 n_=(u32)(icount-irq_icount);fwrite(&n_,4,1,load_file);}if(profile_heavy){if(icount-irq_icount>=profile_heavy){unsigned k_;for(k_=0;k_<frame_n;k_++)profile[frame_at[k_]]++;}frame_n=0;}irqs_taken=k_irqs+1;irq_icount=icount;
    if(irqs_taken>=max_irqs){if(hash_out)fclose(hash_out);if(trace_show!=48)state_dump();summary("free run complete");exit(0);}
}

static void load(const char *path,u8 *to,size_t bytes)
{FILE *f=fopen(path,"rb");if(!f||fread(to,1,bytes,f)!=bytes)fail("cannot read input file",0);fclose(f);}
int main(int argc,char **argv)
{
    int i;const char *rom=0,*gold_path=0,*io_path=0;
    if(getenv("PUNISHER_START_JUMP"))start_jump=(unsigned)strtoul(getenv("PUNISHER_START_JUMP"),0,16);
    if(getenv("PUNISHER_START_AREA"))start_area=(unsigned)atoi(getenv("PUNISHER_START_AREA"));
    if(getenv("PUNISHER_START_STAGE"))start_stage=(unsigned)atoi(getenv("PUNISHER_START_STAGE"))+1u;
    if(getenv("PUNISHER_PROFILE_HEAVY"))profile_heavy=(unsigned)atoi(getenv("PUNISHER_PROFILE_HEAVY"));
    if(getenv("PUNISHER_LOAD_OUT"))load_file=fopen(getenv("PUNISHER_LOAD_OUT"),"wb");
    for(i=1;i<argc;i++){
        if(!strcmp(argv[i],"--rom")&&i+1<argc)rom=argv[++i];
        else if(!strcmp(argv[i],"--golden")&&i+1<argc)gold_path=argv[++i];
        else if(!strcmp(argv[i],"--io")&&i+1<argc)io_path=argv[++i];
        else if(!strcmp(argv[i],"--trace")&&i+1<argc)trace_show=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--log-from")&&i+1<argc)log_from=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--poke")&&i+1<argc){sscanf(argv[++i],"%u:%x:%x",&poke_irq,&poke_at,&poke_value);poke_at&=0xffff;}
        else if(!strcmp(argv[i],"--cover")&&i+1<argc)cover_path=argv[++i];
        else if(!strcmp(argv[i],"--profile")&&i+1<argc)profile_path=argv[++i];
        else if(!strcmp(argv[i],"--profile-from")&&i+1<argc)profile_from=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--io-sites"))io_sites=1;
        else if(!strcmp(argv[i],"--model-io"))model_io=1;
        else if(!strcmp(argv[i],"--gfx-use")&&i+1<argc)gfx_use_path=argv[++i];
        else if(!strcmp(argv[i],"--gfx-trace")&&i+1<argc)gfx_trace=fopen(argv[++i],"wb");
        else if(!strcmp(argv[i],"--sound-log")&&i+1<argc)sound_log=fopen(argv[++i],"w");
        else if(!strcmp(argv[i],"--video-check")&&i+1<argc)video_graphics=argv[++i];
        else if(!strcmp(argv[i],"--picture-dir")&&i+1<argc)picture_dir=argv[++i];
        else if(!strcmp(argv[i],"--picture-graphics")&&i+1<argc)picture_graphics=argv[++i];
        else if(!strcmp(argv[i],"--picture-snap")&&i+1<argc)picture_snap=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--video-model"))video_model=1;
        else if(!strcmp(argv[i],"--video-pack")&&i+1<argc)video_pack=argv[++i];
        else if(!strcmp(argv[i],"--video-slots")&&i+1<argc)video_slots=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--video-every")&&i+1<argc)video_every=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--video-tiles")&&i+1<argc)video_tiles=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--video-rows")&&i+1<argc)video_rows=argv[++i];
        else if(!strcmp(argv[i],"--video-trace")&&i+1<argc)video_trace=argv[++i];
        else if(!strcmp(argv[i],"--free")&&i+1<argc){free_run=1;max_irqs=(unsigned)atoi(argv[++i]);}
        else if(!strcmp(argv[i],"--free-pad")&&i+1<argc)free_pad_load(argv[++i]);
        else if(!strcmp(argv[i],"--free-fuzz")&&i+1<argc){char *e;free_fuzz=(unsigned)strtoul(argv[++i],&e,10)+1u;if(*e==',')free_fuzz_players=2;}
        else if(!strcmp(argv[i],"--free-windows")&&i+1<argc)free_windows=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--ram-out")&&i+1<argc){ram_out=fopen(argv[++i],"wb");if(!ram_out)fail("cannot write RAM file",0);}
        else if(!strcmp(argv[i],"--demo-sound"))demo_sound=1;
        else if(!strcmp(argv[i],"--gfx-out")&&i+1<argc)gfx_out=argv[++i];
        else if(!strcmp(argv[i],"--gfx-at")&&i+1<argc)gfx_at=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--dip-c")&&i+1<argc)dip_c=(unsigned)strtoul(argv[++i],0,16);
        else if(!strcmp(argv[i],"--ram-every")&&i+1<argc)ram_every=(unsigned)strtoul(argv[++i],0,0);
        else if(!strcmp(argv[i],"--hash-out")&&i+1<argc){hash_out=fopen(argv[++i],"w");if(!hash_out)fail("cannot write hash file",0);}
        else if(!strcmp(argv[i],"--max")&&i+1<argc)max_irqs=(unsigned)atoi(argv[++i]);
        else if(!strcmp(argv[i],"--mask")&&i+1<argc&&mask_count<32){sscanf(argv[++i],"%x-%x",&masks[mask_count].lo,&masks[mask_count].hi);mask_count++;}
        else{fprintf(stderr,"usage: punisher_host --rom P --golden G --io L [--max N] [--mask lo-hi]... [--trace N] [--log-from IRQ] [--cover FILE] [--poke IRQ:ADDR:VALUE (self-test)]\n");return 2;}
    }
    if(!rom||(!free_run&&(!gold_path||!io_path))){fprintf(stderr,"missing --rom, or --golden/--io without --free\n");return 2;}
    load(rom,ROM,sizeof ROM);if(getenv("PUNISHER_LANG")||getenv("PUNISHER_TEXTFIT"))punisher_lang_apply(ROM,getenv("PUNISHER_LANG")?atoi(getenv("PUNISHER_LANG")):0,getenv("PUNISHER_TEXTFIT")!=0);
    if(getenv("PUNISHER_REGION_FILE")){   /* PUNISHER_REGION_FILE=REGION.BIN PUNISHER_REGION=n (region byte: 0 Japan, 1 USA, 2 World, 8 Hispanic): tools/region_table.py */
        static u8 region_file[PUNISHER_REGION_FILE_BYTES];FILE*rf=fopen(getenv("PUNISHER_REGION_FILE"),"rb");
        if(!rf||!fread(region_file,1,sizeof region_file,rf))fail("PUNISHER_REGION_FILE",0);
        fclose(rf);punisher_region_apply(ROM,region_file,getenv("PUNISHER_REGION")?(unsigned)atoi(getenv("PUNISHER_REGION")):PUNISHER_REGION_WORLD);
    }   /* PUNISHER_TEXTFIT=1: the texts moved inside 352 pixels (tools/text_fit.py) */   /* PUNISHER_LANG=1: Spanish (saturn/punisher_lang.c) */
    punisher_board_init(&board,PAGE_F1,0);board.dips[2]=(u8)dip_c;
    if(demo_sound){static u8 saved[128];const char *e=getenv("PUNISHER_EEPROM");memcpy(saved,ROM+0xada72u,128);saved[15]=1;while(e&&*e){unsigned at_=0,v_=0;if(sscanf(e,"%u:%u",&at_,&v_)==2&&at_<128)saved[at_]=(u8)v_;e=strchr(e,',');if(e)e++;}punisher_board_init(&board,PAGE_F1,saved);}   /* PUNISHER_EEPROM=N:V,...: other saved settings (decimal) */ /* the settings the game would save, with sound in the demonstration */
    if(!free_run){io_load(io_path);golden=fopen(gold_path,"rb");if(!golden)fail("cannot open golden",0);}
    for(i=0;i<256;i++)PAGE[i]=JUNK;
    for(i=0;i<0x18;i++)PAGE[i]=ROM+((size_t)i<<16);
    PAGE[0xff]=RAMB;for(i=0;i<3;i++)PAGE[0x90+i]=GFX+((size_t)i<<16);
    OPB=ROM;
    if(free_run)irq_pc=~0u;else{golden_next();if(!g_valid)fail("empty golden",0);}
    if(!ConvertThreadToFiber(0))fail("ConvertThreadToFiber",0);
    cpu.a[7]=rom32(0);SR=0x2700;
    f_dispatch(rom32(4));
    fail("reset code returned",0);return 2;
}

#ifdef PUNISHER_INTERP_NOTE
/* PUNISHER_INTERP_OUT=FILE: instructions the interpreter ran, by address ("address count" lines, most first). */
static unsigned interp_notes[0x200000/2];
static int interp_order(const void *a,const void *b){unsigned x=interp_notes[*(const unsigned *)a],y=interp_notes[*(const unsigned *)b];return x<y?1:x>y?-1:0;}
static void interp_dump(void)
{
    static unsigned index[0x200000/2];unsigned n=0,i;const char *path=getenv("PUNISHER_INTERP_OUT");FILE *f;
    if(!path||!(f=fopen(path,"w")))return;
    for(i=0;i<0x200000/2;i++)if(interp_notes[i])index[n++]=i;
    qsort(index,n,sizeof *index,interp_order);
    for(i=0;i<n;i++)fprintf(f,"%06x %u\n",index[i]*2,interp_notes[index[i]]);
    fclose(f);
}
void punisher_interp_note(unsigned at)
{
    static int registered;
    if(!registered){registered=1;atexit(interp_dump);}
    if(at<0x200000u)interp_notes[at>>1]++;
}
#endif/* area table: saturn/punisher_area_data.h (tools/area_table.py); touch this file when it changes */
