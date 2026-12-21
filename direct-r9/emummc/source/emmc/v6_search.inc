// SPDX-License-Identifier: GPL-2.0-or-later
// No data transfers during this search. Only change SDMMC1 trim while gated.
static int v6_select(sdmmc_t *host, u32 trim)
{
    if (get_tmr_us()-deep.search_start >= 3000000) {
        deep.budget_hit=1;
        deep.tune_stop=8;
        return 0;
    }
    if (!v4_clock_ok(host,0) || !_sdmmc_wait_cmd_data_inhibit(host,true) ||
        (host->regs->hostctl2 & 0x7f) != (12u | (deep.drive<<4))) {
        deep.tune_stop=1;
        return 0;
    }
    if (((host->regs->venclkctl >> 24)&31) != trim) {
        host->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
        _sdmmc_commit_changes(host);
        if (host->regs->clkcon & SDHCI_CLOCK_CARD_EN) {
            deep.tune_stop=5;
            return 0;
        }
        host->regs->venclkctl=(host->regs->venclkctl & ~0x1f000000u) | (trim<<24);
        _sdmmc_commit_changes(host);
        host->regs->clkcon |= SDHCI_CLOCK_CARD_EN;
        _sdmmc_commit_changes(host);
    }
    int ok=v6_scan(host,trim);
    if (((host->regs->venclkctl >> 24)&31)!=trim) {
        deep.tune_stop=5;
        return 0;
    }
    return ok;
}

static int v4_train(sdmmc_t *host)
{
    const unsigned trims[]={host->t210b01 ? 14u : 2u,13,15};
    const unsigned n=host->t210b01 ? 3 : 1;
    if (!v4_clock_ok(host,0) || deep.drive>3 || deep.drive!=deep.requested) {
        deep.tune_stop=1;
        return 0;
    }
    if (((host->regs->venclkctl>>24)&31)!=trims[0]) {
        deep.tune_stop=5;
        return 0;
    }
    if (deep.retrain) {
        usleep(10000);
        _sdmmc_autocal_execute(host, SDMMC_POWER_1_8);
    }
    sdmmc_manual_tuning_t stable = { .num_iter=128 };
    deep.confirmed=0;
    unsigned best=0;
    for (unsigned i=0;i<n;i++) {
        int ok=v6_select(host,trims[i]);
        if (!ok && deep.tune_stop!=4) return 0;
        deep.scanned |= 1u << (3*deep.drive+i);
        deep.widths[deep.drive][i]=deep.win_fast;
        if (!deep.drive && !i) deep.initial_win=deep.win_fast;
        if (ok && (!i || deep.win_fast>deep.widths[deep.drive][best])) {
            best=i;
            for (unsigned k=0;k<4;k++)
                stable.result[k]=deep.maps[0][k]&deep.maps[1][k]&deep.maps[2][k]&deep.maps[3][k];
        }
    }
    if (deep.widths[deep.drive][best]<SDMMC_SAMPLE_WIN_SIZE_MIN) return 0;
    // Require an independent confirmation before permitting any data command.
    if (!v6_select(host,trims[best])) return 0;
    for (unsigned k=0;k<4;k++)
        stable.result[k]&=deep.maps[0][k]&deep.maps[1][k]&deep.maps[2][k]&deep.maps[3][k];
    if (!_sdmmc_manual_tuning_set_tap(host,&stable)) {
        deep.tune_stop=9;
        return 0;
    }
    _sdmmc_commit_changes(host);
    if (!v4_clock_ok(host,0) || ((host->regs->venclkctl>>16)&0x1fff)!=(deep.tap|(deep.trim<<8))) {
        deep.tune_stop=3;
        return 0;
    }
    deep.confirmed=deep.window;
    return 1;
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
