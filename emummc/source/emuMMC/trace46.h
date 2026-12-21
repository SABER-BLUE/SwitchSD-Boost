// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "plan57.h"
typedef struct {
    u32 phy[12], irq[3], vendor[3], ctl[3], bits[12][4], us[3], done[3], samples[3], bad[3], widths[3];
} trace_profile;
typedef struct {
    trace_profile profile[4];
    u32 extra,early,tap_wait,gap,order,late,pre_reset,post_reset,gate_wait;
    u32 active,request,start,base_us,base_hash,diag,irq,present,ctl,vendor,why,failed,pass;
    u32 before[5],after[5],read_us[4],read_hash[4],back_hash,back_us;
} trace46;
#define LEG51 16
#define CASES51 (2*LEG51)
typedef struct {
    u32 count,reason,elapsed;
    u32 ab[CASES51][24],eye[CASES51][4][4];
    u32 drive54[11], id57, job59, mode59, edge57[4], changed57;
    u32 power[8],window53,pin_before,pin_after;
    u32 direct,mid_hash,second,diag2,pto_skip,pto_fault,bad_khz;
    // Only valid while the driver owns both SDR scratch buffers.
    unsigned char *base56,*scratch56;
    // Last active PTO sample. Retain the first skipped or failing measurement,
    // even if the scan aborted before suite.count was incremented.
    u32 monitor58[16],raw_ctrl58,raw_status58;
    u32 pto591[2][18]; // most recent good measurement and current attempt
    u32 high56[4],proof[4][17],transition[2][3][6],afterpll[CASES51];
    u32 cfg62;
    // first transition, SDR reconstruction, direct transition, final SDR
    u32 stage63,counts63[4],cmd63[4][6][8],ocr63[2],when63[4];
    unsigned char reply63[3][64];
    u32 state61[CASES51][2];
    u32 phy64[4][2][8], compact64[4];
    u32 obs[CASES51+1][16],native[2][10],entry[2][12],pins[2][6],cmd6[2][2][5];
} suite50;
extern suite50 suite;
