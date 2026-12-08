/* Native arcade task kernel: original 0x884..0xAA5, instruction by
 * instruction, plus the status-register doors and the interrupt entry.
 *
 * One source for the PC host check (verified against MAME) and for the
 * Saturn runtime. The includer provides, before this file:
 *   punisher_kernel_mem.h and what it needs
 *   SR, usp, ssp (u32) and cur_slot (int, -1 outside a task)
 *   K(pc)                 one original instruction is about to run
 *   K_FAIL(text,value)    stop; never returns
 *   K_W16SR(a,word)       write a saved SR word; K_COPY16SR(to,from) copy one
 *   K_CO_CREATE(slot)     make a native stack that will run k_task_main(slot)
 *   K_CO_ENTER(slot)      run it until it leaves; K_CO_LEAVE() back to the kernel
 *   K_CO_DELETE(slot)     discard it
 *   K_COLD(slot,pc)       a task resumes somewhere its native stack does not hold
 *   K_TOP_RETURN()        a task's outermost routine returned to a pushed address
 *   K_KERNEL_BEGIN()      the scanner starts (once)
 *   K_PASS(ran)           the scanner has looked at all 16 slots; ran: one of them ran
 *   K_WINDOW(pc)          interrupts are open between two tasks; may call k_irq(pc)
 *   K_STOP(next)          STOP instruction: return after one interrupt was served
 *   K_IRQ_HOOK()          inside k_irq, frame pushed, handler not yet run
 * Each task has its own native stack because the lifted code keeps 68000
 * call chains on the C stack. */
extern void f_dispatch(u32);extern void f_aa6(void);
extern u32 punisher_lift_return_pc;
#define A5 (cpu.a[5])
/* Compare at one instruction, branch at the next: the condition is latched
 * at the compare, because an interrupt between the two may change the operand. */
static int kz;
#define KT(compare_pc,condition,branch_pc) (K(compare_pc),kz=!!(condition),K(branch_pc),kz)
static u32 k_pc[16],k_usp[16],k_start[16];static u8 k_live[16],k_dead[16];
static unsigned k_irqs;static int k_in_irq;

static void k_task_main(int slot)
{
    /* An RTS at the top of a task's C stack pops an address the task pushed
     * itself: the 68000 simply continues there, and so does this loop. */
    u32 pc=k_start[slot];
    for(;;){f_dispatch(pc);pc=punisher_lift_return_pc;K_TOP_RETURN();}
}
static void k_enter(int slot,u32 pc,int fresh)
{
    if(fresh||!k_live[slot]||k_pc[slot]!=pc||k_usp[slot]!=cpu.a[7]){
        if(!fresh)K_COLD(slot,pc);
        if(k_live[slot])K_CO_DELETE(slot);
        k_start[slot]=pc;k_dead[slot]=0;
        K_CO_CREATE(slot);k_live[slot]=1;
    }
    cur_slot=slot;K_CO_ENTER(slot);cur_slot=-1;
    if(k_dead[slot]){K_CO_DELETE(slot);k_live[slot]=0;}
}
static void rte(void)
{
    u32 word=r16(cpu.a[7]);cpu.a[7]+=6;SR=word&0xff00;setflags(word);
    if(!(word&0x2000)){ssp=cpu.a[7];cpu.a[7]=usp;}
}
/* Vertical blank interrupt (level 2), taken with pc as the interrupted
 * instruction. The handler is the lifted original (0xAA6). */
static void k_irq(u32 pc)
{
    int user=!(SR&0x2000);u32 old=SR,old_a7=cpu.a[7],frame;
    u32 z=cpu.ccz,n=cpu.ccn,c=cpu.ccc,v=cpu.ccv,x=cpu.ccx;
    frame=(user?ssp:cpu.a[7])-6;
    w16(frame,(SR&0xff00)|ccr());w32(frame+2,pc);
    K_IRQ_HOOK();
    if(user)usp=cpu.a[7];
    cpu.a[7]=frame;SR=0x2200;k_in_irq=1;f_aa6();k_in_irq=0;
    cpu.a[7]+=6;SR=old;
    if(user){ssp=cpu.a[7];cpu.a[7]=usp;}
    if(cpu.a[7]!=old_a7)K_FAIL("IRQ handler moved the stack",cpu.a[7]);
    cpu.ccz=z;cpu.ccn=n;cpu.ccc=c;cpu.ccv=v;cpu.ccx=x;
    k_irqs++;
}
/* ---- SR doors ---- */
static void sr_set(u32 v)
{
    int was_user=!(SR&0x2000),now_user=!(v&0x2000);
    if(!was_user&&now_user){ssp=cpu.a[7];cpu.a[7]=usp;}
    if(was_user&&!now_user)K_FAIL("user code raised S through SR",v);
    SR=v&0xff00;setflags(v);
}
u32 punisher_sr_read(void){return (SR&0xff00)|ccr();}
void punisher_sr_write(u32 v){sr_set(v&0xffff);}
void punisher_sr_and(u32 v){sr_set(punisher_sr_read()&v);}
void punisher_sr_or(u32 v){sr_set(punisher_sr_read()|v);}
void punisher_sr_eor(u32 v){sr_set(punisher_sr_read()^v);}
void punisher_stop(u32 v,u32 next){sr_set(v);K_STOP(next);}

void punisher_trap(int n,u32 return_pc)
{
    u32 word=(SR&0xff00)|ccr();
    /* The kernel returns the flags it saved. The copy is put back as it was
     * (in the host check, poison included, so an unforeseen flag read after
     * a trap is caught). */
    u32 bz=cpu.ccz,bn=cpu.ccn,bc=cpu.ccc,bv=cpu.ccv,bx=cpu.ccx;
#define FLAGS_BACK() (cpu.ccz=bz,cpu.ccn=bn,cpu.ccc=bc,cpu.ccv=bv,cpu.ccx=bx)
    if(!(SR&0x2000)){usp=cpu.a[7];cpu.a[7]=ssp;}
    cpu.a[7]-=6;K_W16SR(cpu.a[7],word);w32(cpu.a[7]+2,return_pc);SR|=0x2000;
    switch(n){
    case 0: /* 9CE create: D0.w slot offset, A0 entry */
        K(0x9ce);cpu.a[4]=A5-0x3200;
        K(0x9d2);w32(cpu.a[4]+(s16)cpu.d[0],0xc0000);
        K(0x9da);w32(cpu.a[4]+(s16)cpu.d[0]+6,cpu.a[0]);
        K(0x9de);rte();FLAGS_BACK();return;
    case 1: /* 9E2 exit */
        if(cur_slot<0)K_FAIL("task exit outside a task",return_pc);
        K(0x9e2);cpu.a[7]+=6;
        K(0x9e4);cpu.a[0]=r32(A5-0x2ffc);
        K(0x9e8);w16(cpu.a[0],0);
        K(0x9ee);k_dead[cur_slot]=1;K_CO_LEAVE();
        K_FAIL("dead task resumed",0);return;
    case 2: /* 9FA cancel */
        K(0x9fa);cpu.a[4]=A5-0x3200;
        K(0x9fe);w16(cpu.a[4]+(s16)cpu.d[0],0);
        K(0xa04);rte();FLAGS_BACK();return;
    case 3: /* A12 sleep D0.w frames */
        if(cur_slot<0)K_FAIL("sleep outside a task",return_pc);
        K(0xa12);setw(&cpu.d[1],1);
        if(KT(0xa16,!(cpu.d[0]&0xffff),0xa18)){K(0xa1a);setw(&cpu.d[1],0x10);}
        K(0xa1e);cpu.a[0]=r32(A5-0x2ffc);
        K(0xa22);w16(cpu.a[0],cpu.d[1]);
        K(0xa26);w16(cpu.a[0]+2,cpu.d[0]);
        K(0xa2a);cpu.a[1]=usp;
        K(0xa2c);w32(cpu.a[0]+10,cpu.a[1]);
        K(0xa30);K_COPY16SR(cpu.a[0]+4,cpu.a[7]);cpu.a[7]+=2;
        K(0xa34);w32(cpu.a[0]+6,r32(cpu.a[7]));cpu.a[7]+=4;
        K(0xa38);k_pc[cur_slot]=return_pc;k_usp[cur_slot]=usp;
        K_CO_LEAVE();FLAGS_BACK();return;
    case 4: /* A48 yield */
        if(cur_slot<0)K_FAIL("yield outside a task",return_pc);
        K(0xa48);cpu.a[0]=r32(A5-0x2ffc);
        K(0xa4c);w16(cpu.a[0],4);
        K(0xa52);cpu.a[1]=usp;
        K(0xa54);w32(cpu.a[0]+10,cpu.a[1]);
        K(0xa58);K_COPY16SR(cpu.a[0]+4,cpu.a[7]);cpu.a[7]+=2;
        K(0xa5c);w32(cpu.a[0]+6,r32(cpu.a[7]));cpu.a[7]+=4;
        K(0xa60);k_pc[cur_slot]=return_pc;k_usp[cur_slot]=usp;
        K_CO_LEAVE();FLAGS_BACK();return;
    case 5: /* A6C hold */
        K(0xa6c);cpu.a[4]=A5-0x3200;
        K(0xa70);w32(cpu.a[4]+(s16)cpu.d[0],0x100000);
        K(0xa78);rte();FLAGS_BACK();return;
    case 6: /* A82 wake with delay D1.w */
        K(0xa82);cpu.a[4]=A5-0x3200;
        K(0xa86);w16(cpu.a[4]+(s16)cpu.d[0],4);
        K(0xa8c);w16(cpu.a[4]+(s16)cpu.d[0]+2,cpu.d[1]);
        K(0xa90);rte();FLAGS_BACK();return;
    case 8: /* A96 task interrupt mask */
        if(KT(0xa96,cpu.d[0]&0xff,0xa98)){K(0xa9a);w16(cpu.a[7],r16(cpu.a[7])|0x300);K(0xa9e);}
        else{K(0xaa0);w16(cpu.a[7],r16(cpu.a[7])&0x7c7f);K(0xaa4);}
        rte();FLAGS_BACK();return;
    default:K_FAIL("unsupported trap",(u32)n);
    }
}
void punisher_kernel(void)
{
    u32 state,target;int slot,ran=0;
    K_KERNEL_BEGIN();
    K(0x884);SR=0x2000;setflags(0);
L888:K(0x888);RAMB[(u16)(A5-0x2ff8)]=0;
    K(0x88c);cpu.a[0]=A5-0x3200;
    K(0x890);setw(&cpu.d[0],0xf);
L894:K(0x894);SR=0x2600;
    if(KT(0x898,RAMB[(u16)(A5-0x24b8)],0x89c))goto L8b2;
    if(KT(0x8a0,RAMB[(u16)(A5-0x24b1)],0x8a4))goto L8b8;
    if(KT(0x8a8,RAMB[(u16)(A5-0x24e0)]&0x80,0x8ae))goto L8b8;
L8b2:if(KT(0x8b2,RAMB[(u16)(A5-0x2ff8)],0x8b6))goto L888;
L8b8:K(0x8b8);setw(&cpu.d[1],r16(cpu.a[0]));
    if(KT(0x8bc,(cpu.d[1]&0xffff)>=4,0x8c0))goto L924;
L8c2:K(0x8c2);SR=0x2000;
    K_WINDOW(0x8c6);
    K(0x8c6);cpu.a[0]+=0x20;
    K(0x8ca);setw(&cpu.d[0],cpu.d[0]-1);if((cpu.d[0]&0xffff)!=0xffff)goto L894;
    K_PASS(ran);ran=0;
    if(KT(0x8ce,RAMB[(u16)(A5-0x24b8)],0x8d2))goto L888;
    if(KT(0x8d4,RAMB[(u16)(A5-0x24e0)]&0x80,0x8da))goto L8f0;
    if(KT(0x8de,!RAMB[(u16)(A5-0x24b1)],0x8e2))goto L888;
    if(KT(0x8e4,(s8)RAMB[(u16)(A5-0x24aa)]>2,0x8ea))goto L888;
    K(0x8ec);RAMB[(u16)(A5-0x24aa)]++;
L8f0:K(0x8f0);SR=0x2600;
    K(0x8f4);cpu.a[0]=A5-0x3200;
    K(0x8f8);setw(&cpu.d[0],0xf);
    do{
        if(KT(0x8fc,r16(cpu.a[0])==1,0x902)){
            K(0x906);w16(cpu.a[0]+2,r16(cpu.a[0]+2)-1);kz=!r16(cpu.a[0]+2);K(0x90a);
            if(kz){K(0x90e);w16(cpu.a[0],4);}
        }
        K(0x914);cpu.a[0]+=0x20;
        K(0x918);setw(&cpu.d[0],cpu.d[0]-1);
    }while((cpu.d[0]&0xffff)!=0xffff);
    K(0x91c);SR=0x2000;
    K(0x920);goto L888;
L924:ran=1;
    K(0x924);cpu.a[7]-=4;w32(cpu.a[7],0x8c2);
    K(0x928);cpu.a[7]-=2;w16(cpu.a[7],cpu.d[0]);
    K(0x92a);cpu.a[7]-=4;w32(cpu.a[7],cpu.a[0]);
    K(0x92c);w32(A5-0x3000,cpu.a[7]);
    K(0x930);w32(A5-0x2ffc,cpu.a[0]);
    state=cpu.d[1]&0xffff;
    if(state&3||state>0x10)K_FAIL("task state outside the dispatch table",state);
    K(0x934);cpu.a[1]=target=rom32(0x936+state);
    K(0x938);
    slot=(int)(((cpu.a[0]&0xffff)-((A5-0x3200)&0xffff))/0x20);
    if(slot<0||slot>15)K_FAIL("task pointer outside the table",cpu.a[0]);
    if(target==0x954||target==0x95a){
        if(target==0x954){K(0x954);w16(cpu.a[0],8);}
        K(0x95a);cpu.a[7]-=4;w32(cpu.a[7],r32(cpu.a[0]+6));
        K(0x95e);cpu.a[7]-=2;K_COPY16SR(cpu.a[7],cpu.a[0]+4);
        K(0x962);cpu.a[1]=r32(cpu.a[0]+10);
        K(0x966);usp=cpu.a[1];
        K(0x968);{u32 pc=r32(cpu.a[7]+2);rte();if(SR&0x2000)K_FAIL("task resumed in supervisor mode",pc);k_enter(slot,pc,0);}
    }else if(target==0x96a){
        K(0x96a);w16(cpu.a[0],8);
        K(0x970);cpu.a[1]=r32(cpu.a[0]+6);
        K(0x974);setw(&cpu.d[0],cpu.d[0]*2);K(0x976);setw(&cpu.d[0],cpu.d[0]*2);
        K(0x978);cpu.a[4]=rom32(0x984+(u32)(s16)cpu.d[0]);
        K(0x97c);usp=cpu.a[4];
        K(0x97e);ssp=cpu.a[7];cpu.a[7]=usp;SR=0;setflags(0);
        K(0x982);k_enter(slot,cpu.a[1],1);
    }else if(target!=0x94a)K_FAIL("unexpected dispatch target",target);
    /* 94A: back from a task (trap 1, 3 or 4) or a held slot. */
    K(0x94a);cpu.a[7]=r32(A5-0x3000);
    K(0x94e);cpu.a[0]=r32(cpu.a[7]);cpu.a[7]+=4;
    K(0x950);setw(&cpu.d[0],r16(cpu.a[7]));cpu.a[7]+=2;
    K(0x952);target=r32(cpu.a[7]);cpu.a[7]+=4;
    if(target!=0x8c2)K_FAIL("scanner return address changed",target);
    goto L8c2;
}
