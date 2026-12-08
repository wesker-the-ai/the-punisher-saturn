#include <yaul.h>
#include <string.h>
#include "punisher_vdp2.h"
PunisherBgBanks sel_banks;
PunisherMaps sel_plan;
PunisherVdp2Binding sel_binding;
uint32_t sel_bank,sel_ticket,sel_safe,sel_stores,sel_flushes,sel_phase,sel_fault;
int sel_return;
uint8_t sel_registers[sizeof(vdp2_ioregs_t)];
uint32_t sel_reg_bytes=sizeof(vdp2_ioregs_t);
void *memcpy(void *d,const void *s,size_t n){uint8_t *a=d;const uint8_t *b=s;while(n--)*a++=*b++;return d;}
void *memset(void *d,int v,size_t n){uint8_t *a=d;while(n--)*a++=(uint8_t)v;return d;}
void __assert_func(const char *file,int line,const char *func,const char *expression)
{(void)file;(void)line;(void)func;(void)expression;sel_fault=9;for(;;){}}
static void wait_safe(void *context){(void)context;if(sel_phase)sel_fault=1;sel_phase=1;sel_safe++;}
static void store(void *context,uint32_t address,uint16_t value)
{
    (void)context;
    if(sel_phase!=1||address!=0x25f00000u+sel_stores*2||value!=(sel_stores&0x7fff))sel_fault=2;
    sel_stores++;
}
static void flush(void *context)
{
    (void)context;
    if(sel_phase!=1||sel_stores!=1536)sel_fault=3;
    memcpy(sel_registers,vdp2_regs_get(),sizeof(sel_registers));sel_flushes++;sel_phase=2;
}
void sel_test_prepare(void)
{
    unsigned i;punisher_bg_init(&sel_banks);sel_banks.active=sel_bank^1u;
    sel_banks.ready=sel_bank;sel_banks.ready_serial=sel_ticket;sel_banks.back=0x9abc;
    for(i=0;i<1536;i++)sel_banks.palette[i]=(uint16_t)i;
    memset(vdp2_regs_get(),0,sizeof(vdp2_ioregs_t));
    {vdp2_ioregs_t *r=vdp2_regs_get();
     r->bgon=0x1f1f;r->chctla=0x3333;r->chctlb=0x0033;
     r->pncn0=r->pncn1=r->pncn2=r->pncn3=0x8000;
     r->scrctl=r->mzctl=r->sfprmd=r->sfccmd=r->ccctl=0xffff;
     r->wctla=r->wctlb=r->wctlc=r->wctld=0xffff;
     r->lnclen=0x1f;r->clofen=0x3f;}
    sel_safe=sel_stores=sel_flushes=sel_phase=sel_fault=0;
}
void sel_test_bind(void){sel_return=punisher_vdp2_bind(&sel_binding,&sel_banks,sel_ticket,&sel_plan);}
void sel_test_commit(void)
{sel_return=punisher_vdp2_commit(&sel_binding,&sel_banks,wait_safe,store,flush,0);}
