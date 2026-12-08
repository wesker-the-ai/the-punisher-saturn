#include <yaul.h>
#include "punisher_vdp2.h"
static int ready(const PunisherVdp2Binding *b,const PunisherBgBanks *p)
{
    unsigned i;
    if(!b||!p||b->valid!=1||b->bank>1||!b->ticket||p->ready!=b->bank||
       p->ready_serial!=b->ticket||p->active==p->ready||(b->enabled_mask&~15u)||
       ((b->enabled_mask&8)&&!(b->enabled_mask&4))||b->scroll_x[1]||
       b->scroll_x[3]!=b->scroll_x[2]||b->scroll_y[3]!=b->scroll_y[2])return -1;
    for(i=0;i<4;i++)if((b->scroll_x[i]&~0x01ff0000u)||(b->scroll_y[i]&~0x01ff0000u))return -1;
    return 0;
}
int punisher_vdp2_bind(PunisherVdp2Binding *b,const PunisherBgBanks *p,
    uint32_t ticket,const PunisherMaps *plan)
{
    PunisherVdp2Binding next;unsigned i;
    if(b)b->valid=0;
    if(!b||!p||!plan||plan->valid!=1||plan->error)return -1;
    next.valid=1;next.bank=p->ready;next.ticket=ticket;next.enabled_mask=plan->enabled_mask;
    for(i=0;i<4;i++){next.scroll_x[i]=plan->scroll_x[i];next.scroll_y[i]=plan->scroll_y[i];}
    next.back=p->back;next.reserved=0;
    if(ready(&next,p))return -1;
    *b=next;return 0;
}
int punisher_vdp2_apply(const PunisherVdp2Binding *b,const PunisherBgBanks *p)
{
    static const vdp2_scrn_t screens[4]={VDP2_SCRN_NBG0,VDP2_SCRN_NBG1,VDP2_SCRN_NBG2,VDP2_SCRN_NBG3};
    static const unsigned priorities[4]={7,3,4,6};
    vdp2_vram_cycp_t cycles;PunisherBgLayout layout;unsigned i,j;
    const vdp2_vram_ctl_t control={.coeff_table=VDP2_VRAM_CTL_COEFF_TABLE_VRAM,.vram_mode=VDP2_VRAM_CTL_MODE_PART_BANK_BOTH};
    if(ready(b,p)||punisher_bg_layout(b->bank,&layout))return -1;
    {vdp2_ioregs_t *regs=vdp2_regs_get();
     regs->scrctl=0;regs->sfprmd=0;regs->sfccmd=0;regs->ccctl=0;
     regs->mzctl=0;regs->wctla=regs->wctlb=regs->wctlc=regs->wctld=0;
     regs->lnclen=0;regs->clofen=0;}
    vdp2_vram_control_set(&control);vdp2_cram_mode_set(1);
    for(i=0;i<4;i++)cycles.pt[i].raw=0xeeeeeeeeu;
    cycles.pt[b->bank*2].t4=VDP2_VRAM_CYCP_CHPNDR_NBG0;
    cycles.pt[b->bank*2].t5=VDP2_VRAM_CYCP_CHPNDR_NBG1;
    cycles.pt[b->bank*2].t6=VDP2_VRAM_CYCP_CHPNDR_NBG2;
    cycles.pt[b->bank*2].t7=VDP2_VRAM_CYCP_CHPNDR_NBG3;
    cycles.pt[b->bank*2+1].t0=VDP2_VRAM_CYCP_PNDR_NBG0;
    cycles.pt[b->bank*2+1].t1=VDP2_VRAM_CYCP_PNDR_NBG1;
    cycles.pt[b->bank*2+1].t2=VDP2_VRAM_CYCP_PNDR_NBG2;
    cycles.pt[b->bank*2+1].t3=VDP2_VRAM_CYCP_PNDR_NBG3;
    vdp2_vram_cycp_set(&cycles);
    for(i=0;i<4;i++){
        const vdp2_scrn_cell_format_t format={.scroll_screen=screens[i],.ccc=VDP2_SCRN_CCC_PALETTE_16,
            .char_size=VDP2_SCRN_CHAR_SIZE_1X1,.pnd_size=2,.aux_mode=VDP2_SCRN_AUX_MODE_0,
            .plane_size=VDP2_SCRN_PLANE_SIZE_1X1,.cpd_base=layout.characters,.palette_base=VDP2_CRAM_ADDR(0)};
        vdp2_scrn_normal_map_t map;
        for(j=0;j<4;j++)map.base_addr[j]=layout.maps[i];
        vdp2_scrn_cell_format_set(&format,&map);
        vdp2_scrn_scroll_x_set(screens[i],(fix16_t)b->scroll_x[i]);
        vdp2_scrn_scroll_y_set(screens[i],(fix16_t)b->scroll_y[i]);
        if(i<2){
            vdp2_scrn_reduction_x_set(screens[i],(fix16_t)0x10000);
            vdp2_scrn_reduction_y_set(screens[i],(fix16_t)0x10000);
        }
        vdp2_scrn_priority_set(screens[i],(uint8_t)priorities[i]);
    }
    {const vdp2_scrn_ls_format_t ls={.scroll_screen=VDP2_SCRN_NBG1,.table_base=layout.lines,.interval=1,.type=VDP2_SCRN_LS_TYPE_HORZ};
     vdp2_scrn_ls_set(&ls);}
    vdp2_sprite_priority_set(0,5);
    /* Select the staged constant back colour without creating a deferred
     * SDK buffer copy. These fields are in the public SDK register shadow. */
    vdp2_regs_get()->bkta=((layout.back&0x7ffffu)>>1);
    vdp2_scrn_display_set((vdp2_scrn_disp_t)b->enabled_mask);
    return 0;
}
typedef struct {
    const PunisherVdp2Binding *binding;PunisherBgBanks *banks;
    PunisherBgWaitSafe wait;PunisherBgStore16 store;PunisherVdp2Flush flush;void *context;
} CommitContext;
static void safe(void *p)
{
    CommitContext *c=p;c->wait(c->context);
    /* Establish the full 2048-colour address space BEFORE writing CRAM.
     * libyaul's VRAM setup can leave mode 0, whose upper half aliases the
     * lower half. Selecting mode 1 only afterwards corrupts first colours. */
    vdp2_cram_mode_set(1);
}
static void store(void *p,uint32_t address,uint16_t value){CommitContext *c=p;c->store(c->context,address,value);}
static void select(void *p,unsigned bank)
{
    CommitContext *c=p;(void)bank;
    (void)punisher_vdp2_apply(c->binding,c->banks);c->flush(c->context);
}
int punisher_vdp2_commit(const PunisherVdp2Binding *b,PunisherBgBanks *p,
    PunisherBgWaitSafe wait,PunisherBgStore16 writer,PunisherVdp2Flush flush,void *context)
{
    CommitContext c;
    if(ready(b,p)||!wait||!writer||!flush)return -1;
    c.binding=b;c.banks=p;c.wait=wait;c.store=writer;c.flush=flush;c.context=context;
    return punisher_bg_commit(p,b->ticket,safe,store,select,&c);
}
void punisher_vdp2_wait_hardware(void *context)
{(void)context;vdp2_tvmd_display_clear();vdp2_sync();vdp2_sync_wait();}
void punisher_vdp2_flush_hardware(void *context)
{(void)context;vdp2_tvmd_display_set();vdp2_sync();vdp2_sync_wait();}
