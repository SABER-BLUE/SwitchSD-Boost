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
    const unsigned slow = 1;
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
    usleep(2000);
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
        for (unsigned pass=0;pass<4;pass++) {
            if (pass) usleep(2000);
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
            for (u32 i=0;i<128;i++) {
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
                if (!ok) deep.missed++;
                else if (host->regs->hostctl2 & SDHCI_CTRL_TUNED_CLK) {
                    map[i/32] |= BIT(i%32);
                    deep.passes++;
                }
            }
            host->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
            _sdmmc_commit_changes(host);
            deep.rounds++;
            if (!v4_clock_ok(host,slow)) {
                deep.tune_stop = 1;
                return 0;
            }
            for (unsigned k=0;k<4;k++)
                common.result[k] = pass ? common.result[k] & map[k] : map[k];
        }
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
#include "v7_compare.inc"
#else
#include "v6_search.inc"
#endif
#endif

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
