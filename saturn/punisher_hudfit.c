/* See punisher_hudfit.h. */
#include "punisher_hudfit.h"
enum { W=PUNISHER_HUDFIT_COLUMNS,ROWS=PUNISHER_HUDFIT_ROWS };
enum { TOP_ROWS=7,       /* rows 0-6 have the clock in the middle (columns 20-23): a side ends before it */
       TOP_SIDE=20,      /* cells of a side on those rows */
       SIDE=W/2 };       /* cells of a side on the rows below */
static unsigned code(uint32_t entry){return entry>>16;}
static int empty(uint32_t entry){return code(entry)==0x20u;}   /* the space; code 0 is the digit 0 */
static int bar(uint32_t entry){return code(entry)>=0x160u&&code(entry)<=0x169u;}
static int big(uint32_t entry){return code(entry)>=0xd80u&&code(entry)<0xe60u;}                 /* the 16x16 letters */
static int big_space(uint32_t entry){unsigned c=code(entry)&~0x11u;return c==0xe4au;}           /* E4A E4B E5A E5B */
static int letter(uint32_t entry){unsigned c=code(entry);return (c>=0x100u&&c<0x140u)||(c>=0x180u&&c<0x1c0u);}   /* the tall font's letters: a line of dialogue */
/* One side of one row, cells in order from the edge of the screen towards the middle. near, far: the one and two
 * cells outside the screen on that side. What is outside comes in, and for each cell that comes in one cell of the
 * side goes: its first blank ones from the edge (so only what touches the edge moves, up to that blank); without
 * blanks, cells from the middle of an energy bar (the bar is that much shorter). Returns how many cells came in. */
static unsigned side_fit(uint32_t *seg,unsigned cells,uint32_t near,uint32_t far)
{
    unsigned want=empty(near)?0u:empty(far)?1u:2u,gone[2],n=0,c,k;uint32_t in[2];
    if(!want||letter(near))return 0;
    if(big(near))for(c=0;c<cells&&n<want;c++)if(big_space(seg[c]))gone[n++]=c;   /* big letters: their own blank, not the gap between two words */
    if(!n&&code(near)>='A'&&code(near)<='Z'){   /* a name in the 8x8 font (PRETTY HEAD): the blank after it, not the one between its words */
        for(c=0;c<cells&&n<want;c++)if(empty(seg[c])&&(c+1u>=cells||empty(seg[c+1u])))gone[n++]=c;
    }
    if(n<want)for(n=0,c=0;c<cells&&n<want;c++)if(empty(seg[c]))gone[n++]=c;
    if(n<want){
        unsigned first=cells,last=0;
        for(c=0;c+1u<cells;c++)if(bar(seg[c])&&bar(seg[c+1])){if(first==cells)first=c;last=c;}
        if(first<cells)for(c=(first+last)/2u;c<=last&&n<want;c++)if(bar(seg[c])&&(!n||gone[0]!=c))gone[n++]=c;
    }
    if(!n)return 0;
    if(n==2u&&gone[0]>gone[1]){c=gone[0];gone[0]=gone[1];gone[1]=c;}
    in[0]=n==2u?far:near;in[1]=near;
    /* The cells that came in, then the side's own up to the last one that goes, without those. */
    {uint32_t out[W+2];unsigned to=0,last=gone[n-1u];
     for(k=0;k<n;k++)out[to++]=in[2u-n+k];
     for(c=0;c<=last;c++)if(c!=gone[0]&&(n<2u||c!=gone[1]))out[to++]=seg[c];
     for(c=0;c<=last;c++)seg[c]=out[c];}
    return n;
}
static unsigned left_fit(uint32_t *row,unsigned cells,uint32_t near,uint32_t far){return side_fit(row,cells,near,far);}
static unsigned right_fit(uint32_t *row,unsigned cells,uint32_t near,uint32_t far)
{
    uint32_t seg[W];unsigned c,n;
    for(c=0;c<cells;c++)seg[c]=row[W-1u-c];
    n=side_fit(seg,cells,near,far);
    if(n)for(c=0;c<cells;c++)row[W-1u-c]=seg[c];
    return n;
}
enum { PRESS_LEFT=0 };   /* where the game writes PRESS on the left side */
static int text(uint32_t entry)
{
    /* What a line of dialogue is written with: the tall font's letters, or the Japanese font (16x16 glyphs, two
     * cells each; the tiles in between are the weapon icons). */
    unsigned c=code(entry);
    return letter(entry)||(c>=0x500u&&c<0x680u)||(c>=0x800u&&c<0xd80u);
}
/* A line of dialogue on a row: where it starts and its last cell (0: no line there). It starts within the first
 * nine cells: three cells from the edge as the game writes it, behind the weapon and grenade counts. */
static int line_find(const uint32_t *row,unsigned *from,unsigned *last)
{
    unsigned q,c;
    for(q=0;q<9u&&!text(row[q]);q++){}
    if(q==9u)return 0;
    while(q>3u&&!empty(row[q-1u]))q--;               /* a mark before the first letter */
    for(c=W-1u;!text(row[c]);c--){}
    while(c+1u<W&&!empty(row[c+1u]))c++;            /* and what follows the last one */
    *from=q;*last=c;return 1;
}
/* n blank cells in at a place of a row; the first n blank cells after it go. 0: there are not that many. */
static int cells_in(uint32_t *row,unsigned at,unsigned n)
{
    unsigned c,found=0;
    for(c=at;c<W&&found<n;c++)if(empty(row[c]))found++;
    if(found<n)return 0;
    for(;n;n--,at++){uint32_t blank;for(c=at;!empty(row[c]);c++){}blank=row[c];for(;c>at;c--)row[c]=row[c-1u];row[at]=blank;}
    return 1;
}
void punisher_hud_fit(uint32_t *cells,const uint32_t *left,const uint32_t *right)
{
    unsigned r,name=0,shift=0;
    /* Only with the game's display on: its top row always has the best score, three letters (CAP, HI or a player's
     * own), a dash and the score, at the same place. */
    if(code(cells[19])!='-'||code(cells[20])>9u)return;
    for(r=1;r<TOP_ROWS;r++){
        unsigned n=left_fit(cells+r*W,TOP_SIDE,left[r],left[ROWS+r]);if(r==1u)name=n;
        right_fit(cells+r*W,TOP_SIDE,right[r],right[ROWS+r]);
    }
    /* Row 0 has the top of the big P of the first player's name (the rest of the letter is on the rows below): it
     * moves with the name. Only that piece, up to its first blank cell; the best score further along the row stays. */
    while(name--){
        unsigned first,gap,c;
        for(first=0;first<8u&&empty(cells[first]);first++){}
        for(gap=first;gap<TOP_SIDE&&!empty(cells[gap]);gap++){}
        if(first<8u&&gap<TOP_SIDE){for(c=gap;c>0;c--)cells[c]=cells[c-1];cells[0]=left[0];}
    }
    /* The rows below. A line of dialogue starts right after the first player's weapon and grenade counts, with no
     * blank cell in between: what those rows need to come in, every line of the dialogue moves, so that its lines
     * stay one under another. */
    for(r=TOP_ROWS;r<ROWS;r++){
        unsigned from,last,want=empty(left[r])?0u:empty(left[ROWS+r])?1u:2u;
        if(want>shift&&!letter(left[r])&&line_find(cells+r*W,&from,&last)&&from<=want+3u)shift=want;
    }
    for(r=TOP_ROWS;r<ROWS;r++){
        uint32_t *row=cells+r*W;unsigned from=0,last=0,want=empty(left[r])?0u:empty(left[ROWS+r])?1u:2u,line,c,right_side=SIDE;
        if(!shift&&!want&&empty(right[r]))continue;      /* nothing outside on this row: the usual case */
        line=line_find(row,&from,&last);
        if(!line&&r+1u<ROWS&&line_find(row+W,&from,&last)){
            /* The row over a line has its accents (8x8 tiles) and nothing else from where the line starts. */
            for(line=1,c=from;c<=last+shift&&c<W;c++)if(code(row[c])>=0x80u)line=0;
        }
        if(letter(left[r]))want=0;
        if(line&&shift&&want<=shift&&last+shift<W){
            for(c=last+1u;c<=last+shift&&empty(row[c]);c++){}
            if(c>last+shift){
                uint32_t blank=row[last+1u];
                for(c=last+shift;c>=from+shift;c--)row[c]=row[c-shift];
                for(c=from+shift;c-->want;)row[c]=c-want<from?row[c-want]:blank;
                if(want==2u)row[0]=left[ROWS+r];
                if(want)row[want-1u]=left[r];
                last+=shift;want=0;
            }
        }
        if(want&&!line){        /* a boss's bar goes past the middle: its blank cells are after it, before what the right side has at its edge */
            unsigned limit=W;
            while(limit>SIDE&&!empty(row[limit-1u]))limit--;
            left_fit(row,limit,left[r],left[ROWS+r]);
        }
        if(line&&W-1u-last<right_side)right_side=W-1u-last;      /* the right side never takes a blank from inside a line */
        right_fit(row,right_side,right[r],right[ROWS+r]);
    }
    /* A picture more than one row high in the bottom rows (a boss's portrait beside his energy bars) whose rows moved
     * by different amounts, or not all of them (one has the grenade count before it, another a weapon, another
     * nothing): the row that moved less moves on from the picture, into its first blank cells. The tile under a
     * tile is 0x10 further on; the portraits are tiles 200-7FF.
     * Without blank cells (the bar reaches the second player's weapon) the bar is a cell shorter. */
    {unsigned pass;for(pass=0;pass<2u;pass++)for(r=ROWS-1u;r>TOP_ROWS;r--){
        uint32_t *up=cells+(r-1u)*W,*low=up+W;unsigned c;int d;unsigned from,last;
        if(line_find(up,&from,&last)||line_find(low,&from,&last))continue;   /* dialogue: its lines were moved together, and Japanese letters are tiles too */
        for(c=0;c<SIDE;c++){
            unsigned k=code(up[c]);
            if(k<0x200u||k>=0x800u||code(low[c])==k+0x10u)continue;
            for(d=-2;d<=2;d++)if(d&&(int)c+d>=0&&code(low[(int)c+d])==k+0x10u)break;
            if(d>2)continue;
            if(d<0)cells_in(low,(unsigned)((int)c+d),(unsigned)-d);
            else if(!cells_in(up,c,(unsigned)d)){
                unsigned first=W,last=0,x;
                for(x=c;x+1u<W;x++)if(bar(up[x])&&bar(up[x+1u])){if(first==W)first=x;last=x;}
                for(;d>0&&first<W&&last>first;d--,last--){for(x=(first+last)/2u;x>c;x--)up[x]=up[x-1u];up[c]=(uint32_t)0x20u<<16;c++;first++;}
            }
            break;
        }
    }}
}
void punisher_clear_fit(uint32_t *cells)
{
    /* The game writes "n STAGE CLEAR" (16x16 letters, two cells each, lower halves on the next row: the digit, two
     * blank cells, the words). The picture says "STAGE n CLEAR", in the same 26 cells. LAST STAGE CLEAR has no digit. */
    static const uint16_t stage[10]={0xdc4,0xdc5,0xdc6,0xdc7,0xd80,0xd81,0xd8c,0xd8d,0xd88,0xd89};
    uint32_t *row=cells;unsigned y,x,k,half;
    for(y=0;y+1u<PUNISHER_HUDFIT_ROWS;y++,row+=W)for(x=0;x+26u<=W;x++){
        unsigned digit=code(row[x]);
        if(code(row[x+4])!=stage[0]||digit<0xe00u||digit>=0xe0cu||(digit&1u)||code(row[x+1])!=digit+1u||code(row[x+14])!=0xe4au)continue;
        for(k=1;k<10u&&code(row[x+4u+k])==stage[k];k++){}
        if(k<10u)continue;
        for(half=0;half<2u;half++){
            uint32_t *to=row+x+half*W,number[2],gap[2];
            number[0]=to[0];number[1]=to[1];gap[0]=to[14];gap[1]=to[15];
            for(k=0;k<10u;k++)to[k]=to[k+4u];
            to[10]=gap[0];to[11]=gap[1];to[12]=number[0];to[13]=number[1];
        }
        return;
    }
}
void punisher_profile_fit(uint32_t *cells,int swap)
{
    /* 16x16 letters, two cells each, lower halves on the next row: the digit, one blank cell, PLAYER, a blank letter,
     * PROFILE. The picture: PLAYER, the blank cell, the digit, and the rest as it was (the same gaps, the same cells). */
    uint32_t *row=cells;unsigned y,x,k,half;
    for(y=0;y+1u<ROWS;y++,row+=W)for(x=0;x+31u<=W;x++){
        unsigned digit=code(row[x]);
        if(digit<0xe00u||digit>=0xe0cu||(digit&1u)||code(row[x+1])!=digit+1u||!empty(row[x+2])||code(row[x+3])!=0xdaeu||code(row[x+5])!=0xda6u
           ||code(row[x+9])!=0xde0u||code(row[x+15])!=0xe4au||code(row[x+17])!=0xdaeu)continue;
        for(half=0;half<2u;half++){
            uint32_t *to=row+x+half*W,number[2],blank=to[2];
            number[0]=to[0];number[1]=to[1];
            if(swap){number[0]^=0x00020000u;number[1]^=0x00020000u;}
            for(k=0;k<12u;k++)to[k]=to[k+3u];
            to[12]=blank;to[13]=number[0];to[14]=number[1];
        }
        return;
    }
}
/* One 16x16 letter: two cells, and their lower halves on the next row. */
static void big_put(uint32_t *at,unsigned tile,uint32_t attr)
{
    at[0]=(uint32_t)tile<<16|attr;at[1]=(uint32_t)(tile+1u)<<16|attr;at[W]=(uint32_t)(tile+0x10u)<<16|attr;at[W+1]=(uint32_t)(tile+0x11u)<<16|attr;
}
enum { SIGN=W/2 };
static void sign_put(uint32_t *cells,unsigned y,unsigned side,unsigned kind,unsigned digit,uint32_t attr,uint32_t blank)
{
    static const uint16_t insert[11]={0xda0,0xdaa,0xdc4,0xd88,0xdc2,0xdc6,0xe4a,0xd84,0xdac,0xda0,0xdaa},   /* INSERT COIN */
        press[5]={0xdae,0xdc2,0xd88,0xdc4,0xdc4},start[5]={0xdc4,0xdc6,0xd80,0xdc2,0xdc6},word[3]={0xd8a,0xdac,0xdc2};   /* FOR */
    uint32_t *top=cells+y*W+(side?SIGN:0u),*low=top+3u*W;unsigned k,line;
    for(line=0;line<5u;line++)if(line!=2u)for(k=0;k<SIGN;k++)top[line*W+k]=blank;
    if(kind==PUNISHER_SIGN_INSERT){
        for(k=0;k<11u;k++)big_put(top+2u*k,insert[k],attr);
        for(k=0;k<3u;k++)big_put(low+2u*k,word[k],attr);
        big_put(low+6,0xe4au,attr);big_put(low+8,digit,attr);big_put(low+10,0xdaeu,attr);
    }else if(kind==PUNISHER_SIGN_PRESS){
        unsigned x=side?2u:PRESS_LEFT;
        for(k=0;k<5u;k++)big_put(top+x+2u*k,press[k],attr);
        big_put(low+x,digit,attr);big_put(low+x+2u,0xdaeu,attr);big_put(low+x+4u,0xe4au,attr);
        for(k=0;k<5u;k++)big_put(low+x+6u+2u*k,start[k],attr);
    }
}
void punisher_select_fit(uint32_t *cells,unsigned mode_left,unsigned mode_right,int swap)
{
    unsigned side,y,x;
    for(side=0;side<2u;side++)for(y=0;y+4u<ROWS;y++){
        const uint32_t *row=cells+y*W;unsigned kind=0,digit=0,mode=side?mode_right:mode_left;uint32_t attr=0;
        if(!side){
            /* The game's INSERT starts one cell outside the picture: its second cell is the first one here. */
            if(code(row[0])==0xda1u&&code(row[1])==0xdaau&&code(row[3])==0xdc4u&&code(row[5])==0xd88u){kind=PUNISHER_SIGN_INSERT;digit=code(row[3u*W+7u]);attr=row[1]&0xffffu;}
            else for(x=0;x<=2u&&!kind;x++){
                if(code(row[x])==0xda0u&&code(row[x+2])==0xdaau&&code(row[x+4])==0xdc4u&&code(row[x+6])==0xd88u){kind=PUNISHER_SIGN_INSERT;digit=code(row[3u*W+x+8u]);attr=row[x]&0xffffu;}
                else if(code(row[x])==0xdaeu&&code(row[x+2])==0xdc2u&&code(row[x+4])==0xd88u&&code(row[x+6])==0xdc4u){kind=PUNISHER_SIGN_PRESS;digit=code(row[3u*W+x]);attr=row[x]&0xffffu;if(digit==0xdaeu)digit=code(row[3u*W+x+2u]);}
            }
        }else for(x=SIGN;x<=SIGN+2u&&!kind;x++){
            if(code(row[x])==0xda0u&&code(row[x+2])==0xdaau&&code(row[x+4])==0xdc4u&&code(row[x+6])==0xd88u){kind=PUNISHER_SIGN_INSERT;digit=code(row[3u*W+x+8u]);attr=row[x]&0xffffu;if(digit==0xdaeu)digit=code(row[3u*W+x+10u]);}
            else if(code(row[x])==0xdaeu&&code(row[x+2])==0xdc2u&&code(row[x+4])==0xd88u&&code(row[x+6])==0xdc4u){kind=PUNISHER_SIGN_PRESS;digit=code(row[3u*W+x]);attr=row[x]&0xffffu;if(digit==0xdaeu)digit=code(row[3u*W+x+2u]);}
        }
        if(!kind||(digit!=0xe00u&&digit!=0xe02u))continue;
        if(swap)digit^=2u;
        if(mode==PUNISHER_SIGN_BLANK)kind=0;else if(mode!=PUNISHER_SIGN_KEEP)kind=mode;
        sign_put(cells,y,side,kind,digit,attr,row[2u*W+(side?SIGN:0u)]);
        break;
    }
}
