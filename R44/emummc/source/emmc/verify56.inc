// SPDX-License-Identifier: GPL-2.0-or-later
#include "matrix56.inc"
extern int lab56_read(sdmmc_t *,u32 *);
static int switch56(sdmmc_t *h,u32 *cur,u32 pin){
    if(PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)!=*cur ||
       (h->regs->hostctl2&SDHCI_CTRL_EXEC_TUNING) || !_sdmmc_wait_cmd_data_inhibit(h,true))return 0;
    if(pin==*cur)return 1;
    h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
    _sdmmc_commit_changes(h);
    if(h->regs->clkcon&SDHCI_CLOCK_CARD_EN)return 0;
    PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)=pin;
    *cur=PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK);
    if(*cur!=pin)return 0;
    h->regs->clkcon |= SDHCI_CLOCK_CARD_EN;
    _sdmmc_commit_changes(h);usleep(100);
    return !!(h->regs->clkcon&SDHCI_CLOCK_CARD_EN);
}
static void clear56(void){
    deep.stages=deep.total19=deep.hit19=deep.missed=deep.fail19=deep.trace.early=0;
    deep.samples[0]=deep.pre_bad[0]=deep.post_bad[0]=0;
}
static int valid56(sdmmc_t *h,u32 *p,u32 ctl,unsigned slow){
    return v4_clock_ok(h,slow) && (h->regs->hostctl2&0x7f)==ctl &&
        CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE)==p[15] &&
        PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)==p[1] &&
        (APB_MISC(APB_MISC_GP_SDMMC1_CLK_LPBK_CONTROL)&1) &&
        ((h->regs->venclkctl>>24)&31)==p[2] && !h->regs->errintsts &&
        (h->regs->autocalcfg&0xa0007f7fu)==0x20000606u &&
        !(h->regs->autocalsts&0x80000000u) && _sdmmc_wait_cmd_data_inhibit(h,true);
}
// proof = group+1, pin, trim, rounds, width, tap, reads, us, 4 hashes,
//         final map words 0..2, PLL, status. Word 3 is logged separately.
// P0/1 linear, P2/3 rotate to 41, P4/5 rotate to 83, P6/7 permute.
// Odd profiles re-enter the SAME clock through the normal host setup path.
// No card mode switch or PLL writes. Called also for both confirmation scans.
static int prepare61(sdmmc_t *h,unsigned i,unsigned slow,u32 ctl,unsigned trim){
    unsigned v=profile59(suite.job59,i);
    suite.mode59=1+v;
    if(!allowed62(suite.cfg62))return 0;
    Timing62 t=timing62(suite.cfg62,v);
    deep.trace.tap_wait=t.wait;
    deep.trace.order=t.order;
    deep.trace.pre_reset=t.pre;
    deep.trace.post_reset=t.post;
    deep.trace.gate_wait=t.gate;
    deep.trace.gap=t.gap;
    deep.trace.late=t.late;
    if(!t.reenter)return 1;
    u32 pll=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
    if(!v4_clock_ok(h,slow) || (h->regs->hostctl2&0x7f)!=ctl ||
       h->regs->errintsts || !_sdmmc_wait_cmd_data_inhibit(h,true) ||
       !sdmmc_setup_clock(h,slow?SDHCI_TIMING_UHS_DDR166:SDHCI_TIMING_UHS_DDR200))return 0;
    _sdmmc_commit_changes(h);
    usleep(100);
    if(!v4_clock_ok(h,slow) || pll!=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE) ||
       ((h->regs->venclkctl>>24)&31)!=trim || (h->regs->hostctl2&0x7f)!=ctl ||
       h->regs->errintsts || !_sdmmc_wait_cmd_data_inhibit(h,true))return 0;
    return 1;
}
static int verify56(sdmmc_t *h,u32 *cur,u32 ctl,unsigned slow){
    unsigned first=suite.count-8, slot=2*suite.direct+slow;
    u32 *p=suite.proof[slot],map[4]={0};
    unsigned tap=0,left=0,best=0;
    for(unsigned i=first;i<suite.count;i++){
        if(slow && suite.obs[i][8]!=(suite.pin_before|0x10000u))continue;
        u32 m[4];unsigned t=0,l=0;
        for(unsigned k=0;k<4;k++){
            u32 (*a)[4]=suite.eye[i];
            m[k]=a[0][k]&a[1][k]&a[2][k]&a[3][k];
        }
        unsigned w=pick56(m,slow,&t,&l);
        if(w<=best)continue;
        best=w;p[0]=i+1;p[1]=suite.obs[i][8]&0xffff;p[2]=suite.ab[i][10];p[3]=4;
        p[15]=suite.obs[i][2];memcpy(map,m,sizeof(map));
    }
    if(!best)return slow?7:0;
    if(!switch56(h,cur,p[1]))return 14;
    if(!valid56(h,p,ctl,slow))return 16;
    // Replay the winning command sequence, even if it was not the last tested.
    for(unsigned repeat=0;repeat<2;repeat++){
        if(get_tmr_us()-deep.search_start>=1200000 ||
           (u32)get_tmr_us()-deep.trace.start>=2400000)return 2;
        if(suite.job59 && (!prepare61(h,p[0]-1,slow,ctl,p[2]) || !valid56(h,p,ctl,slow)))return 16;
        clear56();
        deep.trace.extra=CASES51+1;
        u32 *o=suite.obs[CASES51];memset(o,0,sizeof(suite.obs[0]));
        v6_scan(h,p[2]);
        if(!valid56(h,p,ctl,slow) || deep.trace.why || deep.missed || deep.pre_bad[0] ||
           deep.post_bad[0] || deep.samples[0]!=512 || deep.total19!=512 || deep.rounds!=4 ||
           (o[10]>>16) || (deep.tune_stop && deep.tune_stop!=4))return 19;
        for(unsigned k=0;k<4;k++)for(unsigned r=0;r<4;r++)map[k]&=deep.maps[r][k];
        p[3]+=4;
    }
    memcpy(p+12,map,3*sizeof(u32));suite.high56[slot]=map[3];
    p[4]=pick56(map,slow,&tap,&left);
    if(p[4]<8 || p[4]<deep.minimum)return slow?7:0;
    sdmmc_manual_tuning_t t={.num_iter=128,.target=slow?0:tap};
    for(unsigned k=left;k<left+p[4];k++)t.result[k/32]|=1u<<(k&31);
    if(!_sdmmc_manual_tuning_set_tap(h,&t))return 16;
    _sdmmc_commit_changes(h);
    p[5]=deep.tap;
    if(!valid56(h,p,ctl,slow) || deep.window!=p[4] || (!slow && deep.tap!=tap) ||
       ((h->regs->venclkctl>>16)&255)!=deep.tap)return 16;
    deep.confirmed=p[4];deep.drive=(ctl>>4)&3;
    int rc=lab56_read(h,p);
    deep.drive=deep.confirmed=0;
    if(!rc && (!valid56(h,p,ctl,slow) || ((h->regs->venclkctl>>16)&255)!=p[5]))rc=16;
    return rc;
}
