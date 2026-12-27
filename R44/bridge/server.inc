// SPDX-License-Identifier: GPL-2.0-only
// One kernel port. The driver keeps its session, Check makes short queries.
// Only the first valid Batch can own the producer slot. A health request
// must never replace the producer or change its heartbeat.
enum { MAX_CLIENTS=4, SLOTS=MAX_CLIENTS+1 };
// Last manual probe is advisory only. It never changes the event history.
static struct { unsigned hello,reject,last,status,error,total,tries; } link_diag;
static void service_loop(Handle port){
    Handle wait[SLOTS]={port},driver=INVALID_HANDLE,reply=INVALID_HANDLE;
    s32 count=1;
    union { Batch batch; Health info; CheckRequest check; } *tls=armGetTls();
    for(;;){
        if(!reply)memset(tls,0,sizeof(*tls));
        s32 idx=-1;
        Result rc=svcReplyAndReceive(&idx,wait,count,reply,UINT64_MAX);
        Handle sent=reply;
        reply=INVALID_HANDLE;
        if(R_FAILED(rc)){
            // Failed replies use index -1. A closed session on receive
            // reports the index of the peer that closed.
            if(idx<0 && sent){
                for(s32 j=1;j<count;j++)if(wait[j]==sent){idx=j;break;}
            }
            if(idx<=0 || idx>=count){svcSleepThread(1000000);continue;}
        }else if(idx==0){
            Handle client;
            if(R_SUCCEEDED(svcAcceptSession(&client,port))){
                if(count<SLOTS)wait[count++]=client;
                else svcCloseHandle(client);
            }
            continue;
        }else if(idx>0 && idx<count){
            Handle h=wait[idx];
#ifdef HAS_CONTROL
            if(h!=driver && !tls->info.h0 && tls->info.h1==30 && tls->info.tag==CT_MAGIC){
                Control msg;
                memcpy(&msg,tls,sizeof(msg));
                mutexLock(&lock);poll_agent(&msg);mutexUnlock(&lock);
                memcpy(tls,&msg,sizeof(msg));
                reply=h;continue;
            }
#endif
            if(h!=driver && !tls->check.h0 && tls->check.h1==6 &&
               tls->check.tag==CHECK_TAG && tls->check.page<=NWIN &&
               tls->check.status && tls->check.status<=DIA_BAD){
                mutexLock(&lock);
                link_diag.status=tls->check.status;link_diag.error=tls->check.error;
                link_diag.total=tls->check.total;link_diag.tries=tls->check.tries;
                mutexUnlock(&lock);
                health(&tls->info,tls->check.page);
                reply=h;
                continue;
            }
            if(!tls->batch.h0 && tls->batch.h1==1 && tls->batch.tag==REC_HELLO){
                mutexLock(&lock);link_diag.hello++;mutexUnlock(&lock);
                reply=h;
                continue;
            }
            if(h!=driver && !tls->info.h0 && tls->info.h1==2 &&
               tls->info.tag==HEALTH_TAG && tls->info.page<=NWIN){
                health(&tls->info,tls->info.page);
                reply=h;
                continue;
            }
            if((!driver || h==driver) && tls->batch.tag==REC_TAG){
                mutexLock(&lock);
                unsigned gate=G_LOCK,offer=0;
                int valid=ingest(&tls->batch);
                if(valid){
                    if(!driver){driver=h;peers++;}
                    heartbeat=ms();err=0;
#ifdef PM20
                    gate=pm_gate27();
#ifdef __SWITCH__
                    offer=send43(gate);
#endif
#endif
                }
                mutexUnlock(&lock);
                if(valid){
                    tls->batch.h0=0;tls->batch.h1=1;tls->batch.tag=REC_TAG+gate;
                    if(offer){tls->batch.h1=3;tls->batch.count=offer;tls->batch.last=~offer;}
                    reply=h;
                    continue;
                }
            }
            rc=driver && h!=driver?0xbad3:0xbad1;
            mutexLock(&lock);link_diag.reject++;link_diag.last=rc;mutexUnlock(&lock);
        }else continue;
        if(driver==wait[idx]){
            driver=INVALID_HANDLE;
            mutexLock(&lock);ipc_errors++;last_ipc=err=rc;heartbeat=0;mutexUnlock(&lock);
        }
        svcCloseHandle(wait[idx]);
        wait[idx]=wait[--count];
    }
}
