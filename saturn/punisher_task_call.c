#include "punisher_task_call.h"

typedef char cpu_layout_must_be_84_bytes[sizeof(PunisherCpuState)==84?1:-1];
static uint16_t rd16(const uint8_t *p) { return (uint16_t)((p[0]<<8)|p[1]); }
static uint32_t rd32(const uint8_t *p) { return ((uint32_t)rd16(p)<<16)|rd16(p+2); }
static void wr16(uint8_t *p,uint16_t v) { p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v; }
static void wr32(uint8_t *p,uint32_t v) { wr16(p,(uint16_t)(v>>16));wr16(p+2,(uint16_t)v); }
static int offset(uint32_t address,unsigned bytes,unsigned *out)
{
    uint32_t a=address&0xffffffu;
    if(a<0xff0000u || (a&1u) || bytes>0x10000u-(a&0xffffu))return -1;
    *out=a&0xffffu;return 0;
}
int punisher_task_coroutine_init(PunisherCoroutine *context,void *stack,size_t bytes,
    PunisherCpuState *cpu,PunisherCoroutineEntry entry,void *argument,
    PunisherCoroutineFinish finish)
{
    int result;
    if(!cpu || ((uintptr_t)cpu&3u))return -1;
    result=punisher_coroutine_init(context,stack,bytes,entry,argument,finish);
    if(!result)context->r[6]=(uint32_t)(uintptr_t)cpu;
    return result;
}
uint16_t punisher_cpu_ccr(const PunisherCpuState *cpu)
{
    if(!cpu)return 0;
    return (uint16_t)((!!cpu->ccx<<4)|(!!cpu->ccn<<3)|(!!cpu->ccz<<2)|
        (!!cpu->ccv<<1)|!!cpu->ccc);
}
int punisher_task_create_call(uint8_t *ram,PunisherCpuState *cpu,uint32_t *return_pc)
{
    unsigned off,task;uint32_t saved;
    if(!ram || !cpu || !return_pc || offset(cpu->a[7],4,&off) || off<4)return -1;
    task=cpu->d[0]&0xffffu;
    if(task>=16*32 || (task&31u))return -1;
    saved=cpu->a[4];wr32(ram+off-4,saved);
    punisher_task_create(ram,task/32,cpu->a[0]);
    cpu->ccz=saved==0;cpu->ccn=(saved>>31)&1u;cpu->ccc=cpu->ccv=0;
    *return_pc=rd32(ram+off);cpu->a[7]+=4;
    return 0;
}
int punisher_task_cancel_call(uint8_t *ram,PunisherCpuState *cpu,uint32_t *return_pc)
{
    unsigned off,task;uint32_t saved;
    if(!ram || !cpu || !return_pc || offset(cpu->a[7],4,&off) || off<4)return -1;
    task=cpu->d[0]&0xffffu;
    if(task>=16*32 || (task&31u))return -1;
    saved=cpu->a[4];wr32(ram+off-4,saved);
    punisher_task_cancel(ram,task/32);
    cpu->ccz=saved==0;cpu->ccn=(saved>>31)&1u;cpu->ccc=cpu->ccv=0;
    *return_pc=rd32(ram+off);cpu->a[7]+=4;
    return 0;
}
int punisher_task_dispatch_cpu(uint8_t *ram,unsigned slot,PunisherCpuState *cpu)
{
    unsigned old;int result;PunisherTaskContext state;
    if(!cpu)return -1;
    old=punisher_task_state(ram,slot);
    result=punisher_task_dispatch(ram,slot,&state);
    if(result!=1)return result;
    cpu->d[0]=(cpu->d[0]&0xffff0000u)|(15-slot)*(old==PUNISHER_TASK_NEW?4u:1u);
    cpu->d[1]=(cpu->d[1]&0xffff0000u)|old;
    cpu->a[0]=0xffff4e00u+slot*32;
    cpu->a[1]=old==PUNISHER_TASK_NEW?state.pc:state.user_sp;
    if(old==PUNISHER_TASK_NEW)cpu->a[4]=state.user_sp;
    cpu->a[7]=state.user_sp;
    cpu->ccx=!!(state.sr&16);cpu->ccn=!!(state.sr&8);cpu->ccz=!!(state.sr&4);
    cpu->ccv=!!(state.sr&2);cpu->ccc=!!(state.sr&1);
    return 1;
}
int punisher_task_call_save(uint8_t *ram,unsigned slot,PunisherCpuState *cpu,
    uint16_t sr,unsigned kind)
{
    PunisherTaskContext context;unsigned off,i;
    if(!ram || !cpu || slot>=16 || kind>PUNISHER_CALL_YIELD ||
       punisher_task_state(ram,slot)!=PUNISHER_TASK_RUNNING ||
       rd32(ram+0x5004)!=0xffff4e00u+slot*0x20u ||
       offset(cpu->a[7],4,&off) || off<60)return -1;
    /* Check the whole frame before the first write. */
    off-=60;
    for(i=0;i<8;i++)wr32(ram+off+i*4,cpu->d[i]);
    for(i=0;i<7;i++)wr32(ram+off+32+i*4,cpu->a[i]);
    cpu->a[7]-=60;
    context.user_sp=cpu->a[7];context.sr=sr;
    context.pc=kind==PUNISHER_CALL_SLEEP?0xa0cu:0xa42u;
    return kind==PUNISHER_CALL_SLEEP?
        punisher_task_sleep(ram,slot,&context,(uint16_t)cpu->d[0]):
        punisher_task_yield(ram,slot,&context);
}
int punisher_task_call_restore(uint8_t *ram,unsigned slot,PunisherCpuState *cpu,
    uint32_t *return_pc,uint16_t *sr)
{
    const uint8_t *record;uint32_t pc,sp;uint16_t status;unsigned off,i;
    if(!ram || !cpu || !return_pc || !sr || slot>=16 ||
       punisher_task_state(ram,slot)!=PUNISHER_TASK_RUNNING ||
       rd32(ram+0x5004)!=0xffff4e00u+slot*0x20u)return -1;
    record=ram+0x4e00+slot*0x20;pc=rd32(record+6);sp=rd32(record+10);
    if((pc!=0xa0c && pc!=0xa42) || offset(sp,64,&off))return -1;
    status=rd16(record+4);
    for(i=0;i<8;i++)cpu->d[i]=rd32(ram+off+i*4);
    for(i=0;i<7;i++)cpu->a[i]=rd32(ram+off+32+i*4);
    cpu->a[7]=sp+64;
    cpu->ccx=!!(status&16);cpu->ccn=!!(status&8);cpu->ccz=!!(status&4);
    cpu->ccv=!!(status&2);cpu->ccc=!!(status&1);
    *return_pc=rd32(ram+off+60);*sr=status;
    return 0;
}
