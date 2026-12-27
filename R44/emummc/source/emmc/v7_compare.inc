// SPDX-License-Identifier: GPL-2.0-or-later
// Fixed drive and trim. The middle stage is CMD19 only, never data I/O.
#ifdef EMUMMC_DDR200_V9
#include "v9_pad.inc"
#endif
static int train_one(sdmmc_t *host,unsigned selected)
{
#ifdef EMUMMC_FIXED_DDR166
#ifdef EMUMMC_CONTROL
    const unsigned target_slow=!deep.fast;
#else
    const unsigned target_slow=1;
#endif
#else
    const unsigned target_slow=0;
#endif
    u32 trim=host->t210b01 ? 14u : 2u;
#ifdef EMUMMC_CONTROL
    if(deep.fast) {
        memset(deep.widths7,0,sizeof(deep.widths7));
        deep.hit19=deep.total19=deep.fail19=0;
        trim=selected;
        if(trim!=4 && trim!=7 && trim!=6) {deep.tune_stop=5;return 0;}
        if(!host->t210b01 || !v4_clock_ok(host,0) || deep.drive || deep.requested ||
           (host->regs->autocalcfg&0xa0007f7fu)!=0x20000606u ||
           (host->regs->autocalsts&0x80000000u) || !(host->regs->autocalsts&31) ||
           (host->regs->autocalsts&31)==31 || !_sdmmc_wait_cmd_data_inhibit(host,true)) {
            deep.tune_stop=12;return 0;
        }
        host->regs->clkcon&=~SDHCI_CLOCK_CARD_EN;
        _sdmmc_commit_changes(host);
        if(host->regs->clkcon&SDHCI_CLOCK_CARD_EN) {deep.tune_stop=5;return 0;}
        host->regs->venclkctl=(host->regs->venclkctl&~0x1f000000u)|(trim<<24);
        _sdmmc_commit_changes(host);
        host->regs->clkcon|=SDHCI_CLOCK_CARD_EN;
        _sdmmc_commit_changes(host);
        usleep(100);
    }
#endif
    sdmmc_manual_tuning_t stable={ .num_iter=128 };
    deep.stages=deep.confirmed=0;
#ifdef EMUMMC_DDR_PANEL
    // Never reduce native fault recovery or unrelated tuning. Under the SD
    // lock the selection cannot change while a switch is pending.
#ifdef SDREC
    deep.cached29=0;
#endif
    deep.native26=deep.resume_reason==3 && deep.inplace==2;
    deep.rounds26=(deep.phase166==PH_VERIFY && deep.inplace==1 &&
        !deep.fast && !deep.resume_reason && deep.cap==166) ? count26()/128 : 12;
    memset(deep.widths7,0,sizeof(deep.widths7));
    memset(deep.bands,0,sizeof(deep.bands));
#define EXPECT26(j) (group26(j)*128u)
#else
#define EXPECT26(j) V4_EXPECTED_SAMPLES
#endif
#ifdef EMUMMC_DDR200_V8
    deep.phy_count=0;
    deep.train_cal[0]=deep.cal_runs;
    deep.train_cal[1]=deep.cal_timeouts;
    deep.train_cal[2]=deep.cal_status;
    deep.train_cal[3]=deep.cal_failed;
    memset(deep.samples,0,sizeof(deep.samples));
    memset(deep.pre_bad,0,sizeof(deep.pre_bad));
    memset(deep.post_bad,0,sizeof(deep.post_bad));
#endif
    if (deep.drive || deep.requested || !v4_clock_ok(host,target_slow)) {
        deep.tune_stop=1;
        return 0;
    }
    for (unsigned j=0;j<3;j++) {
#ifdef EMUMMC_DDR_PANEL
        if(!group26(j))break;
#endif
#if defined(EMUMMC_DDR200_V9) || defined(EMUMMC_FIXED_DDR166)
        const unsigned slow=target_slow;
#else
        unsigned slow=j==1;
#endif
        deep.rounds=deep.win_fast=deep.win_slow=0;
        if (get_tmr_us()-deep.search_start>=3000000) {
            deep.tune_stop=8;
            return 0;
        }
        if (!_sdmmc_wait_cmd_data_inhibit(host,true) ||
#if !defined(EMUMMC_DDR200_V9) && !defined(EMUMMC_FIXED_DDR166)
            (j && !sdmmc_setup_clock(host,slow ? SDHCI_TIMING_UHS_DDR166 : SDHCI_TIMING_UHS_DDR200)) ||
#endif
            !v4_clock_ok(host,slow) || (host->regs->hostctl2 & 0x7f)!=12) {
            deep.tune_stop=1;
            return 0;
        }
#ifdef EMUMMC_DDR200_V8
#ifdef EMUMMC_DDR200_V9
        if (!j) deep.pad_restore=deep.pad_status=deep.pad_cfg=0;
        if (!deep.cal_runs || deep.cal_failed) {
            deep.tune_stop=11;
            return 0;
        }
        if (!v9_pad_valid(host,false)) {
            deep.tune_stop=12;
            return 0;
        }
        if (j==1 && !v9_enter_fixed(host)) return 0;
#endif
        // Capture while SDMMC1 is running, before fallback overwrites the settings.
        u32 *r=deep.phy[j];
        r[0]=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
        r[1]=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
        r[2]=host->regs->venclkctl;
        r[3]=host->regs->ventunctl0;
        r[4]=host->regs->autocalcfg;
        r[5]=host->regs->autocalsts;
        r[6]=APB_MISC(APB_MISC_GP_SDMMC1_PAD_CFGPADCTRL);
        r[7]=host->regs->sdmemcmppadctl;
        r[8]=host->regs->veniotrimctl;
        r[9]=host->regs->vendllcalcfg;
        r[10]=host->regs->vendllcalcfgsts;
        r[11]=((u32)host->regs->hostctl2<<16) | (host->regs->clkcon & 0xffff);
        deep.phy_count=j+1;
#endif
#ifdef EMUMMC_CONTROL
        u32 t0=get_tmr_us();
#endif
        int ok=v6_scan(host,trim);
#ifdef EMUMMC_CONTROL
        if(LAB_ACTIVE) {
            trace_profile *p=&deep.trace.profile[!deep.fast?0:trim==4?1:trim==7?2:3];
            if(!j) memcpy(p->phy,deep.phy[j],sizeof(p->phy));
            p->us[j]=(u32)get_tmr_us()-t0;
            p->done[j]=deep.rounds;
            p->samples[j]=deep.samples[j];
            p->bad[j]=deep.pre_bad[j]+deep.post_bad[j];
            p->widths[j]=deep.window;
            memcpy(&p->bits[j*4],deep.maps,sizeof(deep.maps));
        }
#endif
#ifdef EMUMMC_DDR200_V9
        // No return out of the fixed-code test until restoration has been attempted.
        bool pad_ok=v9_pad_valid(host,j==1);
        if (j==1 && !v9_restore_auto(host)) return 0;
        if (!pad_ok) {
            deep.tune_stop=12;
            return 0;
        }
        if (deep.samples[j]!=EXPECT26(j) || deep.pre_bad[j] || deep.post_bad[j]) {
            if (ok || deep.tune_stop==4) deep.tune_stop=10;
            return 0;
        }
#endif
        if (!ok && deep.tune_stop!=4) return 0;
        if (((host->regs->venclkctl>>24)&31)!=trim || (host->regs->hostctl2 & 0x7f)!=12) {
            deep.tune_stop=5;
            return 0;
        }
        for (unsigned k=0;k<4;k++) {
            u32 bits=deep.maps[0][k];
#ifdef EMUMMC_DDR_PANEL
            for(unsigned pass=1;pass<group26(j);pass++)bits&=deep.maps[pass][k];
#else
            bits&=deep.maps[1][k]&deep.maps[2][k]&deep.maps[3][k];
#endif
            deep.bands[j][k]=bits;
            if (!j) stable.result[k]=bits;
#ifdef EMUMMC_FIXED_DDR166
            else stable.result[k]&=bits;
#else
            if (j==2) stable.result[k]&=bits;
#endif
        }
        deep.widths7[j]=deep.window;
        if (!j) deep.initial_win=deep.window;
        deep.stages++;
    }
#if !defined(EMUMMC_DDR200_V9) && !defined(EMUMMC_FIXED_DDR166)
    deep.win_slow=deep.widths7[1];
#endif
#ifdef EMUMMC_DDR200_V8
    for (unsigned j=0;j<3;j++) {
        if (deep.samples[j]!=EXPECT26(j) || deep.pre_bad[j] || deep.post_bad[j]) {
            deep.tune_stop=10;
            return 0;
        }
    }
    if (!deep.cal_runs || deep.cal_failed) {
        deep.tune_stop=11;
        return 0;
    }
#endif
#ifdef EMUMMC_CONTROL
    if(deep.fast) {
        // Restrict to freshly sampled, bounded windows around the two Lab 2 centers.
        unsigned length=0,peak=0;
        for(unsigned i=0;i<128;i++) {
            length=(stable.result[i/32]&BIT(i%32))?length+1:0;
            if(length>peak) peak=length;
        }
        if(!deep.locked_trim && deep.scan_n<3) deep.scan_w[deep.scan_n++]=peak;
        unsigned pick=0,left=0;
        deep.fastwin=0;
        for(unsigned i=0;i<2;i++) {
            unsigned mid=i?41:83, lo=mid, hi=mid;
            if(deep.locked_tap && mid!=deep.locked_tap) continue;
            if(!(stable.result[mid/32]&BIT(mid%32))) continue;
            while(lo && (stable.result[(lo-1)/32]&BIT((lo-1)%32))) lo--;
            while(hi<127 && (stable.result[(hi+1)/32]&BIT((hi+1)%32))) hi++;
            unsigned width=hi-lo+1;
            if(lo>24 && hi<103 && width>=8 && width<=20 && mid-lo>=3 && hi-mid>=3) {
                pick=width;left=lo;stable.target=mid;break;
            }
        }
        memset(stable.result,0,sizeof(stable.result));
        for(unsigned i=left;i<left+pick;i++) stable.result[i/32]|=BIT(i%32);
    }
#endif
    int applied=_sdmmc_manual_tuning_set_tap(host,&stable);
#ifdef EMUMMC_FIXED_DDR166
    deep.win_slow=deep.window;
#endif
#ifdef EMUMMC_CONTROL
    if (applied && deep.window<deep.minimum) {
        deep.tune_stop=9;
        return 0;
    }
#endif
    if (!applied) {
        deep.tune_stop=deep.widths7[0]<SDMMC_SAMPLE_WIN_SIZE_MIN ||
#ifdef EMUMMC_FIXED_DDR166
                       deep.widths7[1]<SDMMC_SAMPLE_WIN_SIZE_MIN ||
#endif
                       deep.widths7[2]<SDMMC_SAMPLE_WIN_SIZE_MIN ? 4 : 9;
        return 0;
    }
    _sdmmc_commit_changes(host);
    if (!v4_clock_ok(host,target_slow) || ((host->regs->venclkctl>>16)&0x1fff)!=(deep.tap|(trim<<8))) {
        deep.tune_stop=3;
        return 0;
    }
    deep.tune_stop=0;
    deep.confirmed=deep.window;
    return 1;
}

#undef EXPECT26
/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */

#ifdef EMUMMC_CONTROL
#include "lab51.inc"
#include "verify56.inc"
// Two matched CMD19 legs. Each exits via the normal SDR recovery path.
static void trace_clk_ab(sdmmc_t *h)
{
    if(!LAB_ACTIVE || !suite.window53 || deep.locked_trim) return;
    suite.reason=1;
    u32 pin=(PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)&0xffffu) |
        ((APB_MISC(APB_MISC_GP_SDMMC1_CLK_LPBK_CONTROL)&1u)<<16);
    if(!h->t210b01 || (pin!=0x13040 && pin!=0x13044) ||
       deep.ref166<8 || deep.missed || deep.drive || deep.requested ||
       deep.cal_failed || deep.trace.why || !v4_clock_ok(h,0)) return;
    if(!LAB_DIRECT && (!deep.scan_n || deep.stages!=3 ||
       !((deep.scan_n==3 && deep.tune_stop==4) || deep.tune_stop==9))) return;
    static __typeof__(deep) saved;
    saved=deep;
    // The card driver must have been negotiated at SDR104, never mid-sweep.
    const u32 driver=LAB_DIRECT?suite.drive54[4]:0;
    const u32 ctl=12u|(driver<<4);
    if(driver>2 || (LAB_DIRECT && suite.drive54[1]!=7) || (h->regs->hostctl2&0x7f)!=ctl){
        suite.reason=15;return;
    }
    const unsigned early57=LAB_DIRECT && when57(suite.id57);
    const u32 original=early57?suite.pin_before:PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK);
    if(early57 && (!suite.changed57 || original!=0x3040 || pin!=0x13044)){suite.reason=14;return;}
    if((original!=0x3040 && original!=0x3044) || (LAB_DIRECT && original!=suite.pin_before)){
        suite.reason=14;return;
    }
    suite.pin_before=suite.pin_after=original;
    u32 current_pin=early57?0x3044:original;
    u64 began=get_tmr_us();
    for(unsigned j=0;j<LEG51;j++){
        unsigned i=(LAB_DIRECT?LEG51:0)+j;
        suite.reason=2;
        if(get_tmr_us()-deep.search_start>=1200000 ||
           (u32)get_tmr_us()-deep.trace.start>=2400000) break;
        suite.reason=3;
        if(!v4_clock_ok(h,!deep.fast) || !_sdmmc_wait_cmd_data_inhibit(h,true) ||
           (h->regs->autocalcfg&0xa0007f7f)!=0x20000606u ||
           (h->regs->autocalsts&0x80000000u) || !(h->regs->autocalsts&31) ||
           (h->regs->autocalsts&31)==31 || h->regs->errintsts) break;
        const unsigned slow=j>=8;
        const unsigned trim=suite.id57>=5?trim57(suite.id57):trim56(suite.drive54[0],LAB_DIRECT);
        // Only swap the initial 2x pair. Preserve the entire 166 control sequence.
        const u32 target=suite.job59 ? (early57 && !slow ? 0x3044u : original) : pin56(early57 && j<2 ? (j^1u) : j,original);
        if(PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)!=current_pin){suite.reason=14;break;}
        suite.reason=4;
        if(slow==deep.fast) {
            if(!sdmmc_setup_clock(h,slow?SDHCI_TIMING_UHS_DDR166:SDHCI_TIMING_UHS_DDR200))break;
            deep.fast=!slow;
            usleep(100);
        }
        if(!v4_clock_ok(h,slow) || !_sdmmc_wait_cmd_data_inhibit(h,true))break;
        suite.reason=5;
        h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
        _sdmmc_commit_changes(h);
        if(h->regs->clkcon&SDHCI_CLOCK_CARD_EN)break;
        if(target!=current_pin){
            PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)=target;
            current_pin=PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK);
            suite.pin_after=current_pin;
            if(current_pin!=target){suite.reason=14;break;}
        }
        h->regs->venclkctl=(h->regs->venclkctl&~0x1f000000u)|((u32)trim<<24);
        _sdmmc_commit_changes(h);
        h->regs->clkcon |= SDHCI_CLOCK_CARD_EN;
        _sdmmc_commit_changes(h);
        usleep(100);
        if(((h->regs->venclkctl>>24)&31)!=trim || !v4_clock_ok(h,slow))break;
        deep.stages=deep.total19=deep.hit19=deep.missed=deep.fail19=deep.trace.early=0;
        deep.samples[0]=deep.pre_bad[0]=deep.post_bad[0]=0;
        deep.trace.extra=i+1;
        deep.trace.tap_wait=LAB_DIRECT?wait57(suite.id57?suite.id57:suite.drive54[0]):2;
        deep.trace.order=0;
        deep.trace.pre_reset=1;
        deep.trace.post_reset=deep.trace.gate_wait=0;
        deep.trace.gap=2000;
        deep.trace.late=0;
        if(suite.job59 && !prepare61(h,i,slow,ctl,trim)){suite.reason=16;break;}
        u32 *r=suite.ab[i],*o=suite.obs[i];
        suite.reason=8;
        if(!measure58(h,i,1,slow,target,&o[0]))break;
        suite.reason=3;
        if(!v4_clock_ok(h,slow) || (h->regs->hostctl2&0x7f)!=ctl ||
           !_sdmmc_wait_cmd_data_inhibit(h,true) || h->regs->errintsts ||
           (h->regs->autocalcfg&0xa0007f7fu)!=0x20000606u ||
           (h->regs->autocalsts&0x80000000u))break;
        r[0]=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
        o[2]=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);o[3]=h->regs->venclkctl;
        o[4]=h->regs->ventunctl0;o[5]=h->regs->hostctl2;
        o[6]=h->regs->prnsts;o[7]=h->regs->venmiscctl;
        o[8]=PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)|((APB_MISC(APB_MISC_GP_SDMMC1_CLK_LPBK_CONTROL)&1u)<<16);
        if(o[8]!=(target|0x10000u)){suite.reason=14;break;}
        o[9]=h->regs->clkcon;
        r[21]=deep.trace.pre_reset;r[22]=deep.trace.post_reset;r[23]=deep.trace.gate_wait;
        u32 start=(u32)get_tmr_us();
        // Compare actual DDR registers around the first full sweep of each bank.
        for(unsigned edge64=0;edge64<2;edge64++){
            if(edge64)v6_scan(h,trim);
            if(suite.job59 && !(i&7)){
                u32 *snap=suite.phy64[i/8][edge64];
                snap[0]=((u32)h->regs->hostctl2<<16)|h->regs->clkcon;
                snap[1]=h->regs->venclkctl;
                snap[2]=h->regs->ventunctl0;
                snap[3]=h->regs->autocalcfg;
                snap[4]=h->regs->autocalsts;
                snap[5]=((u32)h->regs->hostctl<<24)|((u32)h->regs->pwrcon<<16)|
                        (PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)&0xffff);
                snap[6]=h->regs->ventunsts0;
                snap[7]=h->regs->ventunsts1;
            }
        }
        r[1]=deep.total19;r[2]=deep.hit19;r[3]=deep.window;r[4]=deep.tune_stop;
        r[5]=deep.fail19;r[6]=h->regs->autocalsts;r[7]=h->regs->hostctl2;
        r[8]=deep.pre_bad[0]+deep.post_bad[0];r[9]=deep.trace.early;r[10]=trim;
        r[11]=deep.trace.tap_wait;r[12]=deep.trace.order;r[13]=deep.trace.gap;r[14]=deep.trace.late;
        r[15]=(u32)get_tmr_us()-start;r[16]=deep.rounds;r[17]=deep.samples[0];
        r[18]=((u32)h->regs->errintsts<<16)|h->regs->norintsts;
        r[19]=h->regs->venerrintsts;r[20]=deep.trace.why;
        memcpy(suite.eye[i],deep.maps,sizeof(deep.maps));
        suite.count=i+1;
        suite.reason=6;
        if(r[1]!=512 || deep.missed || r[8] || (r[4] && r[4]!=4) ||
           r[17]!=512 || r[16]!=4 || r[2]==512 || (r[18]>>16) || (o[10]>>16) || r[20] ||
           ((h->regs->venclkctl>>24)&31)!=trim) break;
        if((h->regs->hostctl2&0x7f)!=ctl)break;
        if(PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)!=target){suite.reason=14;break;}
        suite.reason=8;
        if(!measure58(h,i,2,slow,target,&o[1]))break;
        suite.reason=7;
        suite.afterpll[i]=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
        if(suite.afterpll[i]!=o[2] || suite.afterpll[i]!=suite.transition[LAB_DIRECT][0][1] ||
           !v4_clock_ok(h,slow)){suite.reason=20;break;}
        if(j==7 || j==15){
            unsigned slot=LAB_DIRECT*2+slow;
            int rc=verify56(h,&current_pin,ctl,slow);
            suite.proof[slot][16]=rc;
            if(rc){suite.reason=rc;break;}
            if(!switch56(h,&current_pin,original)){suite.reason=14;break;}
        }
        suite.reason=0;
    }
    suite.mode59=0;
    // No early returns after the first pin change. Restore even if a
    // CMD19, a clock change, a PTO read or a budget guard aborted the leg.
    if(current_pin!=original || PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)!=original){
        h->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
        h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
        _sdmmc_commit_changes(h);
        if(!(h->regs->clkcon&SDHCI_CLOCK_CARD_EN))
            PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)=original;
        if(PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)==original)
            h->regs->clkcon |= SDHCI_CLOCK_CARD_EN;
        _sdmmc_commit_changes(h);
    }
    suite.pin_after=PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK);
    if(suite.pin_after!=original)suite.reason=14;
    if(LAB_DIRECT && !suite.reason && suite.count==CASES51) {
        if((u32)get_tmr_us()-deep.trace.start>=2400000)suite.reason=2;
        else if(!lab51_native(h,1) || !lab51_native(h,0))suite.reason=(suite.pto_fault || suite.bad_khz)?8:9;
    }
    suite.elapsed+=(u32)(get_tmr_us()-began);
    if(deep.trace.why) {
        saved.trace.why=deep.trace.why;
        saved.trace.failed=deep.trace.failed;
        saved.trace.pass=deep.trace.pass;
        saved.trace.irq=deep.trace.irq;
        saved.trace.present=deep.trace.present;
        saved.trace.ctl=deep.trace.ctl;
        saved.trace.vendor=deep.trace.vendor;
    }
    h->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
    _sdmmc_commit_changes(h);
    // Never lose errors raised by a diagnostic read during restoration.
    if(deep.drift>saved.drift)saved.drift=deep.drift;
    if(deep.irq>saved.irq){saved.irq=deep.irq;saved.irq_last=deep.irq_last;}
    if(deep.read_errors>saved.read_errors)saved.read_errors=deep.read_errors;
    deep=saved;
}
#endif

static int v4_train(sdmmc_t *host)
{
#if defined(EMUMMC_CONTROL) && !defined(EMUMMC_DDR_PANEL)
    if(deep.fast) {
        static const unsigned options[]={4,7,6};
        if(deep.locked_trim) {
            deep.scan_trim=deep.locked_trim;
            int ok=train_one(host,deep.locked_trim);
            deep.hits[deep.locked_trim==4?0:deep.locked_trim==7?1:2]=deep.hit19;
            return ok;
        }
        deep.scan_n=0;
        memset(deep.scan_w,0,sizeof(deep.scan_w));
        for(unsigned i=0;i<3;i++) {
            deep.scan_trim=options[i];
            int ok=train_one(host,options[i]);
            deep.hits[i]=deep.hit19;
            if(ok) return 1;
            // Retry only after a complete narrow scan, never on a controller error.
            if(deep.tune_stop!=4 || deep.stages!=3 || deep.missed ||
               get_tmr_us()-deep.search_start>=1500000) break;
        }
        trace_clk_ab(host);
        return 0;
    }
#endif
    return train_one(host,0);
}
