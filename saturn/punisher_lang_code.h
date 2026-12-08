/* LANGUAGE (punisher_lang.h, analysis/avance_106.md): the three routines of the ending text of the regional block as
 * the Spanish and the Japanese versions of the game have them. Included at the end of the translated code; the
 * translated routines of the World program (adcee typed text, addce start of the rolling text, ade0c one step of it)
 * come here when the language byte of the program in memory (b948d) is the Spanish or the Japanese one.
 *
 * The World program has the texts (tables be744 Spanish, bc076 Japanese) and the letters; what its own routines lack
 * is the Spanish accents and inverted marks (# + & % before a letter), the Spanish line pitch of 24 rows, and the
 * Japanese texts made of 16-bit cell codes two cells wide. Registers are used as the routines of the game use them. */
#define LG_D(n) (R->d[n])
#define LG_A(n) (R->a[n])
#define LG_W(r) ((u16)(r))
#define LG_SW(r,v) ((r)=((r)&0xffff0000u)|(u16)(v))
#define LG_SB(r,v) ((r)=((r)&0xffffff00u)|(u8)(v))
#define D0 LG_D(0)
#define D1 LG_D(1)
#define D2 LG_D(2)
#define D3 LG_D(3)
#define D4 LG_D(4)
#define D5 LG_D(5)
#define D6 LG_D(6)
#define A0 LG_A(0)
#define A1 LG_A(1)
#define A2 LG_A(2)
#define A3 LG_A(3)
#define A5 LG_A(5)
#define LG_FLAGS() (R->ccz=0,R->ccn=0,R->ccc=0,R->ccv=0,R->ccx=0)
#define LG_WAIT(n,ret) do{LG_SW(D0,n);LG_FLAGS();punisher_push(ret);f_a06();}while(0)   /* move.w #n,d0 / jsr a06 */
#define LG_RTS() do{punisher_rts();LG_FLAGS();return;}while(0)
#define LG_PUT4(p,a,b,c,d) do{WR16((p),(u16)(a));WR16((p)+2u,(u16)(b));WR16((p)+4u,(u16)(c));WR16((p)+6u,(u16)(d));}while(0)
#define LG_SPANISH (RD8(0xb948du)==8u)   /* the language byte (tools/punisher_lang_sites.py) */
#define LG_GLYPH() do{LG_SW(D0,LG_W(D0)+LG_W(D0));LG_SW(D0,RD16(A2+(u32)(s32)(s16)D0));LG_SW(D2,D0);LG_SW(D2,LG_W(D2)+0x10u);}while(0)
#define LG_TURN(r) do{(r)^=0x2000u;LG_SB(r,(u8)(r)&0x80u);}while(0)   /* bchg #13 / andi.b #$80: the same row at the other half of the map */
unsigned char punisher_lang_fit;   /* punisher_lang.h: the rolling text two cells further left, inside 352 pixels (its lines are up to 44 cells) */
#define LG_ROLL_COLUMN (punisher_lang_fit?0x100u:0x200u)
static const u16 lang_digit_es[10]={0x14c,0x14d,0x14e,0x14f,0x1c0,0x1c1,0x1c2,0x1c3,0x1c4,0x1c5};   /* as World addba */
static const u16 lang_digit_ja[10]={0x262,0x1e0,0x1e2,0x1e4,0x1e6,0x1e8,0x1ea,0x1ec,0x1ee,0x260};

static void lang_count(void)      /* the number shown for @: FF5BA2 - 1 in decimal, kept at FF5BF0 */
{
    LG_SW(D0,RD16(A5-9310));LG_SW(D0,LG_W(D0)-1u);
    LG_FLAGS();punisher_push(0xadcfau);f_4650();
    WR32(A5-9232,D0);
}

static void lang_typed_es(void)
{
    lang_count();
    A0=0xbe744u;LG_SW(D0,0xc8u);A0+=(u32)(s32)(s16)RD16(A0+(u32)(s32)(s16)D0);
line:
    D0=0;D1=0;LG_SB(D0,RD8(A0));A0++;LG_SB(D1,RD8(A0));A0++;
    LG_SW(D0,LG_W(D0)<<7);LG_SW(D1,LG_W(D1)+LG_W(D1));LG_SW(D1,LG_W(D1)+LG_W(D1));LG_SW(D0,LG_W(D0)+LG_W(D1));
    A1=0x90a008u;A1+=(u32)(s32)(s16)D0;
    A2=0x3c96u;D1=0;LG_SB(D1,RD8(A0));A0++;
next:
    D0=0;LG_SB(D0,RD8(A0));A0++;
    switch((u8)D0){
    case 0xff:LG_RTS();
    case 0x2f:goto line;
    case 0x40:goto number;
    case 0x23:      /* #: the next letter upside down */
        LG_SB(D0,RD8(A0));A0++;LG_GLYPH();LG_SW(D3,D1);LG_SW(D3,LG_W(D3)|0x60u);
        LG_PUT4(A1,D2,D3,D0,D3);A1+=8;
        LG_WAIT(3,0xadd66u);A1+=0x78u;goto next;
    case 0x26:      /* &: tilde over the next letter */
        LG_SB(D0,RD8(A0));A0++;LG_GLYPH();LG_SW(D3,D1);LG_SW(D3,LG_W(D3)|0x60u);
        WR16(A1-4u,0x7e);WR16(A1-2u,(u16)D3);break;
    case 0x25:      /* %: dieresis */
        LG_SB(D0,RD8(A0));A0++;LG_GLYPH();LG_SW(D3,D1);LG_SW(D3,LG_W(D3)|0x40u);
        WR16(A1-4u,0x22);WR16(A1-2u,(u16)D3);break;
    case 0x2b:      /* +: acute accent */
        LG_SB(D0,RD8(A0));A0++;LG_GLYPH();LG_SW(D3,D1);LG_SW(D3,LG_W(D3)|0x40u);
        WR16(A1-4u,0x60);WR16(A1-2u,(u16)D3);break;
    default:
        LG_GLYPH();break;
    }
    LG_PUT4(A1,D0,D1,D2,D1);A1+=8;
    LG_WAIT(3,0xadd66u);A1+=0x78u;goto next;
number:
    LG_SW(D6,7);D5=RD32(A5-9232);
    for(;;){
        D5=(D5<<4)|(D5>>28);LG_SW(D0,D5);LG_SW(D0,LG_W(D0)&0xfu);
        if(LG_W(D0))break;
        LG_SW(D6,LG_W(D6)-1u);if(LG_W(D6)==0xffffu)break;
    }
    for(;;){
        LG_SW(D0,LG_W(D0)+LG_W(D0));LG_SW(D0,lang_digit_es[(LG_W(D0)>>1)%10u]);LG_SW(D2,D0);LG_SW(D2,LG_W(D2)+0x10u);
        LG_PUT4(A1,D0,D1,D2,D1);A1+=8;A1+=0x78u;
        LG_WAIT(3,0xaddb2u);
        LG_SW(D6,LG_W(D6)-1u);if(LG_W(D6)==0xffffu)break;
        D5=(D5<<4)|(D5>>28);LG_SW(D0,D5);LG_SW(D0,LG_W(D0)&0xfu);
    }
    goto next;
}

/* One character of a Japanese text at A1 (two columns of two cells; narrow ones take one column, the long ones
 * three); 883 and 9e5 are marks that go with the letter before. Returns with A1 past it. */
static void lang_cell_ja(void)
{
    u16 c=LG_W(D0);
    if(c==0x883u){
        LG_SW(D0,0x882u);LG_SW(D2,0x20u);LG_SW(D1,LG_W(D1)^0x40u);
        LG_PUT4(A1,D2,D1,D0,D1);A1+=8;LG_SW(D0,LG_W(D0)+1u);A1+=0x78u;
        LG_PUT4(A1,D2,D1,D0,D1);A1+=8;LG_SW(D1,LG_W(D1)^0x40u);A1+=0x78u;
        return;
    }
    if(c==0x9e5u){LG_PUT4(A1,0x20,D1,D0,D1);A1+=8;A1+=0x78u;return;}
    LG_SW(D2,D0);LG_SW(D2,LG_W(D2)+1u);LG_SW(D3,D2);LG_SW(D3,LG_W(D3)+0xfu);LG_SW(D4,D3);LG_SW(D4,LG_W(D4)+1u);
    LG_PUT4(A1,D0,D1,D3,D1);A1+=8;A1+=0x78u;
    if(c==0x144u||c==0x14au||c==0x264u||c==0x8eau||c==0x8ecu)return;
    LG_PUT4(A1,D2,D1,D4,D1);A1+=8;A1+=0x78u;
    if(c!=0x9a2u&&c!=0x9c2u)return;
    LG_SW(D2,LG_W(D2)+1u);LG_SW(D4,LG_W(D4)+1u);
    LG_PUT4(A1,D2,D1,D4,D1);A1+=8;A1+=0x78u;
}

static void lang_typed_ja(void)
{
    lang_count();
    A0=0xbc076u;LG_SW(D0,0xfau);
    if(RD8(A5-9411)==2u)LG_SW(D0,0x102u);       /* the text of Nick Fury's ending */
    A0+=(u32)(s32)(s16)RD16(A0+(u32)(s32)(s16)D0);
line:
    D0=0;D1=0;LG_SB(D0,RD8(A0));A0++;LG_SB(D1,RD8(A0));A0++;
    LG_SW(D0,LG_W(D0)<<7);LG_SW(D1,LG_W(D1)+LG_W(D1));LG_SW(D1,LG_W(D1)+LG_W(D1));LG_SW(D0,LG_W(D0)+LG_W(D1));
    A1=0x90a008u;A1+=(u32)(s32)(s16)D0;
    LG_SW(D1,RD16(A0));A0+=2;
wait:
    LG_WAIT(5,0xadd66u);
next:
    LG_SW(D0,RD16(A0));A0+=2;
    if(LG_W(D0)==0xffffu)LG_RTS();
    if(LG_W(D0)==0x2fu)goto line;
    if(LG_W(D0)==0x4000u){
        LG_SW(D6,7);D5=RD32(A5-9232);
        for(;;){
            D5=(D5<<4)|(D5>>28);LG_SW(D0,D5);LG_SW(D0,LG_W(D0)&0xfu);
            if(LG_W(D0))break;
            LG_SW(D6,LG_W(D6)-1u);if(LG_W(D6)==0xffffu)break;
        }
        for(;;){
            LG_SW(D0,LG_W(D0)+LG_W(D0));LG_SW(D0,lang_digit_ja[(LG_W(D0)>>1)%10u]);
            LG_SW(D2,D0);LG_SW(D2,LG_W(D2)+1u);LG_SW(D3,D2);LG_SW(D3,LG_W(D3)+0xfu);LG_SW(D4,D3);LG_SW(D4,LG_W(D4)+1u);
            LG_PUT4(A1,D0,D1,D3,D1);A1+=8;A1+=0x78u;
            LG_PUT4(A1,D2,D1,D4,D1);A1+=8;A1+=0x78u;
            LG_WAIT(5,0xaddb2u);
            LG_SW(D6,LG_W(D6)-1u);if(LG_W(D6)==0xffffu)break;
            D5=(D5<<4)|(D5>>28);LG_SW(D0,D5);LG_SW(D0,LG_W(D0)&0xfu);
        }
        goto next;
    }
    lang_cell_ja();
    goto wait;
}

void punisher_lang_adcee(void){if(LG_SPANISH)lang_typed_es();else lang_typed_ja();}

void punisher_lang_addce(void)    /* start of the rolling text; FF5B3D = 2: Nick Fury's */
{
    D0=0;WR32(A5-3398,D0);WR16(A5-9494,(u16)D0);WR16(A5-9490,(u16)D0);WR16(A5-8764,(u16)D0);WR16(A5-8772,0x10);
    if(LG_SPANISH){A0=0xbe744u;LG_SW(D0,0xc4u);if(RD8(A5-9411)==2u)LG_SW(D0,0xc6u);}
    else{A0=0xbc076u;LG_SW(D0,0xf8u);if(RD8(A5-9411)==2u)LG_SW(D0,0x104u);}
    A0+=(u32)(s32)(s16)RD16(A0+(u32)(s32)(s16)D0);
    WR32(A5-8770,A0);WR16(A5-8766,0);
    LG_RTS();
}

static void lang_roll_end(unsigned pitch)   /* the next line of the map, round its 128 rows */
{
    LG_SW(D0,RD16(A5-8766));LG_SW(D1,D0);LG_SW(D0,LG_W(D0)+pitch);
    LG_SB(D0,(u8)D0&0x7fu);LG_SB(D1,(u8)D1&0x7fu);
    if((s8)(u8)D0<(s8)(u8)D1)D0^=0x2000u;
    WR16(A5-8766,(u16)D0);
}

static void lang_roll_es(void)
{
    unsigned i;
    WR32(A5-3398,RD32(A5-3398)-0x7000u);WR16(A5-9490,RD16(A5-3398));
    LG_SW(D0,RD16(A5-9490));LG_SW(D0,LG_W(D0)-RD16(A5-8772));
    if((s16)LG_W(D0)>=(s16)0xffe8)LG_RTS();
    WR16(A5-8772,(u16)(RD16(A5-8772)-0x18u));
    A0=RD32(A5-8770);A1=0x908000u;A1+=(u32)(s32)(s16)RD16(A5-8766);
    D1=0x200000u;D0=A1;LG_SB(D0,(u8)D0&0x7fu);
    A2=A1;
    if((u8)D0==0x78u){
        for(i=0;i<48u;i++){WR32(A2,D1);WR32(A2+4u,D1);D2=A2;LG_TURN(D2);A3=D2;WR32(A3,D1);A2+=0x80u;}
    }else if((u8)D0==0x7cu){
        for(i=0;i<48u;i++){WR32(A2,D1);D2=A2;LG_TURN(D2);A3=D2;WR32(A3,D1);WR32(A3+4u,D1);A2+=0x80u;}
    }else{
        for(i=0;i<48u;i++){WR32(A2,D1);WR32(A2+4u,D1);WR32(A2+8u,D1);A2+=0x80u;}
    }
    D0=0xffffu;
    if(RD8(A5-8764)){lang_roll_end(0xc);LG_RTS();}
    A2=0x3c96u;A0+=2;A1+=LG_ROLL_COLUMN;D1=0;LG_SB(D1,RD8(A0));A0++;
    for(;;){
        unsigned flipped=0;
        D0=0;LG_SB(D0,RD8(A0));A0++;
        switch((u8)D0){
        case 0xff:WR8(A5-8764,0xff);LG_RTS();
        case 0x2f:WR32(A5-8770,A0);lang_roll_end(0xc);LG_RTS();
        case 0x23:
            LG_SB(D0,RD8(A0));A0++;LG_GLYPH();LG_SW(D3,D1);LG_SW(D3,LG_W(D3)|0x60u);flipped=1;break;
        case 0x26:
            LG_SB(D0,RD8(A0));A0++;LG_GLYPH();LG_SW(D3,D1);LG_SW(D3,LG_W(D3)|0x60u);WR16(A1,0x7e);WR16(A1+2u,(u16)D3);break;
        case 0x25:
            LG_SB(D0,RD8(A0));A0++;LG_GLYPH();LG_SW(D3,D1);LG_SW(D3,LG_W(D3)|0x40u);WR16(A1,0x22);WR16(A1+2u,(u16)D3);break;
        case 0x2b:
            LG_SB(D0,RD8(A0));A0++;LG_GLYPH();LG_SW(D3,D1);LG_SW(D3,LG_W(D3)|0x40u);WR16(A1,0x60);WR16(A1+2u,(u16)D3);break;
        default:
            LG_GLYPH();break;
        }
        {   /* the two cells of the letter, under the row of the accents; rows 30 and 31 of the map go on at the other half */
            u16 top=flipped?LG_W(D2):LG_W(D0),bottom=flipped?LG_W(D0):LG_W(D2),colour=flipped?LG_W(D3):LG_W(D1);
            u32 where;
            if(flipped){D4=A1;LG_SB(D4,(u8)D4&0x7fu);where=D4;}else{D3=A1;LG_SB(D3,(u8)D3&0x7fu);where=D3;}
            if((u8)where==0x78u){
                WR16(A1+4u,top);WR16(A1+6u,colour);
                if(flipped){D4=A1;LG_TURN(D4);A3=D4;}else{D3=A1;LG_TURN(D3);A3=D3;}
                WR16(A3,bottom);WR16(A3+2u,colour);
            }else if((u8)where==0x7cu){
                if(flipped){D4=A1;LG_TURN(D4);A3=D4;}else{D3=A1;LG_TURN(D3);A3=D3;}
                LG_PUT4(A3,top,colour,bottom,colour);
            }else LG_PUT4(A1+4u,top,colour,bottom,colour);
            A1+=0x80u;
        }
    }
}

static void lang_roll_ja(void)
{
    unsigned i;
    WR32(A5-3398,RD32(A5-3398)-0x6000u);WR16(A5-9490,RD16(A5-3398));
    LG_SW(D0,RD16(A5-9490));LG_SW(D0,LG_W(D0)-RD16(A5-8772));
    if((s16)LG_W(D0)>=(s16)0xfff0)LG_RTS();
    WR16(A5-8772,(u16)(RD16(A5-8772)-0x10u));
    A0=RD32(A5-8770);A1=0x908000u;A1+=(u32)(s32)(s16)RD16(A5-8766);
    A2=A1;D1=0x200000u;
    for(i=0;i<48u;i++){WR32(A2,D1);WR32(A2+4u,D1);A2+=0x80u;}
    D0=0xffffu;
    if(RD8(A5-8764)){lang_roll_end(8);LG_RTS();}
    A0+=2;A1+=LG_ROLL_COLUMN;LG_SW(D1,RD16(A0));A0+=2;
    for(;;){
        LG_SW(D0,RD16(A0));A0+=2;
        if(LG_W(D0)==0xffffu){WR8(A5-8764,0xff);LG_RTS();}
        if(LG_W(D0)==0x2fu){WR32(A5-8770,A0);lang_roll_end(8);LG_RTS();}
        lang_cell_ja();
    }
}

void punisher_lang_ade0c(void){if(LG_SPANISH)lang_roll_es();else lang_roll_ja();}
#undef D0
#undef D1
#undef D2
#undef D3
#undef D4
#undef D5
#undef D6
#undef A0
#undef A1
#undef A2
#undef A3
#undef A5
