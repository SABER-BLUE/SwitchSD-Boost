// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifdef EMUMMC_DDR200_DEEP
#include "../utils/types.h"
typedef struct {
    u32 window, tap, scans, missed, passes;
    u32 power_restarts, recovery, read_errors, write_errors, irq, irq_last, bounce;
    u32 open_count;
#ifdef EMUMMC_DDR200_V4
    u32 maps[4][4], rounds, win_fast, win_slow, tune_stop;
    u32 probe, tx166, large166;
#ifdef EMUMMC_DDR200_V5
#ifdef EMUMMC_DDR200_V6
    u32 requested, widths[4][3], scanned, confirmed, budget_hit;
    u64 search_start;
#ifdef EMUMMC_DDR200_V7
#ifdef EMUMMC_DDR200_V8
#ifdef EMUMMC_DDR200_V9
    u32 pad_restore, pad_status, pad_cfg;
#endif
    u32 phy[3][12], samples[3], pre_bad[3], post_bad[3], phy_count;
#ifdef EMUMMC_WAKE166
#ifdef EMUMMC_IDLE166
    u32 parked, parks, returns, skips, idle_error;
#endif
    u32 inplace, resume_seen, resume_ok, resume_reason, resume_source, resume_tap;
#endif
    u32 train_cal[4], cal_runs, cal_timeouts, cal_status, cal_failed, compare_ok, compare_err;
#endif
    u32 stages, widths7[3], bands[3][4];
#endif
#endif
    u32 retrain, initial_win, card_drv, host_drv, drive, trim, chip, drift, checked;
#endif
#endif
} deep_state;
extern deep_state deep;
#ifdef EMUMMC_DDR200_V2
#ifdef EMUMMC_DDR200_V3
void v3_complete(bool read, bool ok);
#endif
void v2_open_begin(void);
void v2_open_end(bool ok);
bool v2_before_read(void);
bool v2_blocked(void);
bool v2_owns_card(void);
void v2_transfer(unsigned blocks);
#endif
void deep_attempt(u32 mode, int success);
void deep_register(bool mounted);
void deep_command(bool write, u32 sectors, u64 start, int ok);
void deep_io(bool sd, bool write, u32 sectors, u64 start, int ok);
void deep_report(void *buf, u64 length, u32 sector, u32 count);
#endif

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
