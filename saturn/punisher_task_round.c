#include "punisher_task_round.h"
static uint16_t get16(const uint8_t *p){return (uint16_t)((p[0]<<8)|p[1]);}
static uint32_t get32(const uint8_t *p){return ((uint32_t)get16(p)<<16)|get16(p+2);}
static void clear_ccr(PunisherCpuState *cpu){cpu->ccx=cpu->ccn=cpu->ccz=cpu->ccv=cpu->ccc=0;}
int punisher_task_round(uint8_t *ram,PunisherCpuState *cpu,
    PunisherCycleDispatch dispatch,uint32_t *pc,volatile uint32_t *fault,
    uint32_t *executed_mask)
{
    unsigned slot,state,off;uint32_t kernel_sp,stack,return_pc;
    if(!ram||!cpu||!dispatch||!pc||!fault||!executed_mask||*fault||cpu->a[5]!=0xffff8000u)return -1;
    kernel_sp=cpu->a[7];off=kernel_sp&65535;
    if((kernel_sp&0xff0000u)!=0xff0000u||(off&1)||off<16)return -1;
    *executed_mask=0;ram[0x5008]=0;cpu->a[0]=0xffff4e00u;
    cpu->d[0]=(cpu->d[0]&0xffff0000u)|15;
    for(slot=0;slot<16;slot++){
        /* 894 writes SR=2600; 898..8B6 gate a restart, not a task skip. */
        clear_ccr(cpu);
        if((ram[0x5b48]||(!ram[0x5b4f]&&!(ram[0x5b20]&128)))&&ram[0x5008])return -2;
        state=punisher_task_state(ram,slot);
        cpu->d[1]=(cpu->d[1]&0xffff0000u)|state;
        if(state>=4){
            if(state!=4&&state!=8)return -3;
            if(punisher_task_cycle(ram,cpu,slot,dispatch,pc,fault))return -4;
            if(*fault||*pc!=0x94a)return -5;
            *executed_mask|=1u<<slot;
            /* Original 94A: restore scan context and RTS to 8C2. */
            stack=get32(ram+0x5000);
            if(stack!=kernel_sp-10)return -6;
            off=stack&65535;
            cpu->a[0]=get32(ram+off);
            cpu->d[0]=(cpu->d[0]&0xffff0000u)|get16(ram+off+4);
            return_pc=get32(ram+off+6);cpu->a[7]=stack+10;
            if(return_pc!=0x8c2)return -7;
        }
        /* 8C2 writes SR=2000, LEA advances A0, DBRA changes D0.w only. */
        clear_ccr(cpu);cpu->a[0]+=32;
        cpu->d[0]=(cpu->d[0]&0xffff0000u)|(uint16_t)(cpu->d[0]-1);
    }
    *pc=0x8ce;return 0;
}
