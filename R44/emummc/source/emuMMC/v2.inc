// SPDX-License-Identifier: GPL-2.0-or-later
// Included from deep.c. All SD callbacks are serialized by the NAND mutex.
typedef struct {
    u32 src, pll, ctl, clk, tap;
} v2_regs;

static struct {
    v2_regs before, after, check, restored, active;
    unsigned generation, changed, budget, tries, busy, state, blocked;
    unsigned ddr, sdr, other, large_ddr, large_sdr, large_other;
    bool armed;
} v2;

static v2_regs v2_read_regs(void)
{
    v2_regs r = {0};
    if (!custom_driver || !sd_storage.initialized || !sd_sdmmc.regs ||
        sd_sdmmc.clock_stopped || !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1))
        return r;
    r.src = CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
    r.pll = CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
    r.ctl = sd_sdmmc.regs->hostctl2;
    r.clk = sd_sdmmc.regs->clkcon;
    r.tap = (sd_sdmmc.regs->venclkctl >> 16) & 255;
    return r;
}

static unsigned v2_mode(v2_regs r)
{
    if ((r.pll & (PLLCX_BASE_ENABLE | PLLCX_BASE_LOCK)) !=
        (PLLCX_BASE_ENABLE | PLLCX_BASE_LOCK)) return 0;
    unsigned div = r.clk & 0xffc0;
    if (r.src == 0xe0000003U && (r.ctl & 15) == 12 && div == 0x100) return 200;
#ifdef EMUMMC_DDR200_V4
    if (r.src == 0xe0000004U && (r.ctl & 15) == 12 && div == 0x100) return 166;
#endif
    if (r.src == 0x60000000U && (r.ctl & 15) == 11 && div == 0) return 104;
    return 0;
}

#ifdef EMUMMC_DDR200_V3
#include "v3.inc"
#endif

#ifdef EMUMMC_CONTROL
static void trace_finish(void);
static u32 trace_hash(const u8 *b) {
    u32 h=2166136261u;
    for(unsigned i=0;i<8192;i++) h=(h^b[i])*16777619u;
    return h;
}
static void trace_regs(u32 *a,v2_regs r) {
    a[0]=r.src;a[1]=r.pll;a[2]=r.ctl;a[3]=r.clk;a[4]=r.tap;
}
#endif
void v2_open_begin(void)
{
#ifdef EMUMMC_CONTROL
    // R11: an attempted native reopen invalidates the card status even if
    // the native controller later restores exactly the parked register image.
    if (deep.inplace==2 && sd_storage.csd.busspeed==166) {
        deep.check_pending166=deep.reopen14=1;
        deep.history14.opens++;
    }
    // A manual ON which has not committed cannot cross a controller reopen.
    // Leave a trained DDR session intact. Never request another CMD6 here.
    if (v2.armed || deep.lower==ARM_ON166) {
        v2.armed=false;
        deep.lower=0;
        deep.cap=104;
        result166=14;
    }
#endif
    if (v2.tries) return;
#ifdef EMUMMC_CONTROL
    if(deep.fast) return;
#endif // Preserve the pair associated with recovery.
    v2.armed = false;
    v2.before = v2_read_regs();
    v2.generation = attempts;
}

void v2_open_end(bool ok)
{
    if (v2.tries) return;
#ifdef EMUMMC_CONTROL
    if(deep.fast) return;
#endif
    v2.after = v2_read_regs();
    if (!ok || !custom_driver || v2.generation != attempts ||
#ifdef EMUMMC_DDR200_V4
        last_speed != 104 || v2_mode(v2.after) != 104) return;
#else
        last_speed != 200 || g_emummc_ddr200_diag != 255 ||
        v2_mode(v2.before) != 200) return;
    if (v2_mode(v2.after) == 104) v2.changed++;
#endif
    v2.armed=false; // Opening the host alone must never arm promotion.
}

bool v2_blocked(void) { return v2.blocked != 0; }
bool v2_owns_card(void) {
#ifdef EMUMMC_DDR200_V4
    if (last_speed == 104) return true;
#endif
    return v2.tries != 0;
}

#if defined(EMUMMC_DDR_PANEL) && defined(EMUMMC_DDR200_V8)
#include "recover19.inc"
#endif

// Called before a read, never on a write or inside native open. A fresh
// SD init uses the accessor DMA scratch space, which may hold pending writes.
bool v2_before_read(void)
{
#ifdef EMUMMC_DDR200_V8
    static u8 baseline[8192] __attribute__((aligned(64)));
    static u8 verify[8192] __attribute__((aligned(64)));
#endif
    if (v2.blocked) return false;
#if defined(EMUMMC_DDR_PANEL) && defined(EMUMMC_DDR200_V8) && !defined(TEST_R18_NATIVE_RESTORE)
    if(needs19())
        return recover19(baseline,verify);
#endif
#ifdef EMUMMC_CONTROL
    // R7: only an explicit request can start a normal mode transition.
    // Host timing recovery happens in wake166_ready on reads and writes.
    // R3: the first read after arming can fail and succeed on retry.
    // Do not let that retry qualify a stale promotion. Leave downshifts intact.
    if ((deep.lower==ARM_ON166 || v2.armed) && (fault166() || deep.compare_err)) {
        if(deep.lower==ARM_ON166)deep.lower=0;
        v2.armed=false;
        if(sd_storage.csd.busspeed==104)deep.cap=104;
        result166=12;
    }
    if((deep.lower==LOWER_OFF166 || deep.lower==ARM_ON166) && get_tmr_us()-lower_started>15000000ULL){
        deep.lower=0;result166=14;
    }
    if (deep.lower || deep.trip) {
        v2.armed=false;
        if (sd_storage.csd.busspeed>104) {
            if (deep.lower!=LOWER_OFF166 && !deep.trip) {
                deep.lower=0;
                result166=12;
                return true;
            }
            v2_regs host=v2_read_regs();
            if (!host.pll || !sdmmc_get_sd_inserted() || deep.idle_error || deep.resume_reason ||
                !(sd_sdmmc.regs->prnsts & SDHCI_DATA_0_LVL_MASK) ||
                (sd_sdmmc.regs->prnsts & V3_BUSY_BITS)) return true;
            // An explicit OFF coinciding with native SDR timing need not
            // restore DDR timing first. Retain all manual OFF checks.
            if(v2_mode(host)==104 && (host.ctl&0x7f)==11){
                if(!wake166_sdr_boundary(&sd_storage)){
                    latch166(3);
                    return false;
                }
            } else if (!boost_prepare_lower(&sd_storage)) return true;
            u8 id[sizeof(sd_storage.raw_cid)];
            memcpy(id,sd_storage.raw_cid,sizeof(id));
            u32 size=sd_storage.sec_cnt;
            START30(down30);
            bool direct28=false;
#if defined(SDREC) || defined(TEST_CACHE29)
            // host can still describe the parked parent. Decide only after
            // boost_prepare_lower restored the active clock and checked CMD13.
            u32 t31=(u32)get_tmr_us();
            unsigned stage31;
            if(fast28_failed)stage31=13;
            else if(!fast28_enabled)stage31=12;
            else if(deep.lower!=LOWER_OFF166 || fault166() || deep.compare_err || deep.trip)stage31=15;
            else if(v2_mode(v2_read_regs())!=166)stage31=14;
            else {
                stage31=nx_sd_lower28(baseline,verify);
                direct28=!stage31;
                if(!direct28){invalidate29();fast28_enabled=false;fast28_failed=true;}
            }
            rec_push(EV_INIT,0x28000000u|(stage31<<20)|(((u32)get_tmr_us()-t31)&0xfffff));
#endif
            if ((!direct28 && !nx_sd_initialize(true)) || !sd_storage.initialized || !sd_storage.csd.busspeed ||
                sd_storage.csd.busspeed>104 || size!=sd_storage.sec_cnt ||
                memcmp(id,sd_storage.raw_cid,sizeof(id)) ||
                (sd_storage.csd.busspeed==104 && v2_mode(v2_read_regs())!=104)) {
                v2.blocked=1;
                v2.state=3;
                return false;
            }
            END30(down30,30);
            deep.cap=104;
            deep.parked=deep.fast=0;
            deep.inplace=0;
            deep.check_pending166=0;
            deep.reopen14=0;
            deep.last_access166=0;
            deep.phase166=PH_BACK104;
            v2.state=2;
        }
        if(deep.lower==ARM_ON166 && !deep.trip && sd_storage.csd.busspeed==104 &&
           !deep.read_errors && !deep.write_errors && !deep.drift && !deep.compare_err){
            deep.cap=166;deep.fast=deep.probe=deep.confirmed=deep.tune_stop=0;
            deep.locked_trim=deep.locked_tap=deep.scan_trim=deep.scan_n=0;
            deep.compare_ok=deep.compare_err=0;
            v2.state=0;
            v2.generation=attempts;
            v2.armed=true;
            v3_start();
        }
        deep.reduced=1;
        deep.lower=0;
        return true;
    }
    if (deep.cap!=166) v2.armed=false;
    if (v2.armed && get_tmr_us()-lower_started>=15000000ULL){
        v2.armed=false;deep.cap=104;result166=14;
    }
#endif
    if (!v2.armed) return true;
#ifdef EMUMMC_DDR200_V3
    if (!v3_ready()) return true;
#ifdef SDREC
    END30(arm30,20);
    rec_push(EV_ARM_US,(u32)(get_tmr_us()-v3.start));
#endif
#else
    if (!custom_driver || !sd_storage.initialized || v2.generation != attempts ||
        sd_storage.csd.busspeed != 200 || !sd_storage.sec_cnt || !v2.budget) {
        v2.armed = false;
        return true;
    }
    v2.budget--;
    v2.check = v2_read_regs();
    if (v2_mode(v2.check) != 104) return true;
    u32 present = sd_sdmmc.regs->prnsts;
    if (!sdmmc_get_sd_power_enabled() || !sdmmc_get_sd_inserted() ||
        (present & (SDHCI_CMD_INHIBIT | SDHCI_DATA_INHIBIT | SDHCI_DOING_WRITE | SDHCI_DOING_READ)) ||
        !(present & SDHCI_DATA_0_LVL_MASK)) {
        v2.busy++;
        return true;
    }
#endif
    v2.armed = false;
#ifdef EMUMMC_DDR200_V4
#ifdef EMUMMC_DDR200_V5
#ifdef EMUMMC_DDR200_V8
    deep.compare_ok=deep.compare_err=0;
#else
    static u8 baseline[4096] __attribute__((aligned(64)));
    static u8 verify[4096] __attribute__((aligned(64)));
#endif
#else
    static u8 baseline[512] __attribute__((aligned(64)));
    static u8 verify[512] __attribute__((aligned(64)));
#endif
    v2.armed = true; // Collect a new post-command idle sample on the reference read.
    v3.good = false;
#ifdef EMUMMC_CONTROL
    u32 read_start=(u32)get_tmr_us();
#endif
    START30(verify30);
    if (!v4_probe(&sd_storage,baseline)) {
        END30(verify30,21);
        v2.armed = false;
        deep.probe = 1;
        return true;
    }
#ifdef EMUMMC_CONTROL
    if(LAB_ACTIVE) {
        deep.trace.base_us=(u32)get_tmr_us()-read_start;
        deep.trace.base_hash=trace_hash(baseline);
        suite.base56=baseline;suite.scratch56=verify;
    }
#endif
    END30(verify30,21);
    // Recheck idle with the card clock running after the baseline read.
    v3.next = 0;
    bool still_idle = v3_ready();
    v2.armed = false;
    if (!still_idle) {
        deep.probe = 2;
        return true;
    }
#endif
    if(fault166() || deep.compare_err){
        deep.cap=104;
        result166=12;
        return true;
    }
    // Each physical attempt starts from a new, checked SDR reference.
    deep.train_reason=deep.tune_stop=deep.probe=0;
    deep.phase166=PH_VERIFY;
    v2.tries++;
    u8 cid[sizeof(sd_storage.raw_cid)];
    memcpy(cid,sd_storage.raw_cid,sizeof(cid));
    u32 sectors = sd_storage.sec_cnt;
    // Full power cycle, CMD6, tuning, status and normal lower-speed retries.
#ifdef EMUMMC_DDR200_V4
    END30(verify30,22);
    bool ok = nx_sd_promote();
    END30(verify30,23);
    v2.restored = v2_read_regs();
#ifdef EMUMMC_CONTROL
#endif
    if (ok && sd_storage.initialized && sectors == sd_storage.sec_cnt &&
        !memcmp(cid,sd_storage.raw_cid,sizeof(cid))) {
        unsigned speed = sd_storage.csd.busspeed;
        if (speed == 200 || speed == 166) {
            bool verified = v2_mode(v2.restored) == speed &&
                (v2.restored.clk & SDHCI_CLOCK_CARD_EN) && v2.restored.tap == deep.tap &&
#ifdef EMUMMC_DDR200_V8
#ifdef EMUMMC_FIXED_DDR166
                #ifdef EMUMMC_CONTROL
                speed==166 && !deep.fast && sd_sdmmc.divisor==166400 &&
#else
                speed==166 && sd_sdmmc.divisor==166400 &&
#endif
#else
                speed==200 &&
#endif
                g_emummc_ddr200_diag==255 && deep.confirmed>=8;
#if defined(SDREC) || defined(TEST_PREFLIGHT)
            // Before committing DDR and before any user I/O, exercise the
            // same CMD19 check. On failure use the normal SDR reinit, CID,
            // capacity and reference readback path below. No data retry.
#if defined(SDREC) || defined(TEST_CACHE29)
            u32 trained29=deep.tap,width29=deep.confirmed;
            if(verified && !deep.cached29){
#else
            if (verified) {
#endif
                deep.active14=(wake14_record){.stage=4};
                deep.resume_reason=3;
                deep.deadline166=get_tmr_us()+80000;
#ifdef SDREC
                const u32 eye_start22=(u32)get_tmr_us();
#endif
                int e=sdmmc_check_eye14(&sd_sdmmc);
#ifdef SDREC
                rec_push(EV_EYE_US,(u32)get_tmr_us()-eye_start22);
#endif
                deep.deadline166=0;
                deep.resume_reason=0;
                deep.active14=(wake14_record){0};
                rec_push(EV_PREFLIGHT,(e&255)|((deep.tap&255)<<8)|((deep.confirmed&255)<<16));
                if(e){result166=16200+e;verified=false;deep.confirmed=0;}
            }
#endif
            END30(verify30,24);
            for (unsigned i=0;verified && i<4;i++) {
                // Pre-fill with the inverse so a stale DMA buffer cannot pass.
                for (unsigned k=0;k<sizeof(verify);k++) verify[k]=(u8)~baseline[k];
#ifdef EMUMMC_CONTROL
                read_start=(u32)get_tmr_us();
#endif
                if (!v4_probe(&sd_storage,verify)) deep.compare_err=1;
                else if (memcmp(baseline,verify,4096)) deep.compare_err=2;
                else if (memcmp(baseline+4096,verify+4096,4096)) deep.compare_err=3;
                else deep.compare_ok++;
#ifdef EMUMMC_CONTROL
                if(LAB_ACTIVE) {
                    deep.trace.read_us[i]=(u32)get_tmr_us()-read_start;
                    if(deep.compare_err!=1) deep.trace.read_hash[i]=trace_hash(verify);
                }
#endif
                END30(verify30,25+i);
                verified=!deep.compare_err;
            }
#else
                g_emummc_ddr200_diag == 255 && v4_probe(&sd_storage,verify) &&
                !memcmp(baseline,verify,sizeof(baseline));
#ifdef EMUMMC_DDR200_V5
            if (speed != 200) verified = false;
            for (unsigned i=1;verified && i<4;i++)
                verified = v4_probe(&sd_storage,verify) && !memcmp(baseline,verify,sizeof(baseline));
#endif
#endif
#if defined(SDREC) || defined(TEST_CACHE29)
            if(verified){
                extern void commit29(sdmmc_storage_t *,u32,u32);
                commit29(&sd_storage,trained29,width29);
                END30(verify30,29);
            }
#endif
            deep.probe = verified ? 3 : 4;
#ifdef EMUMMC_CONTROL
#endif
            if (!verified) {
                ok = nx_sd_init_retry(true);
                v2.restored = v2_read_regs();
                if(ok && sd_storage.csd.busspeed>104) ok=false;
            }
        }
        if (ok && sd_storage.csd.busspeed <= 104) {
#ifdef EMUMMC_DDR200_V8
            for (unsigned k=0;k<sizeof(verify);k++) verify[k]=(u8)~baseline[k];
#endif
#ifdef EMUMMC_CONTROL
            read_start=(u32)get_tmr_us();
#endif
            ok = sd_storage.initialized && sectors == sd_storage.sec_cnt &&
                 !memcmp(cid,sd_storage.raw_cid,sizeof(cid)) &&
                 v4_probe(&sd_storage,verify) && !memcmp(baseline,verify,sizeof(baseline));
#ifdef EMUMMC_CONTROL
            if(LAB_ACTIVE && ok) {
                deep.trace.back_hash=trace_hash(verify);
                deep.trace.back_us=(u32)get_tmr_us()-read_start;
            }
#endif
            if (!deep.probe) deep.probe = ok ? 5 : 6;
        }
    } else ok = false;
#else
    bool ok = nx_sd_initialize(true);
    v2.restored = v2_read_regs();
    if (ok && sd_storage.csd.busspeed == 200 &&
        (v2_mode(v2.restored) != 200 || !(v2.restored.clk & SDHCI_CLOCK_CARD_EN) ||
         v2.restored.tap != deep.tap || g_emummc_ddr200_diag != 255)) {
        // Do not issue data commands using an unverified DDR configuration.
        ok = nx_sd_init_retry(true);
        v2.restored = v2_read_regs();
    }
#endif
    if (!ok || !sd_storage.initialized || sectors != sd_storage.sec_cnt ||
        memcmp(cid,sd_storage.raw_cid,sizeof(cid)) ||
        (sd_storage.csd.busspeed == 104 && v2_mode(v2.restored) != 104)) {
        v2.blocked = 1;
        v2.state = 3;
        return false;
    }
#ifdef EMUMMC_CONTROL
    // At most one clean CMD19 data-ready timeout per explicit ON. The
    // failed DDR session has ended, and both CID and the SDR readback match.
    // Yield to the caller first. A new SDR transfer and idle check, baseline,
    // CMD6, the selected passes and four comparisons are still required.
    if (deep.tune_stop==6 && deep.train_reason==3 && !deep.train_irq &&
        !deep.train_retry && deep.phase166==PH_VERIFY && last_op==166 &&
        deep.probe==5 && sd_storage.csd.busspeed==104 && !fault166() &&
        !deep.compare_err && get_tmr_us()-lower_started<10000000ULL) {
        deep.train_retry=1;
        deep.tune_stop=0; // do not mask a new SDR baseline failure with E106
        deep.phase166=PH_ARM104;
        v2.generation=attempts;
        v2.armed=true;
        v3_start();
        return true;
    }
    deep.phase166=sd_storage.csd.busspeed==166?PH_DDR166:PH_FALLBACK;
    deep.check_pending166=0;
    deep.reopen14=0;
    deep.last_access166=sd_storage.csd.busspeed==166 ? get_tmr_us() : 0;
    if(sd_storage.csd.busspeed!=166) deep.cap=104;
#endif
    v2.state = sd_storage.csd.busspeed == 200 ? 1 : 2;
#ifdef EMUMMC_DDR200_V4
    if (sd_storage.csd.busspeed == 166) {
        v2.state = 4;
#ifdef SDREC
        rec_push(EV_DRIVER_US,(u32)(get_tmr_us()-lower_started));
#endif
    }
#endif
    return true;
}

// Sample after issuing CMD18/25, before response polling and clock gating.
void v2_transfer(unsigned blocks)
{
    if (!custom_driver || !sd_storage.initialized) return;
    v2.active = v2_read_regs();
    unsigned mode = (v2.active.clk & SDHCI_CLOCK_CARD_EN) ? v2_mode(v2.active) : 0;
    if (mode == 200) { v2.ddr++; if (blocks >= 256) v2.large_ddr++; }
#ifdef EMUMMC_DDR200_V4
    else if (mode == 166) { deep.tx166++; if (blocks >= 256) deep.large166++; }
#endif
    else if (mode == 104) { v2.sdr++; if (blocks >= 256) v2.large_sdr++; }
    else { v2.other++; if (blocks >= 256) v2.large_other++; }
}

static void v2_dump(char *out)
{
    line(out,"open_changed=%u\nrestore_tries=%u\nrestore_state=%u\nbusy_skips=%u\n"
        "tx_ddr=%u\ntx_sdr=%u\ntx_other=%u\nlarge_ddr=%u\nlarge_sdr=%u\nlarge_other=%u\n",
        v2.changed,v2.tries,v2.state,v2.busy,v2.ddr,v2.sdr,v2.other,
        v2.large_ddr,v2.large_sdr,v2.large_other);
    static const char *names[]={"pre_open","post_open","read_check","restored","last_cmd"};
    const v2_regs *regs[]={&v2.before,&v2.after,&v2.check,&v2.restored,&v2.active};
    line(out,"# reg: phase mode src pll hostctl2 clkcon tap\n");
    for (unsigned i=0;i<5;i++) {
        v2_regs r=*regs[i];
        line(out,"reg %s %u 0x%08x 0x%08x 0x%04x 0x%04x %u\n",
             names[i],v2_mode(r),r.src,r.pll,r.ctl,r.clk,r.tap);
    }
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
