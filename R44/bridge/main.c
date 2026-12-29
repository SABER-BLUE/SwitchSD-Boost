// SPDX-License-Identifier: GPL-2.0-only
#include <switch.h>
#include "history.h"
#include "health.h"
#include <stddef.h>
#include "desk.h"
#include "sleep.h"
u32 __nx_applet_type=AppletType_None;
void __libnx_initheap(void){
    static char heap[0x24000] __attribute__((aligned(4096)));
    extern char *fake_heap_start,*fake_heap_end;
    fake_heap_start=heap;fake_heap_end=heap+sizeof(heap);
}
// Bring up raw IPC before any blocking service lookup.
void __appInit(void){}
void __appExit(void){}
static Mutex lock;
static unsigned err,peers,ipc_errors,last_ipc;
static u64 heartbeat;
static u64 ms(void){return armTicksToNs(armGetSystemTick())/1000000;}
#define PM20
#include "desk.inc"
static void health(Health *q,unsigned page){
    memset(q,0,sizeof(*q));
    q->h1=58;q->tag=HEALTH_TAG;q->page=page;
    mutexLock(&lock);
    u64 age=heartbeat?ms()-heartbeat:UINT32_MAX;
    q->age=age>UINT32_MAX?UINT32_MAX:age;
    q->head=hist.head;q->mode=hist.mode;q->err=err;
    uint32_t kh=0;
    uint32_t krc=kernel_head(&kh);
    q->usb=(krc?0x40000000u:0x80000000u)|((kh&0xffffu)<<8);
    q->lost=hist.lost;q->holes=hist.holes;q->guards=hist.guards;q->blocks=hist.rejects;
    q->lastblock=hist.lastblock;q->first=hist.w[FIRST].at;q->ddr=hist.w[DDR].at;
    q->down=hist.w[UNPLUG].at;q->check=hist.checks;q->raw=hist.raw_irq;
    q->last_irq=hist.last_irq;q->reason=hist.last_reason;
    if(!page){
        for(unsigned j=0;j<3 && j<hist.n;j++)
            q->rows[2-j]=hist.data[(hist.begin+hist.n-1-j)%HISTORY];
        Desk pmview={0};pm_wire(&pmview);
        memset(&q->rows[0],0,sizeof(Row));
        memcpy((u8*)&q->rows[0]+4,pmview.reserved,sizeof(pmview.reserved));
    }else{
        Window *w=hist.w+page-1;
        for(unsigned j=0;j<w->n;j++)if(w->rows[j].seq==w->at){
            if(j)q->rows[0]=w->rows[j-1];
            q->rows[1]=w->rows[j];
            if(j+1<w->n)q->rows[2]=w->rows[j+1];
            break;
        }
    }
    mutexUnlock(&lock);
}
#include "server.inc"
// Keep driver IPC responsive while SM and the power listener start.
static void local_start(void *arg){
    (void)arg;
    while(R_FAILED(smInitialize()))svcSleepThread(1000000000);
    hosversionSet(MAKEHOSVERSION(21,2,0));
    condvarInit(&work_signal);
    static Thread commands;
    Result rc=threadCreate(&commands,desk_worker,NULL,NULL,0x8000,44,3);
    if(!rc)rc=threadStart(&commands);
    if(rc){mutexLock(&lock);desk.worker_rc=rc;mutexUnlock(&lock);}
    else pm_start();
}
int main(void){
    Handle port;
    while(R_FAILED(svcManageNamedPort(&port,REC_PORT,MAX_CLIENTS)))svcSleepThread(1000000000);
    static Thread bootstrap;
    Result rc=threadCreate(&bootstrap,local_start,NULL,NULL,0x4000,48,3);
    if(!rc)rc=threadStart(&bootstrap);
    if(rc)err=rc;
    service_loop(port);
}
