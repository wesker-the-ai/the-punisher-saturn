/* One original demo task from a verified entry seed; no complete IRQ scheduler. */
#include "live_runtime.h"
#include "punisher_coroutine.h"
#include "punisher_decimal.h"
#include "cpsdash_video_ram.h"
typedef struct {PunisherCpuState cpu;uint8_t tags[256],pages[7][65536],ram[65536];CpsDashVideoRam video;} LiveSeed;
LiveSeed live_seed __attribute__((section(".live_ram"),aligned(32)));
typedef char assert_ram_offset[offsetof(LiveSeed,ram)==459092?1:-1];
typedef char assert_video_offset[offsetof(LiveSeed,video)==524628?1:-1];
__asm__(".global _RAMB\n.set _RAMB,_live_seed+459092\n.global _live_video\n.set _live_video,_live_seed+524628");
register PunisherCpuState *R __asm__("r14");
uint8_t *PAGE[256],*OPB,ROMB[1];uint32_t punisher_lift_return_pc;
volatile uint32_t live_fault,live_graphics,live_cycles,live_waits;
static PunisherCoroutine host,worker;
static uint8_t stack[8192] __attribute__((aligned(8)));
static unsigned pending,finished;
extern const uint8_t live_seed_packed[];
extern const uint32_t live_seed_size[];
extern void punisher_demo_body(void),punisher_actor_body(void),punisher_lists_body(void),punisher_render_body(void);
static int restore_seed(void)
{
    uint8_t *dst=(uint8_t *)&live_seed;unsigned at=0,pos=0,n,j;
    while(pos<live_seed_size[0]){
        unsigned tag=live_seed_packed[pos++];n=(tag&127u)+1u;
        if(n>sizeof(live_seed)-at)return -1;
        if(tag&128u){if(pos>=live_seed_size[0])return -1;for(j=0;j<n;j++)dst[at++]=live_seed_packed[pos];pos++;}
        else{if(n>live_seed_size[0]-pos)return -1;for(j=0;j<n;j++)dst[at++]=live_seed_packed[pos++];}
    }
    if(at!=sizeof(live_seed))return -1;
    for(j=0;j<256;j++){
        unsigned tag=live_seed.tags[j];PAGE[j]=0;
        if(tag<7)PAGE[j]=live_seed.pages[tag];
        else if(tag==254)PAGE[j]=RAMB;
        else if(tag>=240&&tag<=242)PAGE[j]=live_seed.video.bytes+(tag-240)*65536u;
        else if(tag!=255)return -1;
    }
    R=&live_seed.cpu;return 0;
}
void f_badjump(uint32_t a){live_fault=a?a:1;}
void f_unhandled(uint32_t a){f_badjump(a);}
uint32_t IOR8(uint32_t a){f_badjump(a);return 0;}
uint32_t IOR16(uint32_t a){return IOR8(a);}
uint32_t IOR32(uint32_t a){return IOR8(a);}
void IOW8(uint32_t a,uint32_t v){(void)v;if(a!=0xf19ffd)f_badjump(a);}
void IOW16(uint32_t a,uint32_t v){IOW8(a,v);}
void IOW32(uint32_t a,uint32_t v){IOW8(a,v);}
uint32_t f_abcd(uint32_t d,uint32_t s,int *x){return punisher_abcd(d,s,x);}
uint32_t f_sbcd(uint32_t d,uint32_t s,int *x){return punisher_sbcd(d,s,x);}
uint32_t f_roxl(uint32_t v,int n,int width,int *x)
{
    uint32_t b,mask;int right=width<0;if(right)width=-width;mask=width==32?~0u:(1u<<width)-1;v&=mask;
    while(n-->0){if(right){b=v&1;v=(v>>1)|((uint32_t)(*x!=0)<<(width-1));}else{b=v>>(width-1);v=((v<<1)|(uint32_t)(*x!=0))&mask;}*x=(int)b;}return v;
}
void f_a92(void)
{
    unsigned p=R->a[7]&65535u;punisher_lift_return_pc=((uint32_t)RAMB[p]<<24)|((uint32_t)RAMB[(p+1)&65535]<<16)|((uint32_t)RAMB[(p+2)&65535]<<8)|RAMB[(p+3)&65535];R->a[7]+=4;
}
void f_9c4(void){if(punisher_task_create_call(RAMB,R,&punisher_lift_return_pc))live_fault=0x9c4;}
void f_9f2(void){if(punisher_task_cancel_call(RAMB,R,&punisher_lift_return_pc))live_fault=0x9f2;}
void f_24bfc(void){PAGE[2]=live_seed.pages[3];PAGE[0x10]=live_seed.pages[4];punisher_actor_body();}
void f_8fbfe(void){punisher_lists_body();}
void f_14c2e(void){PAGE[1]=live_seed.pages[5];PAGE[0x11]=live_seed.pages[6];RAMB[0x5b49]=255;punisher_render_body();live_graphics++;pending=1;}
void f_15e20(void){live_fault=0x15e20;}
void f_159a0(void){live_fault=0x159a0;}
void f_5a1c(void){live_fault=0x5a1c;}
void f_dispatch(uint32_t pc)
{
#define TARGET(a) case 0x##a: {extern void f_##a(void);f_##a();return;}
    switch(pc){TARGET(24c0c) TARGET(24c2e) TARGET(24c72) TARGET(24c96) TARGET(24ca8) TARGET(24cbc) TARGET(24cd0) TARGET(24ce4) TARGET(24cf6) TARGET(24cf8) TARGET(15206) TARGET(152c0) TARGET(1563e)}
#undef TARGET
    f_badjump(pc);
}
static void wait_call(unsigned kind)
{
    uint32_t pc;uint16_t sr=punisher_cpu_ccr(R);live_waits++;
    if(punisher_task_call_save(RAMB,3,R,sr,kind)){live_fault=1;return;}
    punisher_coroutine_switch(&worker,&host);
    if(punisher_task_call_restore(RAMB,3,R,&pc,&sr)){live_fault=2;return;}
    punisher_lift_return_pc=pc;
}
void f_a06(void){wait_call(PUNISHER_CALL_SLEEP);}
void f_a3c(void){wait_call(PUNISHER_CALL_YIELD);}
static void entry(void *p){(void)p;punisher_demo_body();}
static void finish(void){finished=1;punisher_coroutine_switch(&worker,&host);for(;;){}}
int punisher_live_run(void)
{
    unsigned ticks=0;live_fault=live_graphics=live_waits=pending=finished=0;
    if(restore_seed()||punisher_task_coroutine_init(&worker,stack,sizeof(stack),R,entry,0,finish))return -1;
    punisher_coroutine_switch(&host,&worker);
    while(!finished&&!live_fault&&ticks<1000){
        if(pending){if(live_present()){live_fault=7;break;}pending=0;}else live_idle_tick();
        ticks++;punisher_tasks_tick(RAMB);
        if(punisher_task_dispatch_cpu(RAMB,3,R)==1)punisher_coroutine_switch(&host,&worker);
    }
    if(!finished||live_fault||live_graphics!=420||live_waits!=424||punisher_lift_return_pc!=0x82f4||RAMB[0x8e73]!=14||RAMB[0x8e88]!=1||RAMB[0x8e89]!=0x2b)return -1;
    live_cycles++;return 0;
}
