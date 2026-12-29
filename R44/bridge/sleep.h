// SPDX-License-Identifier: GPL-2.0-only
#pragma once
// Last 25 rows of a v3 frame, requested by the 1.1 SleepTrace PC client only.
#include <stdbool.h>
#include "control.h"
#include "desk.h"
#define SL_MAGIC 0x32504c53u
#define SL_INFO 0x53540002u
typedef struct { uint32_t magic,rc,head,count,hz,reserved[3],rows[36][8]; } SleepWire;
_Static_assert(sizeof(SleepWire)<=25*sizeof(Row),"SleepWire bounds");
static uint32_t kernel_head(uint32_t *head){
    uint64_t v=0;
    uint32_t rc=svcGetInfo(&v,SL_INFO,0,0);
    *head=0;
    if(rc)return rc;
    if((v>>32)!=SL_MAGIC)return 0xBAD10001;
    *head=(uint32_t)v;
    return 0;
}
