// SPDX-License-Identifier: GPL-2.0-or-later
// Card is already in CMD6 vendor DDR mode. Changing the SDMMC1 divider
// does not change signalling. Do not reprogram the shared PLL here.
static bool v4_clock_ok(sdmmc_t *host, unsigned slow)
{
    const u32 src = CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
    const u32 pll = CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
    return host->id == SDMMC_1 && host->divisor == (slow ? 166400u : 199680u) &&
           src == (slow ? 0xe0000004u : 0xe0000003u) &&
           (pll & (PLLCX_BASE_LOCK | PLLCX_BASE_ENABLE)) == (PLLCX_BASE_LOCK | PLLCX_BASE_ENABLE) &&
           (host->regs->hostctl2 & 15) == 12 && (host->regs->clkcon & 0xffc7) == 0x107;
}

#ifdef EMUMMC_DDR200_V6
static int v6_scan(sdmmc_t *host, u32 expected)
#else
static int v4_train(sdmmc_t *host)
#endif
{
    const u64 start = get_tmr_us();
    memset(deep.maps,0,sizeof(deep.maps));
    deep.rounds = deep.win_fast = deep.win_slow = deep.tune_stop = 0;
#ifdef EMUMMC_DDR200_V5
#ifdef EMUMMC_FIXED_DDR166
#ifdef EMUMMC_CONTROL
    const unsigned slow = !deep.fast;
#else
    const unsigned slow = 1;
#endif
#elif defined(EMUMMC_DDR200_V7) && !defined(EMUMMC_DDR200_V9)
    const unsigned slow = deep.stages==1;
#else
    const unsigned slow = 0;
#endif
    deep.trim = (host->regs->venclkctl >> 24) & 31;
    deep.chip = host->t210b01;
#ifdef EMUMMC_DDR200_V6
    deep.window = deep.tap = 0;
    if (deep.trim != expected) {
        deep.tune_stop = 5;
        return 0;
    }
#else
    if (deep.trim != (host->t210b01 ? 14u : 2u)) {
        deep.tune_stop = 5;
        return 0;
    }
    if (deep.retrain) {
        // Repeat the existing 1.8V pad calibration after a fresh power cycle.
        usleep(10000);
        _sdmmc_autocal_execute(host, SDMMC_POWER_1_8);
    }
#endif
    unsigned gap=2000;
#ifdef EMUMMC_CONTROL
    if(deep.trace.extra) gap=deep.trace.gap;
#endif
#ifdef EMUMMC_DDR_PANEL
    // First group retains 2 ms. Only shorten a later stage after a clean,
    // wide preceding map. No change to per-tap timing or the retry path.
    const bool first25=full_speed22();
    const bool wide25=first25 && deep.stages && deep.stages<3 &&
        deep.widths7[deep.stages-1]>=10 && !deep.missed;
    usleep(wide25?500:gap);
    if (first25) gap=(!deep.stages || wide25)?100:250;
#else
    usleep(gap);
#endif
    {
#else
    for (unsigned slow=0;slow<2;slow++) {
        if (slow && !sdmmc_setup_clock(host,SDHCI_TIMING_UHS_DDR166)) {
            deep.tune_stop = 1;
            return 0;
        }
#endif
        if (!v4_clock_ok(host,slow)) {
            deep.tune_stop = 1;
            return 0;
        }
        sdmmc_manual_tuning_t common = { .num_iter = 128 };
#ifdef EMUMMC_DDR200_V5
#ifdef EMUMMC_DDR_PANEL
        const unsigned pass_count=group26(deep.stages);
#else
        const unsigned pass_count=4;
#endif
        for (unsigned pass=0;pass<pass_count;pass++) {
            if (pass) usleep(gap);
#ifdef EMUMMC_DDR_PANEL
            START30(scan30);
            const u32 scan_start22=(u32)get_tmr_us();
#endif
#else
        for (unsigned pass=0;pass<2;pass++) {
#endif
#ifdef EMUMMC_DDR200_V7
            u32 *map = deep.maps[pass];
#else
            u32 *map = deep.maps[2*slow+pass];
#endif
            host->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
            _sdmmc_commit_changes(host);
            host->regs->ventunctl1 = 0;
            host->regs->ventunctl0 = (host->regs->ventunctl0 & 0xffff003fU) |
                (2u << 13) | (1u << 6) | TEGRA_MMC_VNDR_TUN_CTRL0_TAP_VAL_UPDATED_BY_HW;
            host->regs->hostctl2 |= SDHCI_CTRL_EXEC_TUNING;
            _sdmmc_commit_changes(host);
            u32 first=0,count=128;
#ifdef EMUMMC_CONTROL
            // Cover both measured eyes with guard taps. Never infer a boundary outside the sweep.
            if(deep.fast && !deep.trace.extra) {first=24;count=80;}
            unsigned before_hits=deep.hit19;
#endif
            for (u32 step=0;step<count;step++) {
                u32 i=first+step;
#ifdef EMUMMC_CONTROL
                unsigned dir=deep.trace.extra?deep.trace.order:0;
                if(dir>=4){
                    // Rotate or permute all 128 positions to expose stale status and first-tap effects.
                    i=(dir==6 ? step*53u+17u : step+(dir==4?41u:83u))&127u;
                    if(pass&1)i=127-i;
                }else if((deep.fast || deep.trace.extra) &&
                   (dir==2 || (!dir && (pass&1)) || (dir==3 && !(pass&1)))) i=first+count-1-step;
#endif
                if (get_tmr_us()-start >= 300000 || !(host->regs->hostctl2 & SDHCI_CTRL_EXEC_TUNING)) {
                    deep.tune_stop = 2;
                    host->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
                    return 0;
                }
                int ok = _sdmmc_tuning_execute_once(host,MMC_SEND_TUNING_BLOCK,i);
#ifdef EMUMMC_DDR200_V8
                if (((host->regs->venclkctl>>16)&255)!=i)
                    deep.post_bad[deep.stages]++;
#endif
                deep.scans++;
#ifdef EMUMMC_DDR_PANEL
                // A missing sample invalidates the whole sweep. Do not
                // advance the tap or combine any part of an incomplete scan.
                if (!ok && training166()) {
                    deep.missed++;
                    deep.tune_stop=6;
                    host->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
                    _sdmmc_commit_changes(host);
                    return 0;
                }
#endif
#ifdef EMUMMC_CONTROL
                if(deep.fast || deep.trace.extra) {
                    deep.total19++;
                    if(!ok) {
                        deep.missed++;
                        deep.fail19=i;
                        deep.tune_stop=6;
                        host->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
                        _sdmmc_commit_changes(host);
                        return 0;
                    }
                }
#endif
                if (!ok) deep.missed++;
                else if (host->regs->hostctl2 & SDHCI_CTRL_TUNED_CLK) {
                    map[i/32] |= BIT(i%32);
                    deep.passes++;
#ifdef EMUMMC_CONTROL
                    if(deep.fast || deep.trace.extra) deep.hit19++;
#endif
                }
            }
#ifdef EMUMMC_CONTROL
            if(LAB_ACTIVE && !deep.trace.extra && deep.stages<3) {
                trace_profile *p=&deep.trace.profile[!deep.fast?0:expected==4?1:expected==7?2:3];
                p->irq[deep.stages]|=((u32)host->regs->errintsts<<16)|host->regs->norintsts;
                p->vendor[deep.stages]|=host->regs->venerrintsts;
                p->ctl[deep.stages]=host->regs->hostctl2;
            }
#endif
            host->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
            _sdmmc_commit_changes(host);
            deep.rounds++;
#ifdef EMUMMC_DDR_PANEL
            deep.scan_us22+=(u32)get_tmr_us()-scan_start22;
            END30(scan30,40+deep.stages*4+pass);
#endif
#ifdef EMUMMC_CONTROL
            if((deep.fast || deep.trace.extra) && deep.hit19-before_hits==count) {deep.tune_stop=10;return 0;}
#endif
            if (!v4_clock_ok(host,slow)) {
                deep.tune_stop = 1;
                return 0;
            }
            for (unsigned k=0;k<4;k++)
                common.result[k] = pass ? common.result[k] & map[k] : map[k];
        }
#ifdef EMUMMC_CONTROL
        if(deep.fast || deep.trace.extra) {
            // As in PHY Lab, leave the tap alone between CMD19 groups.
            unsigned length=0,peak=0;
            for(unsigned i=0;i<128;i++) {
                length=(common.result[i/32]&BIT(i%32))?length+1:0;
                if(length>peak) peak=length;
            }
            deep.window=deep.win_fast=peak;
            if(deep.missed || peak==(deep.trace.extra?128u:80u)) {deep.tune_stop=deep.missed?6:10;return 0;}
            if(peak<SDMMC_SAMPLE_WIN_SIZE_MIN) {deep.tune_stop=4;return 0;}
            return 1;
        }
#endif
        int applied = _sdmmc_manual_tuning_set_tap(host,&common);
        if (slow) deep.win_slow = deep.window;
        else deep.win_fast = deep.window;
#ifdef EMUMMC_DDR200_V5
        if (!applied || deep.missed) {
            deep.tune_stop = deep.missed ? 6 : 4;
            return 0;
        }
#else
        if (!applied) continue;
#endif
        _sdmmc_commit_changes(host);
        if (!v4_clock_ok(host,slow) || ((host->regs->venclkctl >> 16) & 255) != deep.tap) {
            deep.tune_stop = 3;
            return 0;
        }
        return 1;
    }
    deep.tune_stop = 4;
    return 0;
}

#ifdef EMUMMC_DDR200_V6
#ifdef EMUMMC_DDR200_V7
#ifdef EMUMMC_CONTROL
#define V4_EXPECTED_SAMPLES (deep.fast ? 320u : 512u)
#else
#define V4_EXPECTED_SAMPLES 512u
#endif
#include "v7_compare.inc"
#undef V4_EXPECTED_SAMPLES
#else
#include "v6_search.inc"
#endif
#endif

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
