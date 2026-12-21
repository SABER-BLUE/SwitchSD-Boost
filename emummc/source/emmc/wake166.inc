// SPDX-License-Identifier: GPL-2.0-or-later
// A host profile change is observable here, not a system sleep notification.
#ifdef EMUMMC_CONTROL
#define LAB_FAST (deep.fast)
#else
#define LAB_FAST 0
#endif
#define LAB_SPEED (LAB_FAST ? 200u : 166u)
#define LAB_DIV (LAB_FAST ? 199680u : 166400u)
#define LAB_SRC (LAB_FAST ? 0xe0000003u : 0xe0000004u)
#define LAB_TIMING SDHCI_TIMING_UHS_DDR166 /* DDR200 starts with a reference sweep */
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
        (h->regs->clkcon & 0xffc3)==0x103 && h->divisor==LAB_DIV &&
        ((h->regs->venclkctl>>16)&0x1fff)==(deep.tap|(deep.trim<<8));
}

static bool idle166_switch(sdmmc_t *h, bool active)
{
    u32 freq=0;
    if ((h->regs->clkcon & SDHCI_CLOCK_CARD_EN) ||
        !clock_sdmmc_config_clock_source(&freq,SDMMC_1,active?(LAB_FAST?400000:332800):200000))
        return false;
    usleep(2);
    return freq==(active?LAB_DIV*2:199680) &&
        CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)==(active?LAB_SRC:0x60000000u) &&
        (h->regs->clkcon & 0xffc7)==0x103;
}

void idle166_park(sdmmc_storage_t *s)
{
    if (!s->initialized || s->csd.busspeed!=LAB_SPEED || deep.inplace!=2 ||
        deep.compare_ok!=4 || deep.compare_err || deep.parked ||
        deep.resume_reason || deep.idle_error || deep.confirmed<8) return;
    sdmmc_t *h=s->sdmmc;
    if (!idle166_profile(h) || CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=LAB_SRC) {
        deep.skips++;
        return;
    }
    h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
    if (!idle166_switch(h,false)) {
        deep.idle_error=1;
#ifdef EMUMMC_DDR_PANEL
        latch166(5);
#endif
        return;
    }
    deep.parked=1;
    deep.parks++;
}
#endif

// R8: an idle clock source is shared with the native SDR host. Wait only
// for transient bus activity, never for card insertion or power restoration.
// Leave a timeout retryable. No CMD/DMA, PLL or protocol changes in this loop.
static bool wake166_wait_lines(sdmmc_t *h)
{
    const u64 start=get_tmr_us();
    for (;;) {
        if (!h || !h->regs || h->clock_stopped || !h->card_clock_enabled ||
            !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1) || !sdmmc_get_sd_inserted() ||
            (h->regs->pwrcon&15)!=(SDHCI_POWER_ON|SDHCI_POWER_180)) return false;
        const u32 p=h->regs->prnsts;
        if ((p & SDHCI_DATA_0_LVL_MASK) &&
            !(p & (SDHCI_CMD_INHIBIT|SDHCI_DATA_INHIBIT|SDHCI_DOING_READ|SDHCI_DOING_WRITE)))
            return true;
        if (get_tmr_us()-start>=20000) return false;
        usleep(100);
    }
}

static bool wake166_ready(sdmmc_storage_t *storage)
{
	sdmmc_t *h=storage->sdmmc;
	if (deep.resume_reason || !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1)) return false;
	u32 src=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
#ifdef EMUMMC_IDLE166
    if (deep.idle_error) return false;
    if (deep.parked || src==0x60000000u) {
        if (!storage->initialized || !storage->is_low_voltage || !storage->rca ||
            deep.inplace!=2 || deep.confirmed<8 || deep.probe!=3 ||
            deep.compare_ok!=4 || deep.compare_err || !wake166_wait_lines(h)) return false;
        src=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
        if (!wake166_idle(h)) return false;
    }
    if (deep.parked) {
        // Native resume may have restored our exact active timing already.
        // Synchronize bookkeeping only after register and card checks.
        if (src==LAB_SRC) {
            if (!idle166_profile(h) || !_sdmmc_storage_check_status(storage) ||
                !wake166_wait_lines(h) || !idle166_profile(h) ||
                CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=LAB_SRC) return false;
            deep.parked=0;
            deep.returns++;
            return true;
        }
        if (src!=0x60000000u) return false;
        if ((h->regs->hostctl2&0x7f)!=11) {
            if (!idle166_profile(h)) return false;
            // When native code ungates the card clock while parked, gate
            // and read back before switching the parent, as in idle166_park.
            const bool unexpected_clock=(h->regs->clkcon & SDHCI_CLOCK_CARD_EN)!=0;
            if (unexpected_clock) {
                h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
                if ((h->regs->clkcon & SDHCI_CLOCK_CARD_EN) || !idle166_profile(h) ||
                    CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=0x60000000u) return false;
            }
            if (!idle166_switch(h,true)) {
                deep.idle_error=2;
#ifdef EMUMMC_DDR_PANEL
                latch166(6);
#endif
                return false;
            }
            // Unexpected ungating merits a command-only check on the active
            // parent before any data command. Keep parked set on failure so
            // a retry also requires CMD13 and the complete active profile.
            if (unexpected_clock && (!idle166_profile(h) ||
                !_sdmmc_storage_check_status(storage) || !wake166_wait_lines(h) ||
                !idle166_profile(h) || CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=LAB_SRC))
                return false;
            deep.parked=0;
            deep.returns++;
            return true; // Caller still validates source, divider and tap.
        }
        // The native host has restored SDR104. Do not use the fast path.
    }
#endif
	if (src==LAB_SRC) return true; // Normal guard verifies all remaining fields.
	if (src!=0x60000000u || !storage->initialized || !storage->rca || !storage->is_low_voltage ||
        deep.inplace!=2 || deep.confirmed<8 || deep.probe!=3 ||
	    deep.compare_ok!=4 || deep.compare_err || !wake166_idle(h) ||
	    (h->regs->hostctl2&0x7f)!=11 || (h->regs->clkcon&0xffc3)!=3 ||
	    (((h->regs->venclkctl>>24)&31)!=deep.trim &&
         !(LAB_FAST && ((h->regs->venclkctl>>24)&31)==14))) return false;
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
	if (!sdmmc_setup_clock(h,LAB_TIMING)) return false;
	sdmmc_card_clock_powersave(h,SDMMC_POWER_SAVE_DISABLE);
	usleep(2);
	deep.resume_reason=3;
	deep.search_start=get_tmr_us();
	deep.missed=deep.scans=deep.passes=deep.confirmed=0;
	if (!sdmmc_tuning_execute(h,SDHCI_TIMING_UHS_DDR200,MMC_SEND_TUNING_BLOCK) ||
	    deep.confirmed<8 || deep.tune_stop) return false;
	deep.resume_reason=4;
    if (!_sdmmc_storage_check_status(storage) || !wake166_wait_lines(h) ||
        CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=LAB_SRC ||
        !idle166_profile(h)) return false;
    deep.resume_reason=0;
	deep.resume_ok++;
    // R7: only the host timing was restored. The card stays in vendor
    // DDR. No queued downgrade, card reset or DMA probes on the next read.
	return true;
}

#ifdef EMUMMC_DDR_PANEL
// Used only on a requested downshift at a read boundary. An idle parked DDR
// host shares this source, but has DDR signalling and divider 0x100.
static bool wake166_sdr_profile(sdmmc_t *h)
{
    return wake166_idle(h) &&
        CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)==0x60000000u &&
        (h->regs->hostctl2 & 0x7f)==11 &&
        (h->regs->clkcon & 0xffc3)==3;
}

bool wake166_sdr_boundary(sdmmc_storage_t *s)
{
    sdmmc_t *h=s->sdmmc;
    if (!s->initialized || !s->rca || !s->is_low_voltage ||
        s->csd.busspeed!=166 || deep.fast || deep.inplace!=2 ||
        deep.idle_error || deep.resume_reason || !h)
        return false;
    // Only a detected native transition can incur this wait. Never start
    // a power cycle while DAT0 is busy or another command is active.
    u64 start=get_tmr_us();
    while (!wake166_sdr_profile(h) || !(h->regs->prnsts & SDHCI_DATA_0_LVL_MASK)) {
        if (!sdmmc_get_sd_inserted() || get_tmr_us()-start>=20000) return false;
        usleep(100);
    }
    // CMD13 uses only the command line. Recheck after the command.
    if (!_sdmmc_storage_check_status(s)) {
        latch166(11);
        return false;
    }
    return wake166_sdr_profile(h) && (h->regs->prnsts & SDHCI_DATA_0_LVL_MASK);
}
#endif

#ifdef EMUMMC_CONTROL
bool boost_prepare_lower(sdmmc_storage_t *s)
{
    // CMD0 must not run from the parked parent. Restore and check CMD13 first.
    return s->initialized && s->csd.busspeed==LAB_SPEED && wake166_ready(s) &&
        idle166_profile(s->sdmmc) && CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)==LAB_SRC &&
        _sdmmc_storage_check_status(s) && idle166_profile(s->sdmmc);
}
#endif

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
