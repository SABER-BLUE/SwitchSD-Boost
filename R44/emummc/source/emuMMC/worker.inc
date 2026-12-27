// SPDX-License-Identifier: GPL-2.0-only
// Written from the bootstrap and the single IPC worker. Snapshot fields
// are sampled independently, without taking any lock on the SD path.
static DriverProbe probe;
#define SET(k,v) __atomic_store_n(&probe.k,(v),__ATOMIC_RELEASE)
#define LOAD(k) __atomic_load_n(&probe.k,__ATOMIC_ACQUIRE)
void rec_export(char *page,unsigned seq){
    DriverProbe q={.tag=PROBE_TAG,.seq=seq,.end=~seq,
        .boot=(u32)boot,.boot_hi=(u32)(boot>>32),
        .total=__atomic_load_n(&produced,__ATOMIC_ACQUIRE),
        .lost=__atomic_load_n(&skipped,__ATOMIC_ACQUIRE)};
    #define GET(k) q.k=LOAD(k)
    GET(entered);GET(first_create);GET(create);GET(start);GET(worker);
    GET(stage);GET(tries);GET(connect);GET(send);GET(reply);GET(good);GET(ack);
    #undef GET
    memcpy(page+PROBE_OFFSET,&q,sizeof(q));
}
// One atomic snapshot. Use request time to avoid renewing a delayed reply.
// No extra IPC or waits in the filesystem hook.
static u64 gate27,offer43,stamp43;
// Single-use IPC offer. Short deadline starts at send, never at delivery.
static void publish43(u32 id,u64 sent){
    __atomic_store_n(&stamp43,sent,__ATOMIC_RELAXED);
    __atomic_store_n(&offer43,(sent<<32)|id,__ATOMIC_RELEASE);
}
unsigned take43(u64 now){
    u64 v=__atomic_exchange_n(&offer43,0,__ATOMIC_ACQ_REL);
    u64 sent=__atomic_load_n(&stamp43,__ATOMIC_ACQUIRE);
    return (u32)sent==(v>>32) && now-sent<10000?(u32)v:0;
}
static unsigned permission27(u64 now){
    u64 v=__atomic_load_n(&gate27,__ATOMIC_ACQUIRE);
    return now-(v>>3)<750000 ? (unsigned)(v&7) : G_LOCK;
}
#if defined(SDREC) && !defined(DEEP_TEST)
unsigned rec_gate27(void){return permission27(get_tmr_us());}
#endif
// A stalled peer can block this worker only. Its stack and TLS are private.
static int exchange(Handle port,Batch *b,unsigned tag,u64 request_us){
    Result rc=svcSendSyncRequest(port);
    SET(send,rc);
    if(tag==REC_TAG){
        if(!rc && !b->h0 && b->h1==3 && b->tag==REC_TAG+G_WAKE &&
           b->count && b->last==~b->count){
            publish43(b->count,request_us);b->h1=1;
        }
        if(rc || b->h0 || b->h1!=1 || b->tag!=REC_TAG+G_WAKE)
            __atomic_store_n(&offer43,0,__ATOMIC_RELEASE);
        unsigned gate=(!rc && !b->h0 && b->h1==1)?b->tag-REC_TAG:0;
        if(gate<=G_STOP){
            __atomic_store_n(&gate27,(gate?((u64)request_us<<3)|gate:0),__ATOMIC_RELEASE);
            b->tag=REC_TAG;
        }
    }
    unsigned bad=rc?0:(b->h0 || b->h1!=1 || b->tag!=tag);
    SET(reply,bad?0xbad2:0);
    return !rc && !bad;
}
// Short polling is restricted to the first part of a new wake grant.
// Never spin or send empty batches while the SD thread trains.
static inline unsigned delay44(u64 now,u64 wake){
    return wake && now-wake<24000 ? 500000 : 2000000;
}
static void worker(void *unused) {
    SET(worker,1);
    Batch *b=(Batch *)armGetTls();
    bool confirm43=false;
    for(;;){
        Handle port=0;
        SET(tries,LOAD(tries)+1);
        SET(stage,R_CONNECT);
        Result rc=rec_connect(&port,REC_PORT);
        SET(connect,rc);
        if(!rc){
            unsigned ack=0;
            u64 sent=0,wake44=0;
            SET(stage,R_HELLO);
            memset(b,0,sizeof(*b));b->h1=1;b->tag=REC_HELLO;
            if(exchange(port,b,REC_HELLO,0))for(;;){
#if defined(SDREC) && !defined(DEEP_TEST)
                beat37(armGetSystemTick());
#endif
                u64 now=get_tmr_us();
                if(sent && __atomic_load_n(&produced,__ATOMIC_ACQUIRE)==ack && now-sent<250000) {
                    rec_sleep(delay44(now,wake44));continue;
                }
                memset(b,0,sizeof(*b));
                b->h1=sizeof(*b)/4-2;b->tag=REC_TAG;
                b->boot=(u32)boot;b->boot_hi=(u32)(boot>>32);
                unsigned next=fill_batch(b,ack);
                SET(stage,R_SEND);
                if(!exchange(port,b,REC_TAG,now))break;
                if(permission27(now)!=G_WAKE)wake44=0;
                else if(!wake44)wake44=now;
                ack=next;
                sent=!confirm43 && __atomic_load_n(&offer43,__ATOMIC_ACQUIRE)?0:now;
                confirm43=!sent;
                SET(ack,ack);SET(good,LOAD(good)+1);SET(stage,R_ACTIVE);
            }
            __atomic_store_n(&offer43,0,__ATOMIC_RELEASE);confirm43=false;
            __atomic_store_n(&gate27,0,__ATOMIC_RELEASE);
            SET(stage,R_REJECT);
            svcCloseHandle(port);
        }else SET(stage,R_BACKOFF);
        rec_sleep(1000000000ULL);
    }
}
void rec_start(void) {
    boot=get_tmr_us();
    SET(entered,1);SET(stage,R_START);
    rec_push(EV_BOOT,44);
    Handle t;
    void *top=worker_stack+sizeof(worker_stack);
    Result rc=svcCreateThread(&t,worker,NULL,top,0x2e,3);
    SET(first_create,rc);
    // Leave the SD transfer thread first in line. Keep both prior fallbacks.
    if(rc)rc=svcCreateThread(&t,worker,NULL,top,0x24,3);
    if(rc)rc=svcCreateThread(&t,worker,NULL,top,0x20,3);
    SET(create,rc);
    if(!rc){
        rc=svcStartThread(t);
        SET(start,rc);
        svcCloseHandle(t);
    }
}
