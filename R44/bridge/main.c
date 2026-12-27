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
static unsigned session_id,err,peers,ipc_errors,last_ipc,usb_init_fail,usb_init_rc;
static unsigned links,downs,reason,usb_rc,usb_state,down_head,up_head,poll_bad;
static u64 disconnected,rejoined;
static u64 heartbeat;
static u64 ms(void){return armTicksToNs(armGetSystemTick())/1000000;}
static unsigned usb_phase,polls,linkerr;
#define PM20
#define CPU23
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
    q->usb_rc=linkerr;q->usb=usb_phase|(krc?0x40000000u:0x80000000u)|((kh&0xffffu)<<8);q->links=links;q->polls=polls;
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
static union { Poll request; u8 page[4096]; } in __attribute__((aligned(4096)));
#define rx (in.request)
static Frame tx __attribute__((aligned(4096)));
static void prepare(void){
    memset(&tx,0,sizeof(tx));
    mutexLock(&lock);
    polls++;snapshot(&tx,&rx);
    u64 age=heartbeat?ms()-heartbeat:UINT32_MAX;
    tx.live=age<1500;tx.age=age>UINT32_MAX?UINT32_MAX:(u32)age;
    tx.session=session_id;tx.rc=err;
    unsigned *a=tx.diag;
    a[21]=peers;a[22]=ipc_errors;a[23]=last_ipc;
    a[24]=links;a[25]=downs;a[26]=reason;a[27]=usb_rc;a[28]=usb_state;
    a[29]=down_head;a[30]=up_head;a[31]=poll_bad;
    a[32]=disconnected;a[33]=disconnected>>32;
    a[34]=rejoined;a[35]=rejoined>>32;
    a[40]=CHECK_TAG;a[41]=link_diag.hello;a[42]=link_diag.reject;a[43]=link_diag.last;
    a[44]=link_diag.status;a[45]=link_diag.error;a[46]=link_diag.total;a[47]=link_diag.tries;
    a[36]=usb_init_fail;a[37]=usb_init_rc;
    u64 t=ms();a[38]=t;a[39]=t>>32;
    mutexUnlock(&lock);
    sleep_packet(&tx,&rx);
    mutexLock(&lock);desk_packet(&tx,&rx);mutexUnlock(&lock);
    tx.check=digest(&tx,sizeof(tx));
}
static void link_down(unsigned why,Result rc){
    mutexLock(&lock);
    desk_down();linkerr=rc;usb_phase=0;
    downs++;reason=why;usb_rc=rc;down_head=hist.head;disconnected=ms();
    remember(UNPLUG);
    mutexUnlock(&lock);
}
static void serve(void){
    bool active=false;
    int state=0;
    u32 urb=0;
    u64 posted=0;
    for(;;){
        UsbState st;
        Result state_rc=usbDsGetState(&st);
        if(R_FAILED(state_rc)){
            if(active)link_down(1,state_rc);
            else{mutexLock(&lock);linkerr=state_rc;usb_phase=0;mutexUnlock(&lock);}
            return;
        }
        if(st!=UsbState_Configured){
            if(active){usb_state=st;link_down(2,0);return;}
            svcSleepThread(50000000);continue;
        }
        if(!active){
            mutexLock(&lock);
            active=true;usb_phase=2;links++;up_head=hist.head;rejoined=ms();
            mutexUnlock(&lock);
        }
        if(state){
            bool send=state==2;
            Event *ev=send?usbCommsGetWriteCompletionEvent(0):usbCommsGetReadCompletionEvent(0);
            if(!ev){link_down(3,0);return;}
            Result e=eventWait(ev,10000000);
            if(R_FAILED(e)){
                if(e!=KERNELRESULT(TimedOut) || (send && ms()-posted>2000)){link_down(4,e);return;}
                continue;
            }
            u32 got=0;
            Result rc=send?usbCommsGetWriteResult(urb,&got,0):usbCommsGetReadResult(urb,&got,0);
            if(R_FAILED(rc) || (send && got!=sizeof(tx))){link_down(send?5:6,rc);return;}
            if(send){
                mutexLock(&lock);
                if(desk.state==ACKED && sent_id!=desk.id){sent_id=desk.id;pm_signal();}
                mutexUnlock(&lock);
            }
            if(!send && got==64 && rx.tag==REC_POLL && rx.check==digest(&rx,sizeof(rx))){
                prepare();
                rc=usbCommsWriteAsync(&tx,sizeof(tx),&urb,0);
                if(R_FAILED(rc)){link_down(7,rc);return;}
                state=2;posted=ms();continue;
            }
            if(!send)poll_bad++;
        }
        Result post_rc=usbCommsReadAsync(&rx,sizeof(rx),&urb,0);
        if(R_FAILED(post_rc)){link_down(8,post_rc);return;}
        state=1;
    }
}
static void phase(unsigned value,Result rc){
    mutexLock(&lock);usb_phase=value;linkerr=rc;mutexUnlock(&lock);
}
static void usb_worker(void *arg){
    (void)arg;
    Result rc;
    phase(4,0);
    while(R_FAILED(rc=smInitialize())){phase(4,rc);svcSleepThread(1000000000);}
    // The diagnostic build targets HOS 21.2. Avoid an extra set:sys
    // dependency during boot; USB uses the modern libnx implementation.
    hosversionSet(MAKEHOSVERSION(21,2,0));
    condvarInit(&work_signal);
    static Thread commands;
    rc=threadCreate(&commands,desk_worker,NULL,NULL,0x8000,44,3);
    if(!rc)rc=threadStart(&commands);
    if(rc){mutexLock(&lock);desk.worker_rc=rc;mutexUnlock(&lock);}
    else pm_start();
    for(;;){
        UsbCommsInterfaceInfo info={0xff,0x53,0x71};
        phase(5,linkerr);
        rc=usbCommsInitializeEx(1,&info,0x057e,0x3000);
        if(R_SUCCEEDED(rc)){
            mutexLock(&lock);usb_phase=1;mutexUnlock(&lock);
            usbCommsSetErrorHandling(false);
            serve();
            usbCommsExit();
        }else{usb_init_fail++;usb_init_rc=rc;mutexLock(&lock);linkerr=rc;usb_phase=0;mutexUnlock(&lock);}
        svcSleepThread(1000000000);
    }
}

int main(void){
    static Thread usb;
    Handle port;
    session_id=(u32)armGetSystemTick();
    // Keep the IPC thread available even if USB initialization stalls.
    Result rc=svcManageNamedPort(&port,REC_PORT,MAX_CLIENTS);
    if(R_FAILED(rc)){
        // Make a failed port registration visible via the PC endpoint.
        mutexLock(&lock);last_ipc=err=rc;ipc_errors++;mutexUnlock(&lock);
    }
    phase(3,0);
    // Let FS, PSC and IPC run ahead of bulk USB telemetry on core 3.
    Result th=threadCreate(&usb,usb_worker,NULL,NULL,0x6000,48,3);
    if(R_SUCCEEDED(th))th=threadStart(&usb);
    if(R_FAILED(th))phase(3,th);
    while(R_FAILED(rc)){
        svcSleepThread(1000000000);
        rc=svcManageNamedPort(&port,REC_PORT,MAX_CLIENTS);
    }
    service_loop(port);
}
