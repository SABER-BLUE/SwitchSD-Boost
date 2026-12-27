// SPDX-License-Identifier: GPL-2.0-or-later
// Shared with V2's serialized, one-shot recovery, but never reset after
// returning user data: reinitialization can use the same DMA scratch buffer.
#define V3_WINDOW_US 15000000ULL
#define V3_INTERVAL_US 20000ULL
#define V3_BUSY_BITS (SDHCI_CMD_INHIBIT | SDHCI_DATA_INHIBIT | SDHCI_DOING_WRITE | SDHCI_DOING_READ)
static struct {
    u64 start, next;
    u32 checks, end, post, idle, post_present, post_clk, post_mask;
    u32 pre_present, live_present, live_clk, power, pin, mask, failed_mask;
    u32 gated, verified, mismatch, waits, elapsed;
    u32 reason[10];
    bool good;
} v3;

static void v3_start(void)
{
    memset(&v3,0,sizeof(v3));
    v3.start = get_tmr_us();
    v3.next = v3.start + V3_INTERVAL_US;
}

static bool v3_window(u64 now)
{
    if (!v2.armed) return false;
    if (now - v3.start >= V3_WINDOW_US) {
        v3.end = 1;
        v2.armed = false;
        return false;
    }
    if (!custom_driver || !sd_storage.initialized || v2.generation != attempts ||
#ifdef EMUMMC_DDR200_V4
        sd_storage.csd.busspeed != 104 || !sd_storage.sec_cnt) {
#else
        sd_storage.csd.busspeed != 200 || !sd_storage.sec_cnt) {
#endif
        v3.end = 2;
        v2.armed = false;
        return false;
    }
    return true;
}

// Bit 0 power, 1 absent, 2 command inhibit, 3 data inhibit, 4 write,
// 5 read, 6 DAT0 low, 7 unstable clock, 8 host power, 9 mode mismatch.
static u32 v3_conditions(u32 state, u32 clk)
{
    u32 m = 0;
    v3.power = sd_sdmmc.regs->pwrcon;
    bool input = sdmmc_get_sd_power_enabled();
    bool sense = !!(PINMUX_AUX(PINMUX_AUX_DMIC3_CLK) & PINMUX_INPUT_ENABLE);
    bool drive = gpio_driving_high(GPIO_PORT_E,GPIO_PIN_4);
    bool inserted = sdmmc_get_sd_inserted();
    v3.pin = input | (sense<<1) | (drive<<2) | (inserted<<3);
    // An input-disabled GPIO cannot be used for readback. Require output
    // mode, asserted latch, host power and a successful read before recovery.
    if (!(sense ? input : drive)) m |= 1;
    if (!inserted) m |= 2;
    if (state & SDHCI_CMD_INHIBIT) m |= 4;
    if (state & SDHCI_DATA_INHIBIT) m |= 8;
    if (state & SDHCI_DOING_WRITE) m |= 16;
    if (state & SDHCI_DOING_READ) m |= 32;
    if (!(state & SDHCI_DATA_0_LVL_MASK)) m |= 64;
    if ((clk & 3) != 3) m |= 128;
    if ((v3.power & 15) != (SDHCI_POWER_ON | SDHCI_POWER_180)) m |= 256;
    return m;
}

// Called before restoring the normal idle clock gate. Do not sleep, issue
// commands, or touch caller buffers at this point.
void v3_complete(bool read, bool ok)
{
    if (!v2.armed || !v3_window(get_tmr_us())) return;
    v3.good = false;
    if (!read || !ok) return;
    v3.post++;
    v3.post_present = sd_sdmmc.regs->prnsts;
    v3.post_clk = sd_sdmmc.regs->clkcon;
    v3.post_mask = v3_conditions(v3.post_present,v3.post_clk);
    if (!(v3.post_clk & SDHCI_CLOCK_CARD_EN)) v3.post_mask |= 128;
    if (v2_mode(v2.active) != 104) v3.post_mask |= 512;
    if (!v3.post_mask) {
        v3.idle++;
        v3.good = true;
    }
}

static bool v3_ready(void)
{
    u64 now = get_tmr_us();
    if (!v3_window(now)) return false;
    if (now < v3.next) {
#ifdef EMUMMC_DDR_PANEL
        // A successful fresh SDR read is required. No early retry after
        // busy pins, CMD19 failure, or during the second idle check.
        if (!v3.good || !v3.post || v3.post_mask || v3.checks || deep.train_retry ||
            deep.phase166!=PH_ARM104 || deep.cap!=166 || deep.fast ||
            deep.idle_error || deep.resume_reason || deep.parked ||
            deep.read_errors || deep.write_errors || deep.compare_err ||
            now-v3.start<2000) return false;
#else
        return false;
#endif
    }
    v3.next = now + V3_INTERVAL_US;
    v3.elapsed = (u32)((now - v3.start)/1000);
    v3.checks++;
    v2.check = v2_read_regs();
    if (v2_mode(v2.check) != 104) {
        v3.mismatch++;
        v3.mask = 512;
    } else {
        v3.pre_present = sd_sdmmc.regs->prnsts;
        v3.live_present = v3.pre_present;
        v3.live_clk = v2.check.clk;
        v3.mask = v3_conditions(v3.pre_present,v3.live_clk);
        // Reproduce the driver's normal pre-command clock enable only
        // when all non-DAT0 conditions passed and a prior read ended idle.
        if (v3.good && !(v3.mask & ~64u) && !(v3.live_clk & SDHCI_CLOCK_CARD_EN)) {
            v3.gated++;
            sd_sdmmc.regs->clkcon |= SDHCI_CLOCK_CARD_EN;
            (void)sd_sdmmc.regs->clkcon;
            usleep(2);
            v3.live_clk = sd_sdmmc.regs->clkcon;
            v3.live_present = sd_sdmmc.regs->prnsts;
            v3.mask = v3_conditions(v3.live_present,v3.live_clk);
            if (!(v3.live_clk & SDHCI_CLOCK_CARD_EN)) v3.mask |= 128;
            if (v2_mode(v2_read_regs()) != 104) v3.mask |= 512;
            sd_sdmmc.regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
            (void)sd_sdmmc.regs->clkcon;
        }
        if (!v3.good) v3.waits++;
        if (!v3.mask && v3.good && v3_window(get_tmr_us())) {
            v3.verified++;
            v3.end = 3;
            return true;
        }
    }
    if (v3.mask) {
        v3.failed_mask = v3.mask;
        for (unsigned i=0;i<10;i++) if (v3.mask & (1u<<i)) v3.reason[i]++;
    }
    v2.busy++;
    return false;
}

static void v3_dump(char *out)
{
    if (v2.armed) (void)v3_window(get_tmr_us());
    line(out,"window_end=%u\nchecks=%u\nlast_check_ms=%u\npost_reads=%u\npost_idle=%u\n"
        "post_prn=0x%08x\npost_clk=0x%04x\npost_mask=0x%x\npre_prn=0x%08x\n"
        "live_prn=0x%08x\nlive_clk=0x%04x\npower_ctl=0x%02x\npin_bits=0x%x\n"
        "last_mask=0x%x\nfailed_mask=0x%x\nclock_probes=%u\nwait_read=%u\nverified=%u\n",
        v3.end,v3.checks,v3.elapsed,v3.post,v3.idle,v3.post_present,v3.post_clk,v3.post_mask,
        v3.pre_present,v3.live_present,v3.live_clk,v3.power,v3.pin,v3.mask,
        v3.failed_mask,v3.gated,v3.waits,v3.verified);
    static const char *key[]={"power","absent","cmd","data","writing","reading","dat0","clock","voltage","mode"};
    for (unsigned i=0;i<10;i++) line(out,"skip_%s=%u\n",key[i],v3.reason[i]);
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
