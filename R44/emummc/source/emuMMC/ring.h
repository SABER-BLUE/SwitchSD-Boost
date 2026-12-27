// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "rec.h"
#define NREC 128u
static Row rr[NREC];
// Immutable once published. Replay overrun events before newer ring data.
#define SAVED 16u
static Row frozen[SAVED];
static unsigned fault_seq;
static unsigned produced,skipped,writer;
static inline void put_record(Row *r) {
    if (__atomic_exchange_n(&writer,1,__ATOMIC_ACQUIRE)) {
        __atomic_fetch_add(&skipped,1,__ATOMIC_RELAXED);
        return;
    }
    unsigned n=__atomic_load_n(&produced,__ATOMIC_RELAXED)+1;
    Row *p=&rr[(n-1)%NREC];
    __atomic_store_n(&p->seq,0,__ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    #define PUT(x) __atomic_store_n(&p->x,r->x,__ATOMIC_RELAXED)
    PUT(lo);PUT(hi);PUT(kind);PUT(arg);PUT(mode);PUT(flags);PUT(src);PUT(hc_clk);PUT(ven);PUT(lines);PUT(power_irq);
    #undef PUT
    __atomic_store_n(&p->seq,n,__ATOMIC_RELEASE);
    if(!__atomic_load_n(&fault_seq,__ATOMIC_RELAXED) && fault_row(p)){
        unsigned len=n<SAVED?n:SAVED;
        for(unsigned j=0;j<len;j++)frozen[j]=rr[(n-len+j)%NREC];
        __atomic_store_n(&fault_seq,n,__ATOMIC_RELEASE);
    }
    __atomic_store_n(&produced,n,__ATOMIC_RELEASE);
    __atomic_store_n(&writer,0,__ATOMIC_RELEASE);
}
static int copy_record(unsigned n,Row *r) {
    Row *p=&rr[(n-1)%NREC];
    if (__atomic_load_n(&p->seq,__ATOMIC_ACQUIRE)!=n)return 0;
    r->seq=n;
    #define GET(x) r->x=__atomic_load_n(&p->x,__ATOMIC_RELAXED)
    GET(lo);GET(hi);GET(kind);GET(arg);GET(mode);GET(flags);GET(src);GET(hc_clk);GET(ven);GET(lines);GET(power_irq);
    #undef GET
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return __atomic_load_n(&p->seq,__ATOMIC_RELAXED)==n;
}
static unsigned fill_batch(Batch *b,unsigned ack) {
    const unsigned top=__atomic_load_n(&produced,__ATOMIC_ACQUIRE);

    b->last=top;b->lost=__atomic_load_n(&skipped,__ATOMIC_ACQUIRE);
    b->count=0;
    if(top-ack>NREC){
        unsigned stop=__atomic_load_n(&fault_seq,__ATOMIC_ACQUIRE);
        if(stop>ack && stop<=top && top-NREC>(stop>SAVED?stop-SAVED:0)){
            unsigned base=stop>SAVED?stop-SAVED:0;
            if(ack<base)ack=base;
            while(ack<stop && b->count<4)b->rows[b->count++]=frozen[ack++-base];
            return ack;
        }
        ack=top-NREC;
    }
    while(ack!=top && b->count<4 && copy_record(ack+1,&b->rows[b->count])) {
        b->count++;ack++;
    }
    return ack;
}
