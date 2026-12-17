// SPDX-License-Identifier: GPL-2.0-or-later
// A host profile change is observable here, not a system sleep notification.
static bool wake166_idle(sdmmc_t *h)
{
	if (!h || h->id!=SDMMC_1 || h->clock_stopped || !h->card_clock_enabled ||
	    !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1) || !sdmmc_get_sd_inserted()) return false;
	u32 pll=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
	return (pll&(PLLCX_BASE_ENABLE|PLLCX_BASE_LOCK))==(PLLCX_BASE_ENABLE|PLLCX_BASE_LOCK) &&
	    ((pll&0xffffffu)==0x6804u || (pll&0xffffffu)==0x3402u) &&
	    (h->regs->pwrcon&15)==(SDHCI_POWER_ON|SDHCI_POWER_180) &&
	    sdmmc_get_bus_width(h)==SDMMC_BUS_WIDTH_4 &&
	    !(h->regs->prnsts&(SDHCI_CMD_INHIBIT|SDHCI_DATA_INHIBIT|SDHCI_DOING_READ|SDHCI_DOING_WRITE));
}

#ifdef EMUMMC_IDLE166
// Gate the card before changing SDMMC1's parent. Never send DDR data
// using the idle parent. The card itself remains in vendor DDR mode.
static bool idle166_profile(sdmmc_t *h)
{
    return wake166_idle(h) && (h->regs->prnsts & SDHCI_DATA_0_LVL_MASK) &&
        (h->regs->hostctl2 & 0x7f)==(12u|(deep.drive<<4)) &&
        (h->regs->clkcon & 0xffc3)==0x103 && h->divisor==166400 &&
        ((h->regs->venclkctl>>16)&0x1fff)==(deep.tap|(deep.trim<<8));
}

static bool idle166_switch(sdmmc_t *h, bool active)
{
    u32 freq=0;
    if ((h->regs->clkcon & SDHCI_CLOCK_CARD_EN) ||
        !clock_sdmmc_config_clock_source(&freq,SDMMC_1,active?332800:200000))
        return false;
    usleep(2);
    return freq==(active?332800:199680) &&
        CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)==(active?0xe0000004u:0x60000000u) &&
        (h->regs->clkcon & 0xffc7)==0x103;
}

void idle166_park(sdmmc_storage_t *s)
{
    if (!s->initialized || s->csd.busspeed!=166 || deep.inplace!=2 ||
        deep.compare_ok!=4 || deep.compare_err || deep.parked ||
        deep.resume_reason || deep.idle_error || deep.confirmed<8) return;
    sdmmc_t *h=s->sdmmc;
    if (!idle166_profile(h) || CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=0xe0000004u) {
        deep.skips++;
        return;
    }
    h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
    if (!idle166_switch(h,false)) { deep.idle_error=1; return; }
    deep.parked=1;
    deep.parks++;
}
#endif

static bool wake166_ready(sdmmc_storage_t *storage)
{
	sdmmc_t *h=storage->sdmmc;
	if (deep.resume_reason || !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1)) return false;
	u32 src=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
#ifdef EMUMMC_IDLE166
    if (deep.idle_error) return false;
    if (deep.parked) {
        if (src!=0x60000000u || !wake166_idle(h)) return false;
        if ((h->regs->hostctl2&0x7f)!=11) {
            if (!idle166_profile(h) || !idle166_switch(h,true)) {
                deep.idle_error=2;
                return false;
            }
            deep.parked=0;
            deep.returns++;
            return true; // Caller still validates source, divider and tap.
        }
        // The native host has restored SDR104. Do not use the fast path.
    }
#endif
	if (src==0xe0000004u) return true; // Normal guard verifies all remaining fields.
	if (src!=0x60000000u || deep.inplace!=2 || !deep.confirmed ||
	    deep.compare_ok!=4 || deep.compare_err || !wake166_idle(h) ||
	    (h->regs->hostctl2&0x7f)!=11 || (h->regs->clkcon&0xffc3)!=3 ||
	    ((h->regs->venclkctl>>24)&31)!=deep.trim) return false;
#ifdef EMUMMC_IDLE166
    deep.parked=0;
#endif
	deep.resume_seen++;
	deep.resume_source=src;
	deep.resume_tap=(h->regs->venclkctl>>16)&255;
	// CMD13 is command-only. CMD19 uses the host tuning engine, no DMA.
	// Never read into FS scratch buffers while a write may be pending.
	deep.resume_reason=1;
	if (!_sdmmc_storage_check_status(storage)) return false;
	deep.resume_reason=2;
	if (!sdmmc_setup_clock(h,SDHCI_TIMING_UHS_DDR166)) return false;
	sdmmc_card_clock_powersave(h,SDMMC_POWER_SAVE_DISABLE);
	usleep(2);
	deep.resume_reason=3;
	deep.search_start=get_tmr_us();
	deep.missed=deep.scans=deep.passes=deep.confirmed=0;
	if (!sdmmc_tuning_execute(h,SDHCI_TIMING_UHS_DDR200,MMC_SEND_TUNING_BLOCK) ||
	    deep.confirmed<8 || deep.tune_stop) return false;
	deep.resume_reason=4;
	if (!_sdmmc_storage_check_status(storage)) return false;
	deep.resume_reason=0;
	deep.resume_ok++;
	return true;
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
