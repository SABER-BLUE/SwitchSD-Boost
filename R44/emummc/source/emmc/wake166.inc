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
// The DMA path assumes v4 addressing and SDMA, even on a short idle.
static bool wake166_host(sdmmc_t *h)
{
    const u32 required=SDHCI_HOST_VERSION_4_EN|SDHCI_ADDRESSING_64BIT_EN;
    return h && h->regs && h->id==SDMMC_1 && !h->clock_stopped &&
        clock_sdmmc_is_not_reset_and_enabled(SDMMC_1) &&
        !(h->regs->swrst & (SDHCI_RESET_ALL|SDHCI_RESET_CMD|SDHCI_RESET_DATA)) &&
        (h->regs->hostctl2 & required)==required && !(h->regs->hostctl & SDHCI_CTRL_DMA_MASK);
}
// On a reopen the controller may still be restoring its own registers.
// Poll only with SDMMC1 powered and clocked. Do not program the controller.
static bool wake166_host_settled(sdmmc_t *h)
{
    const u64 start=get_tmr_us();
    while (!wake166_host(h)) {
        if (!h || h->id!=SDMMC_1 || !h->regs || h->clock_stopped ||
            !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1) || !sdmmc_get_sd_inserted() ||
            (h->regs->pwrcon&15)!=(SDHCI_POWER_ON|SDHCI_POWER_180) ||
            get_tmr_us()-start>=20000) return false;
        usleep(100);
    }
    return true;
}
static bool wake166_idle(sdmmc_t *h)
{
	if (!wake166_host(h) || !h->card_clock_enabled || !sdmmc_get_sd_inserted()) return false;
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
    return wake166_idle(h) && !(h->regs->swrst & (SDHCI_RESET_ALL|SDHCI_RESET_CMD|SDHCI_RESET_DATA)) &&
        (h->regs->prnsts & SDHCI_DATA_0_LVL_MASK) &&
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
        if(!deep.skips) rec_push(EV_SKIP,1);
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
        if (!wake166_host(h)) {rec_push(EV_LINES,1);return false;}
        if (!h->card_clock_enabled) {rec_push(EV_LINES,2);return false;}
        if (!sdmmc_get_sd_inserted()) {rec_push(EV_LINES,3);return false;}
        if ((h->regs->pwrcon&15)!=(SDHCI_POWER_ON|SDHCI_POWER_180)) {
            rec_push(EV_LINES,4);return false;
        }
        const u32 p=h->regs->prnsts;
        if ((p & SDHCI_DATA_0_LVL_MASK) &&
            !(p & (SDHCI_CMD_INHIBIT|SDHCI_DATA_INHIBIT|SDHCI_DOING_READ|SDHCI_DOING_WRITE)))
            return true;
        if (get_tmr_us()-start>=20000) {
            rec_push(EV_LINES,0x80000000u|(p&0x100303u));
            return false;
        }
        usleep(100);
    }
}

// R11: first transfer after a reopen or a gap of at least five seconds.
// A tick gap is an additional trigger, never evidence of a real sleep event.
#define WAKE166_GAP_US 5000000ULL
static bool wake166_restore_profile(sdmmc_storage_t *s, bool active)
{
    sdmmc_t *h=s->sdmmc;
    if (!s->initialized || !s->rca || !s->is_low_voltage ||
        !wake166_wait_lines(h) || !wake166_idle(h) ||
        (h->regs->swrst & (SDHCI_RESET_ALL|SDHCI_RESET_CMD|SDHCI_RESET_DATA))) return false;
    u32 source=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
    if (active)
        return source==LAB_SRC && deep.confirmed>=8 && !deep.tune_stop && idle166_profile(h);
    return source==deep.resume_source && source==0x60000000u &&
        (h->regs->hostctl2&0x7f)==11 && (h->regs->clkcon&0xffc3)==3 &&
        ((h->regs->venclkctl>>16)&255)==deep.resume_tap &&
        ((h->regs->venclkctl>>24)&31)==deep.trim;
}

// Re-query only the command line. A real R1 error is never a timeout.
// A single failed probe must not consume the whole FS request timeout.
static int wake166_query(sdmmc_storage_t *s, u64 until)
{
    const u64 limit=get_tmr_us()+20000;
    deep.deadline166=limit<until ? limit : until;
    rec_push(EV_CMD13,deep.active14.stage);
    int result=status166_query(s,&deep.r1_166);
    rec_push(EV_STATUS,deep.r1_166);
    if (deep.active14.seq) {
        deep.active14.status_queries++;
        deep.active14.r1=deep.r1_166;
    }
    if (result>0 && get_tmr_us()>=deep.deadline166) result=0;
    deep.deadline166=0;
    deep.status166=(u32)(result+1);
    rec_push(EV_PROBE_RC,deep.status166);
    return result;
}

static bool wake166_restore_status(sdmmc_storage_t *s, bool active)
{
    const u64 until=get_tmr_us()+80000;
    for (u32 attempt=0;attempt<3;attempt++) {
        if (attempt) usleep(attempt==1 ? 1000 : 4000);
        if (!wake166_restore_profile(s,active)) return false;
        if (get_tmr_us()>=until) break;
        int result=wake166_query(s,until);
        if (result<0 || !wake166_restore_profile(s,active)) return false;
        if (get_tmr_us()>=until) break;
        if (result>0) return true;
    }
    // A later independent request may retry the check on an intact profile.
    // Before tuning the native SDR image remains. After tuning, keep DDR
    // and demand CMD13 again. Never replay the data request in this loop.
    if (deep.resume_reason) latch166(10+deep.resume_reason);
    deep.resume_reason=0;
    deep.check_pending166=1;
    return false;
}

static bool wake166_card_ready(sdmmc_storage_t *s)
{
    if (deep.active14.seq) deep.active14.stage=2;
    if (wake166_restore_status(s,true)) return true;
    deep.check_pending166=1;
    latch166(11);
    return false;
}

// Log only a failed branch. Leave the order of all hardware checks intact.
#define RESTORE_STOP(code) do { rec_push(EV_RESTORE,code); return false; } while(0)
static bool wake166_restore(sdmmc_storage_t *storage, bool check_card)
{
	sdmmc_t *h=storage->sdmmc;
	if (deep.resume_reason || !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1)) RESTORE_STOP(1);
	u32 src=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
#ifdef EMUMMC_IDLE166
    if (deep.idle_error) RESTORE_STOP(2);
    if (deep.parked || src==0x60000000u) {
        if (!storage->initialized || !storage->is_low_voltage || !storage->rca ||
            deep.inplace!=2 || deep.confirmed<8 || deep.probe!=3 ||
            deep.compare_ok!=4 || deep.compare_err || !wake166_wait_lines(h)) RESTORE_STOP(3);
        src=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
        if (!wake166_idle(h)) RESTORE_STOP(4);
    }
    if (deep.parked) {
        // Native resume may have restored our exact active timing already.
        // Synchronize bookkeeping only after register and card checks.
        if (src==LAB_SRC) {
            if (!wake166_card_ready(storage)) RESTORE_STOP(5);
            deep.parked=0;
            deep.returns++;
            return true;
        }
        if (src!=0x60000000u) RESTORE_STOP(6);
        if ((h->regs->hostctl2&0x7f)!=11) {
            if (!idle166_profile(h)) RESTORE_STOP(7);
            // When native code ungates the card clock while parked, gate
            // and read back before switching the parent, as in idle166_park.
            const bool unexpected_clock=(h->regs->clkcon & SDHCI_CLOCK_CARD_EN)!=0;
            if (unexpected_clock) {
                h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
                if ((h->regs->clkcon & SDHCI_CLOCK_CARD_EN) || !idle166_profile(h) ||
                    CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=0x60000000u) RESTORE_STOP(8);
            }
            if (!idle166_switch(h,true)) {
                deep.idle_error=2;
#ifdef EMUMMC_DDR_PANEL
                latch166(6);
#endif
                RESTORE_STOP(9);
            }
            // Unexpected ungating merits a command-only check on the active
            // parent before any data command. Keep parked set on failure so
            // a retry also requires CMD13 and the complete active profile.
            if ((check_card || unexpected_clock) && !wake166_card_ready(storage))
                RESTORE_STOP(10);
            deep.parked=0;
            deep.returns++;
            // R17 path 4 is a retained, normally parked controller. Require
            // an intact profile, TUNED and a clean CMD13 before considering
            // a local check. A time gap alone never qualifies.
            wake14_record *r=&deep.active14;
            if (check_card && !unexpected_clock && r->seq && r->path==1 &&
                !r->flags && deep.last_access166 && !deep.first_fault166 &&
                r->status_queries==1 && deep.confirmed>=9 && deep.minimum<=9 &&
                deep.tap>=4 && deep.tap<=123 && (h->regs->hostctl2&0x80))
                r->path=4;
            return true; // Caller still validates source, divider and tap.
        }
        // The native host has restored SDR104. Do not use the fast path.
    }
#endif
	if (src==LAB_SRC) {
        if (check_card) return wake166_card_ready(storage);
        return wake166_wait_lines(h); // final profile checked by wake166_ready
    }
	if (src!=0x60000000u || !storage->initialized || !storage->rca || !storage->is_low_voltage ||
        deep.inplace!=2 || deep.confirmed<8 || deep.probe!=3 ||
	    deep.compare_ok!=4 || deep.compare_err || !wake166_idle(h) ||
	    (h->regs->hostctl2&0x7f)!=11 || (h->regs->clkcon&0xffc3)!=3 ||
	    (((h->regs->venclkctl>>24)&31)!=deep.trim &&
         !(LAB_FAST && ((h->regs->venclkctl>>24)&31)==14))) RESTORE_STOP(11);
#ifdef EMUMMC_IDLE166
    deep.parked=0;
#endif
	if (deep.active14.seq) {
        deep.active14.path=3;
        deep.active14.stage=2;
    }
    deep.resume_seen++;
	deep.resume_source=src;
	deep.resume_tap=(h->regs->venclkctl>>16)&255;
	// CMD13 is command-only. CMD19 uses the host tuning engine, no DMA.
	// Never read into FS scratch buffers while a write may be pending.
	deep.resume_reason=1;
	if (!wake166_restore_status(storage,false)) RESTORE_STOP(12);
	if (deep.active14.seq) deep.active14.stage=3;
    deep.resume_reason=2;
	if (!sdmmc_setup_clock(h,LAB_TIMING)) RESTORE_STOP(13);
	sdmmc_card_clock_powersave(h,SDMMC_POWER_SAVE_DISABLE);
	usleep(2);
	deep.resume_reason=3;
	deep.search_start=get_tmr_us();
	deep.missed=deep.scans=deep.passes=deep.confirmed=0;
	rec_push(EV_TUNE,1536);
    if (!sdmmc_tuning_execute(h,SDHCI_TIMING_UHS_DDR200,MMC_SEND_TUNING_BLOCK) ||
	    deep.confirmed<8 || deep.tune_stop) RESTORE_STOP(14);
	if (deep.active14.seq) {
        deep.active14.tap=deep.tap;
        deep.active14.width=deep.confirmed;
        deep.active14.samples=deep.scans;
        deep.active14.stage=5;
    }
    deep.resume_reason=4;
    if (!wake166_restore_status(storage,true)) RESTORE_STOP(15);
    deep.resume_reason=0;
	deep.resume_ok++;
    // R7: only the host timing was restored. The card stays in vendor
    // DDR. No queued downgrade, card reset or DMA probes on the next read.
	return true;
}
#undef RESTORE_STOP

static bool wake166_ready(sdmmc_storage_t *storage)
{
    // During promotion the regular reference reads use a different guard.
    const bool trained=!LAB_FAST && deep.inplace==2 && deep.probe==3;
    const u64 now=get_tmr_us();
    if (trained && (!deep.last_access166 || now-deep.last_access166>=WAKE166_GAP_US))
        deep.check_pending166=1;
    if (deep.check_pending166 && (!trained || deep.confirmed<8 ||
        deep.compare_ok!=4 || deep.compare_err)) {
        rec_push(EV_REASON,1);
        return false;
    }
    unsigned reason=0;
    if (!storage->initialized || !storage->rca || !storage->is_low_voltage) reason=2;
    else if (deep.check_pending166 && !deep.resume_reason && !deep.idle_error) {
        if (!wake166_host_settled(storage->sdmmc)) reason=3;
    } else if (!wake166_host(storage->sdmmc)) reason=4;
    if (!reason && !wake166_restore(storage,deep.check_pending166!=0)) reason=5;
    if (!reason && !idle166_profile(storage->sdmmc)) reason=6;
    if (reason) {
        rec_push(EV_REASON,reason);
        if (trained) deep.check_pending166=1;
        return false;
    }
    if (trained) {
        deep.last_access166=now;
        deep.check_pending166=0;
    }
    return true;
}

#ifdef EMUMMC_DDR_PANEL
// Only called on real data requests, never from a downshift or promotion.
static bool before14(sdmmc_storage_t *s, bool write)
{
    const u64 now=get_tmr_us(), gap=now-deep.last_access166;
    if (deep.phase166!=PH_DDR166 || LAB_FAST ||
        (!deep.reopen14 && deep.last_access166 && gap<WAKE166_GAP_US))
        return wake166_ready(s);
    wake14_record *r=&deep.active14;
    deep.started14=now;
    *r=(wake14_record){
        .seq=++deep.history14.attempts,.stage=1,.write=write,.old_tap=deep.tap,
        .path=deep.parked?1:2,.flags=deep.reopen14,
        .gap_ms=gap/1000>0xffffffffu?0xffffffffu:(u32)(gap/1000)
    };
    rec_push(EV_CHECK,(r->gap_ms&0x3fffffffU)|((u32)write<<30)|((!!r->flags)*0x80000000U));
    deep.check_pending166=1;
    if (!wake166_ready(s)) {
        if (r->stage==3) {
            r->samples=deep.scans;
            r->irq=deep.train_irq;
        }
        return false;
    }
    deep.reopen14=0;
    // Native SDR host recovery already trained 1536 points and checked status.
    // R18: only a retained READ can use the trained tap directly. The
    // real CMD18 has its own response, transfer-complete and error gates.
    // Writes still require the R17 check. No reference DMA into FS buffers.
    if (r->path==4 && !write && !deep.tune_stop && !deep.drive &&
        !deep.trace.active && !s->sdmmc->powersave_enabled &&
        !s->sdmmc->regs->errintsts && !(s->sdmmc->regs->norintsts & 0x8000u)) {
        r->path=5;
        r->tap=deep.tap;
        rec_push(EV_KEEP,deep.tap | (deep.confirmed<<8));
    } else if (r->path!=3) {
        r->stage=4;
        deep.check_pending166=1;
        deep.resume_reason=3;
        deep.deadline166=get_tmr_us()+80000;
        rec_push(EV_TUNE,r->path==4?19:257);
        int error=sdmmc_check_eye14(s->sdmmc);
        deep.deadline166=0;
        rec_push(EV_TUNE_RC,(error&255)|((deep.confirmed&255)<<8)|((deep.tap&255)<<16));
        if (error) {
            deep.confirmed=0;
            latch166(error);
            return false; // leave resume_reason set, do not resume on a partial sweep
        }
        deep.resume_reason=0;
        r->stage=5;
        if (!wake166_restore_status(s,true)) {
            latch166(25);
            return false;
        }
        deep.check_pending166=0;
    }
    r->stage=6;
    return true;
}

static void finish14(bool ok)
{
    wake14_record *r=&deep.active14;
    if (!r->seq) return;
    r->us=(u32)(get_tmr_us()-deep.started14);
    if (!ok) {
        if (r->stage==7) {
            r->io_stage=deep.failed_stage166;
            r->irq=deep.failed_irq166;
        }
        r->error=deep.first_fault166?deep.first_fault166:(r->write?16302:16301);
    } else r->stage=8;
    rec_push(EV_END,((r->stage&15)<<28)|((r->path&15)<<24)|(r->us>0xffffffu?0xffffffu:r->us));
    wake14_packet *p=&deep.history14;
    p->latest=*r;
    if (!p->longest.seq || r->gap_ms>p->longest.gap_ms) p->longest=*r;
    if (!ok && !p->first_bad.seq) p->first_bad=*r;
    r->seq=0;
}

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
    if (wake166_query(s,get_tmr_us()+20000)!=1) {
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
        wake166_query(s,get_tmr_us()+20000)==1 && idle166_profile(s->sdmmc);
}
#endif

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
