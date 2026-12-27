// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdint.h>
typedef uint32_t RecWord;
#define PROBE_TAG 0x37505253u
#define PROBE_OFFSET 384
#define REC_HELLO 0x33485253u
typedef struct {
    RecWord tag,seq,entered,create,start,worker,stage,tries,connect,send,reply,good;
    RecWord ack,total,lost,boot,boot_hi,first_create,end;
} DriverProbe;
_Static_assert(PROBE_OFFSET+sizeof(DriverProbe)<511,"DIA bound");
enum { R_START=1,R_CONNECT,R_BACKOFF,R_HELLO,R_SEND,R_ACTIVE,R_REJECT };
#define REC_PORT "ssbrec18"
enum { REC_TAG=0x37525353, REC_WIRE=0x31425253, REC_POLL=0x31515253 };
// R27 uses a distinct batch tag. A normal/old ack never grants an upshift.
enum { G_LOCK=0, G_CAL=1, G_READY=2, G_WAKE=3, G_STOP=4 };
#if defined(SDREC) && !defined(DEEP_TEST)
unsigned rec_gate27(void);
#elif defined(TEST_LEVEL26)
static unsigned mock_gate27=G_READY;
#define rec_gate27() mock_gate27
#else
#define rec_gate27() G_READY
#endif
enum { EV_BOOT=1, EV_OPEN, EV_OPEN_RC, EV_CLOSE, EV_FS_READ, EV_FS_WRITE,
       EV_IO_READ, EV_IO_WRITE, EV_OK, EV_FAIL, EV_CMD13, EV_TUNE, EV_GUARD,
       EV_DATA, EV_DATA_FAIL, EV_PARK, EV_ABORT, EV_BLOCK, EV_STATUS, EV_LOCK_R, EV_LOCK_W, EV_RETURN, EV_REASON, EV_IRQ,
       EV_RESTORE, EV_RAW_IRQ, EV_CHECK, EV_END, EV_TUNE_RC, EV_PROBE_RC, EV_LATCH,
       EV_INIT, EV_CLOCK, EV_EXPECT, EV_SKIP, EV_LINES, EV_EYE,
       EV_MAP0, EV_MAP7=EV_MAP0+7, EV_PICK, EV_PREFLIGHT, EV_TUNE_FAIL, EV_KEEP, EV_READ_R1,
       EV_TRAIN_US, EV_SCAN_US, EV_EYE_US, EV_RESET_US, EV_AVAIL_US, EV_ARM_US, EV_DRIVER_US, EV_WAIT_STATS, EV_SPAN30, EV_LOCK_US30, EV_LIMIT };
typedef struct { RecWord seq,lo,hi,kind,arg,mode,flags,src,hc_clk,ven,lines,power_irq; } Row;
typedef struct { RecWord h0,h1,tag,count,last,lost,boot,boot_hi; Row rows[4]; } Batch;
_Static_assert(sizeof(Row)==48 && sizeof(Batch)==224,"IPC layout");
static inline int fault_row(const Row *r){
    switch(r->kind){
        case EV_GUARD:case EV_FAIL:case EV_DATA_FAIL:case EV_ABORT:case EV_BLOCK:return 1;
        case EV_OPEN_RC:case EV_PARK:return r->arg!=0;
        default:return 0;
    }
}
#if (defined(SDREC) && !defined(DEEP_TEST)) || defined(REC_SIM)
void rec_start(void);
void rec_export(char *page,unsigned seq);
void rec_push(unsigned kind,unsigned arg);
#else
#define rec_push(kind,arg) ((void)0)
#define rec_start() ((void)0)
#endif

#if defined(SDREC) && !defined(DEEP_TEST)
typedef struct { uint64_t tick,cpu,tid; unsigned core,rc,edge,beats; } Stamp30;
void begin32(unsigned);
extern unsigned dmaPoll40;
unsigned begin40(unsigned);
void finish40(unsigned);

void point32(unsigned);
void finish32(void);
void stamp30(Stamp30 *);
uint64_t idle38(void);
void reportIdle38(uint64_t);
void span30(Stamp30 *,unsigned stage,unsigned aux);
#define START30(x) Stamp30 x; stamp30(&x)
#define END30(x,k) span30(&x,k,0)
#else
#define START30(x) ((void)0)
#define END30(x,k) ((void)0)
#endif
