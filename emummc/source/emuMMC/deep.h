// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifdef EMUMMC_DDR200_DEEP
#include "../utils/types.h"
#include "trace46.h"
typedef struct {
#ifdef EMUMMC_CONTROL
    trace46 trace;
    u32 cap, minimum, keep, limit, fast, fastwin,locked_trim,locked_tap,scan_trim,scan_w[3],scan_n,hit19,total19,fail19,ref166,pin19,hits[3], streak, trip, lower, reduced;
#endif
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
#ifdef EMUMMC_DDR_PANEL
    u32 first_fault166, phase166;
    // Snapshot survives SDR fallback, which zeroes deep.missed.
    u32 train_reason, train_pass, train_tap, train_irq, train_retry;
    u32 io_stage, read_stage, read_irq, read_blocks, read_outcome;
#endif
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
#ifdef EMUMMC_CONTROL
// R7 has no automatic wake transition.
enum { LOWER_OFF166=1, ARM_ON166=3 };
#endif
#ifdef EMUMMC_DDR_PANEL
enum { READ_UNKNOWN, READ_FAILED, READ_RETRIED, READ_REINIT };
// R3: fields are sticky for this boot. No extra hardware access or logging I/O.
enum { PH_BOOT104, PH_ARM104, PH_VERIFY, PH_DDR166, PH_LOWER, PH_BACK104, PH_FALLBACK };
static inline void latch166(u32 why) {
    if(!deep.first_fault166)
        deep.first_fault166=16000+100*deep.phase166+why;
}
static inline u32 fault166(void) {
    if(!deep.first_fault166){
        if(deep.idle_error)latch166(deep.idle_error==1?5:6);
        else if(deep.resume_reason)latch166(10+deep.resume_reason);
        else if(deep.drift)latch166(4);
        else if(deep.trip)latch166(7);
        else if(deep.read_errors)latch166(1);
        else if(deep.write_errors)latch166(2);
    }
    return deep.first_fault166;
}
#endif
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
#ifdef EMUMMC_CONTROL
void boost_read_slice(void);
void boost_io(void *buf,u64 length,u32 sector,u32 count,bool write,u64 start,int ok);
#endif
void deep_report(void *buf, u64 length, u32 sector, u32 count);
#endif

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
