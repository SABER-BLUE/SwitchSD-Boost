// SPDX-License-Identifier: GPL-2.0-or-later
// Fixed drive and trim. The middle stage is CMD19 only, never data I/O.
#ifdef EMUMMC_DDR200_V9
#include "v9_pad.inc"
#endif
static int v4_train(sdmmc_t *host)
{
#ifdef EMUMMC_FIXED_DDR166
    const unsigned target_slow=1;
#else
    const unsigned target_slow=0;
#endif
    const u32 trim=host->t210b01 ? 14u : 2u;
    sdmmc_manual_tuning_t stable={ .num_iter=128 };
    deep.stages=deep.confirmed=0;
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
        int ok=v6_scan(host,trim);
#ifdef EMUMMC_DDR200_V9
        // No return out of the fixed-code test until restoration has been attempted.
        bool pad_ok=v9_pad_valid(host,j==1);
        if (j==1 && !v9_restore_auto(host)) return 0;
        if (!pad_ok) {
            deep.tune_stop=12;
            return 0;
        }
        if (deep.samples[j]!=512 || deep.pre_bad[j] || deep.post_bad[j]) {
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
            u32 bits=deep.maps[0][k]&deep.maps[1][k]&deep.maps[2][k]&deep.maps[3][k];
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
        if (deep.samples[j]!=512 || deep.pre_bad[j] || deep.post_bad[j]) {
            deep.tune_stop=10;
            return 0;
        }
    }
    if (!deep.cal_runs || deep.cal_failed) {
        deep.tune_stop=11;
        return 0;
    }
#endif
    int applied=_sdmmc_manual_tuning_set_tap(host,&stable);
#ifdef EMUMMC_FIXED_DDR166
    deep.win_slow=deep.window;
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

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
