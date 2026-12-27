// SPDX-License-Identifier: GPL-2.0-only
#pragma once
// Fixed-width little-endian wire format in the unused tail of S166.DIA.
#define W14_TAG 0x34315753u
#define W14_OFFSET 160
typedef struct {
    unsigned seq, gap_ms, write, path, stage, old_tap, tap, width, samples;
    unsigned status_queries, r1, irq, io_stage, error, us, flags;
} wake14_record;
typedef struct {
    unsigned tag, seq, mode, fault, opens, attempts, end;
    wake14_record latest, longest, first_bad;
} wake14_packet;
_Static_assert(sizeof(wake14_packet)==220 && W14_OFFSET+sizeof(wake14_packet)<511,"DIA size");
