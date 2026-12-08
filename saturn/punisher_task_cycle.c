#include "punisher_task_cycle.h"
typedef struct { unsigned slot;uint32_t entry,stop,resume;unsigned set_delay,yield; } Slice;
static const Slice slices[]={
    {2,0xa802,0xa7f8,0xa802,1,0},{4,0x7b6e,0x7b64,0x7b6e,1,0},{5,0x9bdb4,0x9bdae,0x9bdb4,0,0},
    {8,0x4a82,0x4a7a,0x4a82,1,0},{12,0xaed90,0xaed8a,0xaed90,0,0},
    {13,0x9cad0,0x9caca,0x9cad0,0,0},{14,0xada70,0xada6c,0xada70,0,0},
    {15,0x9ca4c,0x9ca46,0x9ca4c,0,1}
};
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static void put32(uint8_t *p,uint32_t v){put16(p,(uint16_t)(v>>16));put16(p+2,(uint16_t)v);}
int punisher_task_cycle(uint8_t *ram,PunisherCpuState *cpu,unsigned slot,
    PunisherCycleDispatch dispatch,uint32_t *pc,volatile uint32_t *fault)
{
    const Slice *slice=0;unsigned i,off;uint32_t kernel_sp,task_pointer,entry,user_sp;
    uint16_t user_sr;unsigned state;
    if(!ram||!cpu||!dispatch||!pc||!fault)return -1;
    for(i=0;i<sizeof(slices)/sizeof(slices[0]);i++)if(slices[i].slot==slot)slice=&slices[i];
    if(!slice)return -1;
    kernel_sp=cpu->a[7];off=kernel_sp&65535;task_pointer=0xffff4e00u+slot*32;
    state=punisher_task_state(ram,slot);
    if((kernel_sp&0xff0000u)!=0xff0000u||(off&1)||off<16||
       cpu->a[0]!=task_pointer||(cpu->d[0]&65535)!=15-slot||
       (cpu->d[1]&65535)!=state||(state!=4&&state!=8))return -1;
    /* Original dispatcher saves its scan context before RTE into the task. */
    put32(ram+off-4,0x8c2);put16(ram+off-6,(uint16_t)cpu->d[0]);
    put32(ram+off-10,task_pointer);put32(ram+0x5000,kernel_sp-10);
    if(punisher_task_dispatch_cpu(ram,slot,cpu)!=1||
       punisher_task_call_restore(ram,slot,cpu,&entry,&user_sr))return -2;
    if(entry!=slice->entry)return -3;
    if(slot==4){
        /* Observed active state 8: original 7B6E PEA/table dispatch. */
        if((((unsigned)ram[0x5ace]<<8)|ram[0x5acf])!=8||
           (cpu->a[7]&0xff0000u)!=0xff0000u||(cpu->a[7]&65535)<4)return -3;
        cpu->a[7]-=4;put32(ram+(cpu->a[7]&65535),0x7b64);
        cpu->d[0]=(cpu->d[0]&0xffff0000u)|8;cpu->ccz=cpu->ccn=cpu->ccc=cpu->ccv=0;
        cpu->a[1]=0x7cf8;dispatch(0x7cf8);
    }else dispatch(entry);
    if(*fault||*pc!=slice->stop)return -4;
    /* Slots 2/4/8 return through their PEA continuation before MOVE.W #1,D0. */
    if(slice->set_delay){cpu->d[0]=(cpu->d[0]&0xffff0000u)|1;cpu->ccz=cpu->ccn=cpu->ccc=cpu->ccv=0;}
    user_sp=cpu->a[7];
    if((user_sp&0xff0000u)!=0xff0000u||(user_sp&1)||(user_sp&65535)<64)return -5;
    cpu->a[7]-=4;put32(ram+(cpu->a[7]&65535),slice->resume);
    user_sr=(uint16_t)((user_sr&0xffe0u)|punisher_cpu_ccr(cpu));
    if(punisher_task_call_save(ram,slot,cpu,user_sr,slice->yield?PUNISHER_CALL_YIELD:PUNISHER_CALL_SLEEP))return -6;
    /* Preserve the original logical exception frame left in supervisor RAM. */
    put16(ram+off-16,user_sr);put32(ram+off-14,slice->yield?0xa42:0xa0c);
    cpu->a[0]=task_pointer;cpu->a[1]=cpu->a[7];cpu->a[7]=kernel_sp-10;
    if(!slice->yield)cpu->d[1]=(cpu->d[1]&0xffff0000u)|1;
    cpu->ccz=cpu->ccn=cpu->ccc=cpu->ccv=0;
    *pc=0x94a;return 0;
}
