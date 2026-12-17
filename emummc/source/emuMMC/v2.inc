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

void v2_open_begin(void)
{
    if (v2.tries) return; // Preserve the pair associated with recovery.
    v2.armed = false;
    v2.before = v2_read_regs();
    v2.generation = attempts;
}

void v2_open_end(bool ok)
{
    if (v2.tries) return;
    v2.after = v2_read_regs();
    if (!ok || !custom_driver || v2.generation != attempts ||
#ifdef EMUMMC_DDR200_V4
        last_speed != 104 || v2_mode(v2.after) != 104) return;
#else
        last_speed != 200 || g_emummc_ddr200_diag != 255 ||
        v2_mode(v2.before) != 200) return;
    if (v2_mode(v2.after) == 104) v2.changed++;
#endif
    v2.armed = true;
#ifdef EMUMMC_DDR200_V3
    v3_start();
#else
    v2.budget = 8;
#endif
}

bool v2_blocked(void) { return v2.blocked != 0; }
bool v2_owns_card(void) {
#ifdef EMUMMC_DDR200_V4
    if (last_speed == 104) return true;
#endif
    return v2.tries != 0;
}

// Called before a read, never on a write or inside native open. A fresh
// SD init uses the accessor DMA scratch space, which may hold pending writes.
bool v2_before_read(void)
{
    if (v2.blocked) return false;
    if (!v2.armed) return true;
#ifdef EMUMMC_DDR200_V3
    if (!v3_ready()) return true;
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
    static u8 baseline[8192] __attribute__((aligned(64)));
    static u8 verify[8192] __attribute__((aligned(64)));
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
    if (!v4_probe(&sd_storage,baseline)) {
        v2.armed = false;
        deep.probe = 1;
        return true;
    }
    // Recheck idle with the card clock running after the baseline read.
    v3.next = 0;
    bool still_idle = v3_ready();
    v2.armed = false;
    if (!still_idle) {
        deep.probe = 2;
        return true;
    }
#endif
    v2.tries++;
    u8 cid[sizeof(sd_storage.raw_cid)];
    memcpy(cid,sd_storage.raw_cid,sizeof(cid));
    u32 sectors = sd_storage.sec_cnt;
    // Full power cycle, CMD6, tuning, status and normal lower-speed retries.
#ifdef EMUMMC_DDR200_V4
    bool ok = nx_sd_promote();
    v2.restored = v2_read_regs();
    if (ok && sd_storage.initialized && sectors == sd_storage.sec_cnt &&
        !memcmp(cid,sd_storage.raw_cid,sizeof(cid))) {
        unsigned speed = sd_storage.csd.busspeed;
        if (speed == 200 || speed == 166) {
            bool verified = v2_mode(v2.restored) == speed &&
                (v2.restored.clk & SDHCI_CLOCK_CARD_EN) && v2.restored.tap == deep.tap &&
#ifdef EMUMMC_DDR200_V8
#ifdef EMUMMC_FIXED_DDR166
                speed==166 && sd_sdmmc.divisor==166400 &&
#else
                speed==200 &&
#endif
                g_emummc_ddr200_diag==255 && deep.confirmed>=8;
            for (unsigned i=0;verified && i<4;i++) {
                // Pre-fill with the inverse so a stale DMA buffer cannot pass.
                for (unsigned k=0;k<sizeof(verify);k++) verify[k]=(u8)~baseline[k];
                if (!v4_probe(&sd_storage,verify)) deep.compare_err=1;
                else if (memcmp(baseline,verify,4096)) deep.compare_err=2;
                else if (memcmp(baseline+4096,verify+4096,4096)) deep.compare_err=3;
                else deep.compare_ok++;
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
            deep.probe = verified ? 3 : 4;
            if (!verified) {
                ok = nx_sd_init_retry(true);
                v2.restored = v2_read_regs();
            }
        }
        if (ok && sd_storage.csd.busspeed <= 104) {
#ifdef EMUMMC_DDR200_V8
            for (unsigned k=0;k<sizeof(verify);k++) verify[k]=(u8)~baseline[k];
#endif
            ok = sd_storage.initialized && sectors == sd_storage.sec_cnt &&
                 !memcmp(cid,sd_storage.raw_cid,sizeof(cid)) &&
                 v4_probe(&sd_storage,verify) && !memcmp(baseline,verify,sizeof(baseline));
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
    v2.state = sd_storage.csd.busspeed == 200 ? 1 : 2;
#ifdef EMUMMC_DDR200_V4
    if (sd_storage.csd.busspeed == 166) v2.state = 4;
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
