// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "../emummc/source/emuMMC/rec.h"
#define HEALTH_PORT REC_PORT
#define REC_TITLE 0x4200000000535243ULL
#define HEALTH_TAG 0x12425348u
typedef struct {
    RecWord h0,h1,tag,page,age,head,mode,err,usb_rc,usb,links,polls,lost,holes,guards,blocks;
    RecWord lastblock,first,ddr,down,check,raw,last_irq,reason;
    Row rows[3];
} Health;
_Static_assert(sizeof(Health)==240,"health IPC");

#define CHECK_TAG 0x33435352u
typedef struct { RecWord h0,h1,tag,page,status,error,total,tries; } CheckRequest;
enum { DIA_FS=1,DIA_NO_REPLY,DIA_STALE,DIA_LEGACY,DIA_INIT,DIA_CREATE,DIA_START,
       DIA_WORKER,DIA_CONNECT,DIA_HELLO,DIA_SEND,DIA_ACK,DIA_REJECT,DIA_BAD };
static inline unsigned probe_state(const DriverProbe *p, unsigned *rc){
    *rc=0;
    if(!p->entered)return DIA_INIT;
    if(p->create){*rc=p->create;return DIA_CREATE;}
    if(p->start){*rc=p->start;return DIA_START;}
    if(!p->worker)return DIA_WORKER;
    switch(p->stage){
        case R_CONNECT:case R_BACKOFF:*rc=p->connect;return DIA_CONNECT;
        case R_HELLO:return DIA_HELLO;
        case R_SEND:return DIA_SEND;
        case R_ACTIVE:return DIA_ACK;
        case R_REJECT:*rc=p->send?p->send:p->reply;return DIA_REJECT;
        default:return DIA_BAD;
    }
}
