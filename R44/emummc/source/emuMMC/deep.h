// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "rec.h"
// Offline R14 has no Lab commands. Exclude the dormant scan buffers.
#define LAB_ACTIVE 0
#define LAB_DIRECT 0
#ifdef EMUMMC_DDR200_DEEP
#include "../utils/types.h"
#include "trace46.h"
#include "wake14.h"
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
    // R11: independent of the clock-parent bookkeeping in parked.
    u64 last_access166;
    u32 check_pending166;
    u32 reopen14;
    u64 started14;
    wake14_packet history14;
    wake14_record active14;
    // R13: shared only within the SD controller lock. No additional thread.
    u32 reject166;
    u64 deadline166;
    u32 failed_stage166, failed_irq166, stop166, status166, r1_166;
    // Snapshot survives SDR fallback, which zeroes deep.missed.
    u32 scan_us22, reset_ticks23, avail_ticks23, points23, slow24, peak24;
    u32 level26, rounds26; // Selected 256-point units, frozen total passes for the active training.
    u32 cached29, wake29;
    u32 native26; // Independent full re-training after a native host reset.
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
static inline unsigned count26(void) {
    return deep.level26>=1 && deep.level26<=6 ? deep.level26*256u : 1536u;
}
// Spread ordered full 128-tap maps evenly, skipping only empty groups.
static inline unsigned group26(unsigned j) {
    return deep.rounds26 ? (deep.rounds26+2-j)/3 : 4;
}
static inline bool training166(void) {
    return !deep.fast && (deep.phase166==PH_VERIFY || deep.resume_reason==3);
}
// Restrict shortened inter-pass delays to the first in-place DDR166 attempt.
static inline bool full_speed22(void) {
    return deep.phase166==PH_VERIFY && deep.inplace==1 && deep.cap==166 &&
           !deep.fast && !deep.train_retry && !deep.resume_reason &&
           !deep.trace.active && !deep.trace.extra;
}
// R25: only the post-training eye check of an uncommitted first switch.
// Retained/parked recovery and retry paths keep their original pacing.
static inline bool fast_eye25(void) {
#if defined(SDREC) || defined(TEST_CACHE29)
    if(deep.active14.stage==4 && deep.active14.path==4 && deep.wake29 &&
       deep.phase166==PH_VERIFY && deep.inplace==1 && deep.cap==166 &&
       deep.resume_reason==3 && !deep.fast && !deep.train_retry &&
       !deep.trace.active && !deep.trace.extra)return true;
#endif
    return deep.active14.stage==4 && deep.active14.path==0 &&
           deep.phase166==PH_VERIFY && deep.inplace==2 && deep.cap==166 &&
           deep.resume_reason==3 && deep.confirmed>=10 && deep.stages==(deep.rounds26==2?2u:3u) &&
           !deep.train_retry && !deep.fast && !deep.trace.active && !deep.trace.extra;
}
static inline void latch166(u32 why) {
    if(!deep.first_fault166){
        deep.first_fault166=16000+100*deep.phase166+why;
        rec_push(EV_LATCH,deep.first_fault166);
    }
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
