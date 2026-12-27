// SPDX-License-Identifier: GPL-2.0-or-later
// Mariko only. The fallback DRVUP/DN fields must already be 8/8. Never
// rewrite shared pad control, slew, VREF, PLL or the supply voltage.
static bool v9_pad_valid(sdmmc_t *h, bool fixed)
{
    if (h->id!=SDMMC_1 || !h->t210b01 ||
        (h->regs->pwrcon&15)!=(SDHCI_POWER_ON|SDHCI_POWER_180)) return false;
    const u32 cfg=h->regs->autocalcfg;
    const u32 sts=h->regs->autocalsts;
    const u32 pad=APB_MISC(APB_MISC_GP_SDMMC1_PAD_CFGPADCTRL);
    return (pad&0x07f7f000u)==0x00808000u && (cfg&0x7f7fu)==0x0606u &&
        !(cfg&TEGRA_MMC_AUTOCALCFG_AUTO_CAL_START) &&
        !!(cfg&TEGRA_MMC_AUTOCALCFG_AUTO_CAL_ENABLE)==!fixed &&
        !(sts&TEGRA_MMC_AUTOCALSTS_AUTO_CAL_ACTIVE) &&
        (fixed || ((sts&31)!=0 && (sts&31)!=31));
}

static bool v9_restore_auto(sdmmc_t *h)
{
    const u32 saved=deep.tune_stop;
    deep.pad_restore=2;
    deep.tune_stop=14;
    // Never recalibrate in the middle of a pending transaction.
    if (!_sdmmc_wait_cmd_data_inhibit(h,true) || !v4_clock_ok(h,0) ||
        (h->regs->pwrcon&15)!=(SDHCI_POWER_ON|SDHCI_POWER_180)) return false;
    const u32 old=deep.cal_runs;
    _sdmmc_autocal_execute(h,SDMMC_POWER_1_8);
    _sdmmc_commit_changes(h);
    usleep(1000);
    deep.pad_status=h->regs->autocalsts;
    deep.pad_cfg=h->regs->autocalcfg;
    if (deep.cal_runs!=old+1 || deep.cal_failed || !v9_pad_valid(h,false) ||
        !v4_clock_ok(h,0)) return false;
    deep.tune_stop=saved;
    deep.pad_restore=1;
    return true;
}

static bool v9_enter_fixed(sdmmc_t *h)
{
    h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
    _sdmmc_commit_changes(h);
    if (h->regs->clkcon&SDHCI_CLOCK_CARD_EN) {
        deep.tune_stop=13;
        return false;
    }
    h->regs->autocalcfg &= ~TEGRA_MMC_AUTOCALCFG_AUTO_CAL_ENABLE;
    _sdmmc_commit_changes(h);
    usleep(1000);
    h->regs->clkcon |= SDHCI_CLOCK_CARD_EN;
    _sdmmc_commit_changes(h);
    if (!v9_pad_valid(h,true) || !v4_clock_ok(h,0)) {
        if (v9_restore_auto(h)) deep.tune_stop=13;
        return false;
    }
    return true;
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
