#include "punisher_scheduler_step.h"
static uint16_t get16(const uint8_t *p){return (uint16_t)((p[0]<<8)|p[1]);}
static uint32_t get32(const uint8_t *p){return ((uint32_t)get16(p)<<16)|get16(p+2);}
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static void put32(uint8_t *p,uint32_t v){put16(p,(uint16_t)(v>>16));put16(p+2,(uint16_t)v);}
static void set_ccr(PunisherCpuState *cpu,uint16_t sr)
{cpu->ccx=!!(sr&16);cpu->ccn=!!(sr&8);cpu->ccz=!!(sr&4);cpu->ccv=!!(sr&2);cpu->ccc=!!(sr&1);}
int punisher_scheduler_step(uint8_t *ram,PunisherCpuState *cpu,
    PunisherCycleDispatch dispatch,uint32_t *pc,uint16_t *sr,
    volatile uint32_t *fault,uint32_t *executed_mask)
{
    unsigned off,i;uint32_t kernel_sp,old_pc;uint16_t old_sr;
    if(!ram||!cpu||!dispatch||!pc||!sr||!fault||!executed_mask||*fault)return -1;
    kernel_sp=cpu->a[7];off=kernel_sp&65535;old_pc=*pc;old_sr=*sr;
    if(old_sr!=0x2000||punisher_cpu_ccr(cpu)!=0||
       (old_pc!=0x8c6&&old_pc!=0x8ca&&old_pc!=0x8ce)||
       (kernel_sp&0xff0000u)!=0xff0000u||(off&1)||off<66)return -1;
    /* CPU exception entry plus original AA6 MOVEM and AAA LEA. */
    put16(ram+off-6,old_sr);put32(ram+off-4,old_pc);
    for(i=0;i<8;i++)put32(ram+off-66+i*4,cpu->d[i]);
    for(i=0;i<7;i++)put32(ram+off-34+i*4,cpu->a[i]);
    cpu->a[7]=kernel_sp-66;cpu->a[5]=0xffff8000u;
    dispatch(0xaae);
    if(*fault||*pc!=0xb92||cpu->a[7]!=kernel_sp-66)return -2;
    /* Original B92 MOVEM and B96 RTE, including the saved CCR/PC. */
    for(i=0;i<8;i++)cpu->d[i]=get32(ram+off-66+i*4);
    for(i=0;i<7;i++)cpu->a[i]=get32(ram+off-34+i*4);
    *sr=get16(ram+off-6);*pc=get32(ram+off-4);cpu->a[7]=kernel_sp;set_ccr(cpu,*sr);
    if(*sr!=old_sr||*pc!=old_pc)return -3;
    /* For these normal-play gates, the interrupted scan reaches 888 without
     * memory writes; A0/D0.w/CCR are overwritten by the fresh scan. */
    if(!ram[0x5008]||(!ram[0x5b48]&&(ram[0x5b4f]||(ram[0x5b20]&128))))return -4;
    if(punisher_task_round(ram,cpu,dispatch,pc,fault,executed_mask))return -5;
    *sr=0x2000;return 0;
}
