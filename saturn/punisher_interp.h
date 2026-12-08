/* 68000 interpreter for the functions that are not carried as translated code.
 *
 * Included at the end of the translated source, so it uses the same register
 * block (R), memory macros and doors as the translated functions, on the PC
 * host check and on the console alike.
 *
 * punisher_interp(pc) behaves like a translated function entered at pc:
 * it returns to its C caller when the 68000 code returns past the stack
 * level it was entered with, leaving the continuation in
 * punisher_lift_return_pc. Inside, calls between interpreted routines are
 * flat (no C recursion); a call to a translated function runs it natively.
 * The condition codes live in R->cc* all the time. */
extern int f_dispatch_try(u32);
#define I_DEPTH 24u
#if defined(HOST)&&!defined(NOPOISON)
static u32 i_flag(u32 f,u32 at){if(f==CCPOISON){f_flagpoison(at);return 0;}return f!=0;}
#else
#define i_flag(f,at) ((u32)((f)!=0))
#endif
#ifdef HOST
#define I_OP16(a) ((u32)be16r(PB(a)))
#define i_r8(a) ((u32)RD8(a))
#define i_r16(a) ((u32)RD16(a))
#define i_r32(a) ((u32)RD32(a))
#define i_w8(a,v) WR8(a,v)
#define i_w16(a,v) WR16(a,v)
#define i_w32(a,v) WR32(a,v)
#else
/* Any access may reach the board: the interpreter does not know its sites. */
#define I_OP16(a) ((u32)*PA(volatile u16,(u32)(a)))
static u32 i_r8(u32 a){return IO_PAGE(a)?(IOR8(a&0xffffffu)&0xffu):(u32)RD8(a);}
static u32 i_r16(u32 a){return IO_PAGE(a)?(IOR16(a&0xffffffu)&0xffffu):(u32)RD16(a);}
static u32 i_r32(u32 a){if(IO_PAGE(a)){u32 h=IOR16(a&0xffffffu)&0xffffu;return (h<<16)|(IOR16((a+2u)&0xffffffu)&0xffffu);}return RD32(a);}
static void i_w8(u32 a,u32 v){if(IO_PAGE(a))IOW8(a&0xffffffu,v&0xffu);else WR8(a,(u8)v);}
static void i_w16(u32 a,u32 v){if(IO_PAGE(a))IOW16(a&0xffffffu,v&0xffffu);else WR16(a,(u16)v);}
static void i_w32(u32 a,u32 v){if(IO_PAGE(a)){IOW16(a&0xffffffu,v>>16);IOW16((a+2u)&0xffffffu,v&0xffffu);}else WR32(a,v);}
#endif
static u32 i_rd(u32 a,u32 size){return size==1u?i_r8(a):size==2u?i_r16(a):i_r32(a);}
static void i_wr(u32 a,u32 size,u32 v){if(size==1u)i_w8(a,v&0xffu);else if(size==2u)i_w16(a,v&0xffffu);else i_w32(a,v);}
static u32 i_ext(u32 *pc){u32 v=I_OP16(*pc);*pc+=2u;return v;}
static u32 i_imm(u32 size,u32 *pc){u32 v=i_ext(pc);if(size==1u)return v&0xffu;if(size==4u){v<<=16;v|=i_ext(pc);}return v;}
static u32 i_index(u32 base,u32 e)
{
    u32 x=(e&0x8000u)?R->a[(e>>12)&7u]:R->d[(e>>12)&7u];
    if(!(e&0x800u))x=(u32)(s32)(s16)x;
    return base+(u32)(s32)(s8)e+x;
}
static u32 i_step(u32 reg,u32 size){return (reg==7u&&size==1u)?2u:size;}
/* Address of a memory operand (modes 2..7). Immediate data: its address in the instruction. */
static u32 i_ea(u32 mode,u32 reg,u32 size,u32 *pc)
{
    u32 a,*A=&R->a[reg];
    switch(mode){
    case 2:return *A;
    case 3:a=*A;*A=a+i_step(reg,size);return a;
    case 4:*A-=i_step(reg,size);return *A;
    case 5:return *A+(u32)(s32)(s16)i_ext(pc);
    case 6:a=i_ext(pc);return i_index(*A,a);
    default:
        switch(reg){
        case 0:return (u32)(s32)(s16)i_ext(pc);
        case 1:a=i_ext(pc)<<16;a|=i_ext(pc);return a;
        case 2:a=*pc;return a+(u32)(s32)(s16)i_ext(pc);
        case 3:{u32 base=*pc;a=i_ext(pc);return i_index(base,a);}
        default:a=*pc;*pc+=size==4u?4u:2u;return size==1u?a+1u:a;
        }
    }
}
static u32 i_mask(u32 size){return size==1u?0xffu:size==2u?0xffffu:0xffffffffu;}
static u32 i_get(u32 mode,u32 reg,u32 size,u32 *pc,u32 *ea)
{
    if(mode==0u)return R->d[reg]&i_mask(size);
    if(mode==1u)return R->a[reg]&i_mask(size);
    *ea=i_ea(mode,reg,size,pc);return i_rd(*ea,size);
}
static void i_setd(u32 reg,u32 size,u32 v){u32 m=i_mask(size);R->d[reg]=(R->d[reg]&~m)|(v&m);}
static void i_put(u32 mode,u32 reg,u32 size,u32 ea,u32 v)
{
    if(mode==0u)i_setd(reg,size,v);else if(mode==1u)R->a[reg]=v;else i_wr(ea,size,v);
}
static void i_nz(u32 v,u32 size){R->ccz=!(v&i_mask(size));R->ccn=(v>>(size*8u-1u))&1u;}
static void i_log(u32 v,u32 size){i_nz(v,size);R->ccc=0;R->ccv=0;}
/* how: 1 X follows C; 2 Z is only cleared (ADDX, SUBX, NEGX). Operands already masked. */
static u32 i_addf(u32 o,u32 s,u32 cin,u32 size,u32 how)
{
    u32 sh=size*8u-1u,v=(o+s+cin)&i_mask(size),c=cin?v<=o:v<o;
    if(how&2u){if(v)R->ccz=0;}else R->ccz=!v;
    R->ccn=v>>sh;R->ccv=((o^v)&(s^v))>>sh;R->ccc=c;if(how&1u)R->ccx=c;
    return v;
}
static u32 i_subf(u32 o,u32 s,u32 cin,u32 size,u32 how)
{
    u32 sh=size*8u-1u,v=(o-s-cin)&i_mask(size),c=cin?o<=s:o<s;
    if(how&2u){if(v)R->ccz=0;}else R->ccz=!v;
    R->ccn=v>>sh;R->ccv=((o^s)&(o^v))>>sh;R->ccc=c;if(how&1u)R->ccx=c;
    return v;
}
static int i_cond(u32 cc,u32 at)
{
#define I_Z i_flag(R->ccz,at)
#define I_N i_flag(R->ccn,at)
#define I_C i_flag(R->ccc,at)
#define I_V i_flag(R->ccv,at)
    switch(cc){
    case 0:return 1;
    case 1:return 0;
    case 2:return !I_C&&!I_Z;
    case 3:return I_C||I_Z;
    case 4:return !I_C;
    case 5:return (int)I_C;
    case 6:return !I_Z;
    case 7:return (int)I_Z;
    case 8:return !I_V;
    case 9:return (int)I_V;
    case 10:return !I_N;
    case 11:return (int)I_N;
    case 12:return I_N==I_V;
    case 13:return I_N!=I_V;
    case 14:return !I_Z&&I_N==I_V;
    default:return I_Z||I_N!=I_V;
    }
}
/* type: 0 arithmetic, 1 logical, 2 rotate through X, 3 rotate. */
static u32 i_shift(u32 type,u32 left,u32 o,u32 n,u32 size,u32 at)
{
    u32 bits=size*8u,m=i_mask(size),v=o,c=0,ov=0,top=o>>(bits-1u);
    if(type==2u){
        int x=(int)i_flag(R->ccx,at);
        v=f_roxl(o,(int)n,left?(int)bits:-(int)bits,&x);
        R->ccx=(u32)x;i_nz(v,size);R->ccv=0;R->ccc=(u32)x;return v;
    }
    if(type==3u){
        u32 r=n%bits;
        if(left){if(r)v=((o<<r)|(o>>(bits-r)))&m;c=n?v&1u:0u;}
        else{if(r)v=((o>>r)|(o<<(bits-r)))&m;c=n?v>>(bits-1u):0u;}
        i_nz(v,size);R->ccv=0;R->ccc=c;return v;
    }
    if(left){
        v=n>=bits?0u:(o<<n)&m;
        c=(n&&n<=bits)?(o>>(bits-n))&1u:0u;
        if(type==0u&&n){
            if(n>=bits)ov=o!=0u;
            else{u32 high=m&~(m>>(n+1u));ov=(o&high)!=0u&&(o&high)!=high;}
        }
    }else if(type==1u){
        v=n>=bits?0u:o>>n;
        c=(n&&n<=bits)?(o>>(n-1u))&1u:0u;
    }else{
        u32 k=n>bits-1u?bits-1u:n;
        v=o>>k;if(top&&k)v|=m&~(m>>k);
        c=n?(n<bits?(o>>(n-1u))&1u:top):0u;
    }
    i_nz(v,size);R->ccv=ov;R->ccc=c;if(n)R->ccx=c;
    return v;
}
static void i_ccr_set(u32 v){R->ccc=v&1u;R->ccv=(v>>1)&1u;R->ccz=(v>>2)&1u;R->ccn=(v>>3)&1u;R->ccx=(v>>4)&1u;}
/* kind: 0 OR, 1 AND, 5 EOR with the low five bits of v. A flag is read only when the result depends on it. */
static void i_ccr_op(u32 kind,u32 v,u32 at)
{
    u32 *flag[5],i;
    flag[0]=&R->ccc;flag[1]=&R->ccv;flag[2]=&R->ccz;flag[3]=&R->ccn;flag[4]=&R->ccx;
    for(i=0;i<5u;i++){
        u32 bit=(v>>i)&1u;
        if(kind==0u){if(bit)*flag[i]=1;}
        else if(kind==1u){if(!bit)*flag[i]=0;}
        else if(bit)*flag[i]=!i_flag(*flag[i],at);
    }
}
#ifdef PUNISHER_INTERP_NOTE              /* PC tool: which addresses the interpreter runs (punisher_host.c, PUNISHER_INTERP_OUT) */
void punisher_interp_note(u32 at);
#define I_NOTE(a) punisher_interp_note(a)
#else
#define I_NOTE(a) ((void)0)
#endif
void punisher_interp(u32 pc)
{
    static const u8 SIZE[4]={1,2,4,0};
    u32 shadow[I_DEPTH],depth=0,sp0=R->a[7];
#ifndef PUNISHER_INTERP_NOTE_ALL
    I_NOTE(pc);                          /* entries only: cheap enough not to change the timing much */
#endif
    for(;;){
        u32 at=pc,op,mode,reg,size,ea=0,v,s,o,k,dr,target;
        if(pc==0x884u){punisher_kernel();return;}
        P(at);
#ifdef PUNISHER_INTERP_NOTE_ALL
        I_NOTE(at);
#endif
        op=I_OP16(pc);pc+=2u;mode=(op>>3)&7u;reg=op&7u;dr=(op>>9)&7u;k=(op>>6)&7u;size=SIZE[k&3u];
        switch(op>>12){
        case 0:
            if(op&0x100u){
                if(mode==1u){                          /* MOVEP */
                    u32 a=R->a[reg]+(u32)(s32)(s16)i_ext(&pc),d=R->d[dr];
                    if(k==4u){v=i_r8(a)<<8;v|=i_r8(a+2u);i_setd(dr,2,v);}
                    else if(k==5u){v=i_r8(a)<<24;v|=i_r8(a+2u)<<16;v|=i_r8(a+4u)<<8;v|=i_r8(a+6u);R->d[dr]=v;}
                    else if(k==6u){i_w8(a,(d>>8)&0xffu);i_w8(a+2u,d&0xffu);}
                    else{i_w8(a,d>>24);i_w8(a+2u,(d>>16)&0xffu);i_w8(a+4u,(d>>8)&0xffu);i_w8(a+6u,d&0xffu);}
                    continue;
                }
                s=R->d[dr];goto bit;
            }
            if(dr==4u){s=i_ext(&pc);goto bit;}
            if(!size||dr==7u)goto bad;
            if((op&0x3fu)==0x3cu){                     /* to CCR (byte) or SR (word) */
                if(dr!=0u&&dr!=1u&&dr!=5u)goto bad;
                s=i_ext(&pc);
                if(size==1u)i_ccr_op(dr,s,at);
                else if(size==2u){if(dr==0u)punisher_sr_or(s);else if(dr==1u)punisher_sr_and(s);else punisher_sr_eor(s);}
                else goto bad;
                continue;
            }
            s=i_imm(size,&pc);o=i_get(mode,reg,size,&pc,&ea);
            if(dr==0u){v=o|s;i_log(v,size);}
            else if(dr==1u){v=o&s;i_log(v,size);}
            else if(dr==2u)v=i_subf(o,s,0,size,1);
            else if(dr==3u)v=i_addf(o,s,0,size,1);
            else if(dr==5u){v=o^s;i_log(v,size);}
            else{i_subf(o,s,0,size,0);continue;}       /* CMPI */
            i_put(mode,reg,size,ea,v);continue;
        bit:
            k&=3u;                                     /* 0 BTST 1 BCHG 2 BCLR 3 BSET */
            if(mode==0u){
                s&=31u;o=R->d[reg];R->ccz=!((o>>s)&1u);
                if(k==1u)o^=1u<<s;else if(k==2u)o&=~(1u<<s);else if(k==3u)o|=1u<<s;
                if(k)R->d[reg]=o;
            }else{
                if(mode==1u)goto bad;
                s&=7u;ea=i_ea(mode,reg,1,&pc);o=i_r8(ea);R->ccz=!((o>>s)&1u);
                if(k==1u)o^=1u<<s;else if(k==2u)o&=~(1u<<s);else if(k==3u)o|=1u<<s;
                if(k)i_w8(ea,o&0xffu);
            }
            continue;
        case 1:case 2:case 3:                          /* MOVE, MOVEA */
            size=(op>>12)==1u?1u:(op>>12)==3u?2u:4u;
            v=i_get(mode,reg,size,&pc,&ea);
            if(k==1u){R->a[dr]=size==2u?(u32)(s32)(s16)v:v;continue;}
            if(k==0u)i_setd(dr,size,v);else i_wr(i_ea(k,dr,size,&pc),size,v);
            i_log(v,size);continue;
        case 4:
            if(op==0x4e75u){s=R->a[7];v=i_r32(s);R->a[7]=s+4u;goto returned;}       /* RTS */
            if(op==0x4e71u||op==0x4e70u)continue;                                    /* NOP, RESET */
            if(op==0x4e73u)return;                                                   /* RTE: the interrupt entry unstacks */
            if(op==0x4e72u){s=i_ext(&pc);punisher_stop(s,pc);continue;}
            if((op&0xfff0u)==0x4e40u){punisher_trap((int)(op&15u),pc);continue;}
            if((op&0xfff8u)==0x4e50u){R->a[7]-=4u;i_w32(R->a[7],R->a[reg]);R->a[reg]=R->a[7];R->a[7]+=(u32)(s32)(s16)i_ext(&pc);continue;}
            if((op&0xfff8u)==0x4e58u){R->a[7]=R->a[reg];v=i_r32(R->a[7]);R->a[7]+=4u;R->a[reg]=v;continue;}
            if((op&0xfff0u)==0x4e60u){f_sysreg();continue;}                          /* MOVE USP */
            if((op&0xffc0u)==0x4e80u){if(mode<2u||mode==3u||mode==4u)goto bad;target=i_ea(mode,reg,4,&pc);goto call;}
            if((op&0xffc0u)==0x4ec0u){
                if(mode<2u||mode==3u||mode==4u)goto bad;
                target=i_ea(mode,reg,4,&pc);
                /* A jump may leave for translated code; it then ends like a return of that code. */
                if(f_dispatch_try(target)){s=R->a[7]-4u;v=punisher_lift_return_pc;goto returned;}
                pc=target;continue;
            }
            if((op&0xf1c0u)==0x41c0u){if(mode<2u||mode==3u||mode==4u)goto bad;R->a[dr]=i_ea(mode,reg,4,&pc);continue;}   /* LEA */
            if((op&0xffc0u)==0x40c0u){                                               /* MOVE SR,ea */
                v=punisher_sr_read();
                if(mode==0u)i_setd(reg,2,v);else{if(mode==1u)goto bad;i_w16(i_ea(mode,reg,2,&pc),v);}
                continue;
            }
            if((op&0xffc0u)==0x44c0u){i_ccr_set(i_get(mode,reg,2,&pc,&ea));continue;}
            if((op&0xffc0u)==0x46c0u){v=i_get(mode,reg,2,&pc,&ea);punisher_sr_write(v);continue;}
            if((op&0xff00u)==0x4000u&&size){o=i_get(mode,reg,size,&pc,&ea);v=i_subf(0,o,i_flag(R->ccx,at),size,3);i_put(mode,reg,size,ea,v);continue;}
            if((op&0xff00u)==0x4200u&&size){i_get(mode,reg,size,&pc,&ea);i_put(mode,reg,size,ea,0);R->ccz=1;R->ccn=0;R->ccc=0;R->ccv=0;continue;}
            if((op&0xff00u)==0x4400u&&size){o=i_get(mode,reg,size,&pc,&ea);v=i_subf(0,o,0,size,1);i_put(mode,reg,size,ea,v);continue;}
            if((op&0xff00u)==0x4600u&&size){v=~i_get(mode,reg,size,&pc,&ea)&i_mask(size);i_put(mode,reg,size,ea,v);i_log(v,size);continue;}
            if((op&0xfff8u)==0x4840u){v=R->d[reg];v=(v<<16)|(v>>16);R->d[reg]=v;i_log(v,4);continue;}                     /* SWAP */
            if((op&0xffc0u)==0x4840u){if(mode<2u||mode==3u||mode==4u)goto bad;v=i_ea(mode,reg,4,&pc);R->a[7]-=4u;i_w32(R->a[7],v);continue;}   /* PEA */
            if((op&0xfff8u)==0x4880u){v=(u32)(s32)(s8)R->d[reg];i_setd(reg,2,v);i_log(v,2);continue;}                      /* EXT.W */
            if((op&0xfff8u)==0x48c0u){v=(u32)(s32)(s16)R->d[reg];R->d[reg]=v;i_log(v,4);continue;}                        /* EXT.L */
            if((op&0xfb80u)==0x4880u){                                               /* MOVEM */
                u32 list=i_ext(&pc),i,*r=&R->d[0],step=(op&0x40u)?4u:2u;
                if(!(op&0x400u)){                      /* registers to memory */
                    if(mode==4u){
                        u32 p=R->a[reg];
                        for(i=0;i<16u;i++)if(list&(1u<<i)){p-=step;i_wr(p,step,r[15u-i]);}   /* the register itself: its value before */
                        R->a[reg]=p;
                    }else{
                        u32 p;
                        if(mode<2u||mode==3u)goto bad;
                        p=i_ea(mode,reg,4,&pc);
                        for(i=0;i<16u;i++)if(list&(1u<<i)){i_wr(p,step,r[i]);p+=step;}
                    }
                }else{
                    u32 p;
                    if(mode<2u||mode==4u)goto bad;
                    p=mode==3u?R->a[reg]:i_ea(mode,reg,4,&pc);
                    for(i=0;i<16u;i++)if(list&(1u<<i)){v=i_rd(p,step);r[i]=step==2u?(u32)(s32)(s16)v:v;p+=step;}
                    if(mode==3u)R->a[reg]=p;
                }
                continue;
            }
            if((op&0xffc0u)==0x4ac0u){if(op==0x4afcu)goto bad;v=i_get(mode,reg,1,&pc,&ea);i_log(v,1);i_put(mode,reg,1,ea,v|0x80u);continue;}   /* TAS */
            if((op&0xff00u)==0x4a00u&&size){v=i_get(mode,reg,size,&pc,&ea);i_log(v,size);continue;}                         /* TST */
            goto bad;                                  /* CHK, NBCD, TRAPV, RTR, ILLEGAL */
        case 5:
            if(!size){
                u32 cc=(op>>8)&15u;
                if(mode==1u){                          /* DBcc */
                    u32 base=pc,d=(u32)(s32)(s16)i_ext(&pc);
                    if(!i_cond(cc,at)){v=(R->d[reg]-1u)&0xffffu;i_setd(reg,2,v);if(v!=0xffffu)pc=base+d;}
                    continue;
                }
                v=i_cond(cc,at)?0xffu:0u;              /* Scc: the 68000 reads before it writes */
                if(mode==0u)i_setd(reg,1,v);else{ea=i_ea(mode,reg,1,&pc);i_r8(ea);i_w8(ea,v);}
                continue;
            }
            s=dr?dr:8u;
            if(mode==1u){if(op&0x100u)R->a[reg]-=s;else R->a[reg]+=s;continue;}
            o=i_get(mode,reg,size,&pc,&ea);
            v=(op&0x100u)?i_subf(o,s,0,size,1):i_addf(o,s,0,size,1);
            i_put(mode,reg,size,ea,v);continue;
        case 6:{
            u32 cc=(op>>8)&15u,base=pc,d=(u32)(s32)(s8)op;
            if(!(op&0xffu))d=(u32)(s32)(s16)i_ext(&pc);
            if(cc==1u){target=base+d;goto call;}       /* BSR */
            if(cc==0u||i_cond(cc,at))pc=base+d;
            continue;}
        case 7:
            if(op&0x100u)goto bad;
            v=(u32)(s32)(s8)op;R->d[dr]=v;i_log(v,4);continue;
        case 8:case 12:
            if(k==3u||k==7u){
                s=i_get(mode,reg,2,&pc,&ea);
                if((op>>12)==12u){                     /* MULU, MULS */
                    v=k==3u?(u32)(u16)R->d[dr]*(u32)(u16)s:(u32)((s32)(s16)R->d[dr]*(s32)(s16)s);
                    R->d[dr]=v;i_log(v,4);
                }else{                                 /* DIVU, DIVS */
                    int ov=0;
                    v=k==3u?f_divu(R->d[dr],s,&ov):f_divs(R->d[dr],s,&ov);
                    R->d[dr]=v;R->ccv=(u32)ov;R->ccc=0;
                    if(!ov){R->ccz=!(v&0xffffu);R->ccn=(v>>15)&1u;}
                }
                continue;
            }
            if((op&0x1f0u)==0x100u){                   /* ABCD, SBCD */
                int x;
                if(mode==0u){s=R->d[reg]&0xffu;o=R->d[dr]&0xffu;}
                else{R->a[reg]-=i_step(reg,1);R->a[dr]-=i_step(dr,1);ea=R->a[dr];o=i_r8(ea);s=i_r8(R->a[reg]);}
                x=(int)i_flag(R->ccx,at);
                v=(op>>12)==12u?f_abcd(o,s,&x):f_sbcd(o,s,&x);
                if(mode==0u)i_setd(dr,1,v);else i_w8(ea,v&0xffu);
                if(v&0xffu)R->ccz=0;
                R->ccx=(u32)x;R->ccc=(u32)x;continue;
            }
            if((op>>12)==12u&&(op&0x130u)==0x100u){    /* EXG */
                u32 *x,*y;
                if((op&0xf8u)==0x40u){x=&R->d[dr];y=&R->d[reg];}
                else if((op&0xf8u)==0x48u){x=&R->a[dr];y=&R->a[reg];}
                else if((op&0xf8u)==0x88u){x=&R->d[dr];y=&R->a[reg];}
                else goto bad;
                v=*x;*x=*y;*y=v;continue;
            }
            if(k<3u){
                s=i_get(mode,reg,size,&pc,&ea);o=R->d[dr]&i_mask(size);
                v=(op>>12)==12u?o&s:o|s;i_setd(dr,size,v);
            }else{
                if(mode<2u)goto bad;
                o=i_get(mode,reg,size,&pc,&ea);s=R->d[dr]&i_mask(size);
                v=(op>>12)==12u?o&s:o|s;i_wr(ea,size,v);
            }
            i_log(v,size);continue;
        case 9:case 13:{
            u32 add=(op>>12)==13u;
            if(k==3u||k==7u){                          /* ADDA, SUBA */
                s=i_get(mode,reg,k==3u?2u:4u,&pc,&ea);if(k==3u)s=(u32)(s32)(s16)s;
                if(add)R->a[dr]+=s;else R->a[dr]-=s;
                continue;
            }
            if(k>=4u&&mode<2u){                        /* ADDX, SUBX */
                u32 x;
                if(mode==0u){s=R->d[reg]&i_mask(size);o=R->d[dr]&i_mask(size);}
                else{R->a[reg]-=i_step(reg,size);s=i_rd(R->a[reg],size);R->a[dr]-=i_step(dr,size);ea=R->a[dr];o=i_rd(ea,size);}
                x=i_flag(R->ccx,at);
                v=add?i_addf(o,s,x,size,3):i_subf(o,s,x,size,3);
                if(mode==0u)i_setd(dr,size,v);else i_wr(ea,size,v);
                continue;
            }
            if(k<3u){
                s=i_get(mode,reg,size,&pc,&ea);o=R->d[dr]&i_mask(size);
                v=add?i_addf(o,s,0,size,1):i_subf(o,s,0,size,1);i_setd(dr,size,v);
            }else{
                o=i_get(mode,reg,size,&pc,&ea);s=R->d[dr]&i_mask(size);
                v=add?i_addf(o,s,0,size,1):i_subf(o,s,0,size,1);i_wr(ea,size,v);
            }
            continue;}
        case 11:
            if(k==3u||k==7u){                          /* CMPA */
                s=i_get(mode,reg,k==3u?2u:4u,&pc,&ea);if(k==3u)s=(u32)(s32)(s16)s;
                i_subf(R->a[dr],s,0,4,0);continue;
            }
            if(k<3u){s=i_get(mode,reg,size,&pc,&ea);i_subf(R->d[dr]&i_mask(size),s,0,size,0);continue;}
            if(mode==1u){                              /* CMPM */
                s=i_rd(R->a[reg],size);R->a[reg]+=i_step(reg,size);
                o=i_rd(R->a[dr],size);R->a[dr]+=i_step(dr,size);
                i_subf(o,s,0,size,0);continue;
            }
            o=i_get(mode,reg,size,&pc,&ea);v=o^(R->d[dr]&i_mask(size));     /* EOR */
            i_put(mode,reg,size,ea,v);i_log(v,size);continue;
        case 14:
            if(!size){                                 /* memory: one bit, word */
                if(mode<2u||(op&0x800u))goto bad;
                ea=i_ea(mode,reg,2,&pc);o=i_r16(ea);
                v=i_shift(dr&3u,op&0x100u,o,1,2,at);i_w16(ea,v);
            }else{
                u32 n=(op&0x20u)?R->d[dr]&63u:(dr?dr:8u);
                o=R->d[reg]&i_mask(size);
                v=i_shift(mode&3u,op&0x100u,o,n,size,at);i_setd(reg,size,v);
            }
            continue;
        default:goto bad;
        }
    call:
        /* JSR/BSR to target; pc is the instruction after it. */
        R->a[7]-=4u;i_w32(R->a[7],pc);s=R->a[7];
        if(f_dispatch_try(target)||(depth==I_DEPTH&&(punisher_interp(target),1))){
            /* Native callee: it ended with an RTS (or an unwind) that left A7 above the slot it took. */
            v=punisher_lift_return_pc;
            if(R->a[7]==s+4u){pc=v;continue;}
            s=R->a[7]-4u;goto returned;
        }
        shadow[depth++]=s;pc=target;continue;
    returned:
        /* An RTS took the long at s and continues at v. Frames below s are gone. */
        while(depth&&shadow[depth-1u]<s)depth--;
        if(depth&&shadow[depth-1u]==s){depth--;pc=v;continue;}
        if(!depth&&s-sp0<0x80000000u){punisher_lift_return_pc=v;return;}   /* past the entry level: the C caller's return */
        pc=v;continue;                                 /* an address the code pushed itself */
    bad:
        f_unhandled(at);return;
    }
}
