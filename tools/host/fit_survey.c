/* What the Saturn picture (352 pixels: columns 2-45 of the 48 the arcade shows) leaves out of scroll 1, before and
 * after saturn/punisher_hudfit.c, over the layouts of whole games.
 *
 *   fit_survey FILE.cells... [show=N] [raw]
 *
 * FILE.cells: punisher_host with PUNISHER_CELLS_OUT (interrupt, 48x28 entries per layout).
 * One line per kind of loss (row, side, what the tile is, lost / fitted / dropped), with how many layouts have it and
 * the first one; show=N prints the rows of the first N layouts of each kind. raw: without the fit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "punisher_hudfit.h"
enum { W=44,ROWS=28,KINDS=4096 };
static struct { char name[64];unsigned count,first;const char *file;unsigned shown; } kinds[KINDS];static unsigned n_kinds;
static unsigned code(uint32_t e){return e>>16;}
static int blank(uint32_t e){return code(e)==0x20u;}
static const char *class_of(unsigned c)
{
    static char s[24];
    if(c<10u)return "digit";
    if(c<0x80u)return "8x8";
    if(c>=0x100u&&c<0x200u){if(c>=0x160u&&c<=0x169u)return "bar";return "tall";}
    if(c>=0xd80u&&c<0xe60u)return "big";
    sprintf(s,"tile%03x",c&~15u);return s;
}
static void row_print(const uint32_t *full,const uint32_t *fit)
{
    unsigned c;
    for(c=0;c<48;c++){unsigned k=code(full[c]);if(c==2||c==46)printf("|");if(k==0x20u)printf("  .");else if(k>=0x21u&&k<0x7fu)printf("  %c",k);else printf("%3x",k&0xfffu);}
    printf("\n      ");
    for(c=0;c<W;c++){unsigned k=code(fit[c]);if(!c)printf("|");if(k==0x20u)printf("  .");else if(k>=0x21u&&k<0x7fu)printf("  %c",k);else printf("%3x",k&0xfffu);}
    printf("|\n");
}
static void note(const char *name,unsigned irq,const char *file,const uint32_t *full,const uint32_t *fit,unsigned show)
{
    unsigned k;
    for(k=0;k<n_kinds&&strcmp(kinds[k].name,name);k++){}
    if(k==n_kinds){if(n_kinds==KINDS)return;strcpy(kinds[k].name,name);kinds[k].first=irq;kinds[k].file=file;n_kinds++;}
    kinds[k].count++;
    if(kinds[k].shown<show){kinds[k].shown++;printf("%s  %s irq %u\n",name,file,irq);row_print(full,fit);}
}
int main(int argc,char **argv)
{
    int i;unsigned show=0,raw=0,layouts=0;static uint32_t full[ROWS*48],grid[ROWS*W],left[2*ROWS],right[2*ROWS];
    unsigned at=0;
    for(i=1;i<argc;i++){if(sscanf(argv[i],"show=%u",&show)==1)continue;if(sscanf(argv[i],"at=%u",&at)==1)continue;if(!strcmp(argv[i],"raw"))raw=1;}
    for(i=1;i<argc;i++){
        FILE *f;uint32_t irq;
        if(!strncmp(argv[i],"show=",5)||!strncmp(argv[i],"at=",3)||!strcmp(argv[i],"raw"))continue;
        f=fopen(argv[i],"rb");if(!f){fprintf(stderr,"cannot read %s\n",argv[i]);return 1;}
        while(fread(&irq,4,1,f)==1&&fread(full,4,ROWS*48,f)==ROWS*48){
            unsigned r,c;char name[64];
            layouts++;
            for(r=0;r<ROWS;r++){for(c=0;c<W;c++)grid[r*W+c]=full[r*48+c+2];left[r]=full[r*48+1];right[r]=full[r*48+46];left[ROWS+r]=full[r*48];right[ROWS+r]=full[r*48+47];}
            if(!raw){punisher_clear_fit(grid);punisher_hud_fit(grid,left,right);}
            if(at&&irq>=at){printf("%s irq %u\n",argv[i],irq);for(r=0;r<ROWS;r++){printf("%2u ",r);row_print(full+r*48,grid+r*W);}at=0;}
            /* CUT: tiles one over another (the lower half of a tile is 0x10 further on) that the fit left apart. */
            for(r=0;r+1u<ROWS;r++){
                unsigned before=0,after=0;int d;
                for(c=0;c<W;c++){
                    unsigned k=code(grid[r*W+c]);
                    if(k<0x200u||k>=0x800u||code(grid[(r+1)*W+c])==k+0x10u)continue;
                    for(d=-2;d<=2;d++)if(d&&(int)c+d>=0&&(int)c+d<W&&code(grid[(r+1)*W+(int)c+d])==k+0x10u)before=1;
                }
                if(after<before){sprintf(name,"CUT  rows %2u-%2u %s",r,r+1u,"");note(name,irq,argv[i],full+r*48,grid+r*W,show);if(show){row_print(full+(r+1)*48,grid+(r+1)*W);}}
            }
            for(r=0;r<ROWS;r++){
                const uint32_t *in=full+r*48,*out=grid+r*W;int moved=0;
                for(c=0;c<W;c++)if(out[c]!=in[c+2])moved=1;
                /* What stays outside after the fit: cells on each side (of the one or two that hold something). */
                {unsigned out_l=blank(in[1])?0u:blank(in[0])?1u:2u,out_r=blank(in[46])?0u:blank(in[47])?1u:2u,got;
                 got=out_l==2u&&out[0]==in[0]&&out[1]==in[1]?2u:out_l&&out[0]==in[1]?1u:0u;
                 if(out_l>got){sprintf(name,"LOST%u row %2u left  %s",out_l-got,r,class_of(code(in[1])));note(name,irq,argv[i],in,out,show);}
                 got=out_r==2u&&out[W-1]==in[47]&&out[W-2]==in[46]?2u:out_r&&out[W-1]==in[46]?1u:0u;
                 if(out_r>got){sprintf(name,"LOST%u row %2u right %s",out_r-got,r,class_of(code(in[46])));note(name,irq,argv[i],in,out,show);}}
                if(moved){
                    /* What the fit took out of the row: the tiles that are in the arcade's row and not in the fitted one. */
                    unsigned gone=0,what=0;
                    for(c=1;c<47;c++){unsigned k,n_in=0,n_out=0;if(blank(in[c]))continue;for(k=1;k<47;k++)n_in+=in[k]==in[c];for(k=0;k<W;k++)n_out+=out[k]==in[c];if(n_out<n_in){gone++;what=code(in[c]);}}
                    if(gone){sprintf(name,"DROP row %2u %s",r,class_of(what));note(name,irq,argv[i],in,out,show);}
                    else{sprintf(name,"ok   row %2u fitted",r);note(name,irq,argv[i],in,out,0);}
                }
            }
        }
        fclose(f);
    }
    printf("%u layouts\n",layouts);
    {unsigned k;for(k=0;k<n_kinds;k++)printf("%-34s %7u  first %s irq %u\n",kinds[k].name,kinds[k].count,kinds[k].file,kinds[k].first);}
    return 0;
}
