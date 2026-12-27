// SPDX-License-Identifier: GPL-2.0-only
// Private CPU-only lease. Never call clkrst from the SD, PSC or USB threads.
// Shared state uses lock. No service calls with that lock held.
#define CPU_TAG23 0x33325043u
#define BASE23 1020000000u
#define TARGET23 1224000000u
enum { C_IDLE,C_PENDING,C_ACTIVE,C_RESTORED,C_SKIP,C_EXTERNAL,C_EXPIRED,C_UNCERTAIN };
typedef struct {u32 tag,seq,state,rc,before,actual,after,elapsed;} CpuReport;
_Static_assert(sizeof(CpuReport)==32,"one kernel record");
static CpuReport cpu_report={.tag=CPU_TAG23};
static CondVar cpu_cv;
static bool cpu_busy,cpu_cancel,cpu_started,cpu_locked;
static u64 cpu_due;
static bool cpu_follow; // desk worker only
static void cpu_abort_locked(void){
    if(cpu_busy){cpu_cancel=true;condvarWakeAll(&cpu_cv);}
}
static bool cpu_ok_locked(void){
    return !cpu_cancel && ms()<cpu_due && !pm_busy_for_clock();
}
static Result cpu_select(ClkrstSession *s,CpuReport *r){
    u32 rates[64]={0};s32 n=0;
    PcvClockRatesListType type=PcvClockRatesListType_Invalid;
    Result rc=clkrstGetClockRate(s,&r->before);
    if(rc)return rc;
    if(r->before!=BASE23)return 0xc231;
    rc=clkrstGetPossibleClockRates(s,rates,64,&type,&n);
    if(rc)return rc;
    if(type!=PcvClockRatesListType_Discrete || n<2 || n>64)return 0xc232;
    bool base=false,target=false;
    for(s32 i=0;i<n;i++){
        base|=rates[i]==BASE23;
        target|=rates[i]==TARGET23;
    }
    if(!base || !target)return 0xc233;
    u32 now=0;
    rc=clkrstGetClockRate(s,&now);
    return rc?rc:(now==BASE23?0:0xc234);
}
static void cpu_restore(ClkrstSession *s,CpuReport *r,bool expired){
    Result rc=0;
    for(unsigned i=0;i<3;i++){
        u32 hz=0;
        rc=clkrstGetClockRate(s,&hz);
        if(rc)continue;
        r->after=hz;
        if(hz==BASE23)break;
        // A different value may belong to PM, sys-clk or thermal control.
        if(hz!=TARGET23){r->state=C_EXTERNAL;return;}
        rc=clkrstSetClockRate(s,BASE23);
        if(!rc)rc=clkrstGetClockRate(s,&r->after);
        if(!rc && r->after==BASE23)break;
    }
    if(rc || r->after!=BASE23){
        r->rc=rc?rc:0xc235;r->state=C_UNCERTAIN;
    }else if(r->state==C_ACTIVE)r->state=expired?C_EXPIRED:C_RESTORED;
}
static void cpu_attempt(CpuReport *r){
    ClkrstSession s={0};
    r->state=C_SKIP;
    if((r->rc=clkrstInitialize()))return;
    if((r->rc=clkrstOpenSession(&s,PcvModuleId_CpuBus,3))){clkrstExit();return;}
    r->rc=cpu_select(&s,r);
    mutexLock(&lock);
    bool allowed=cpu_ok_locked();
    mutexUnlock(&lock);
    if(!r->rc && allowed){
        const u64 start=ms();
        r->rc=clkrstSetClockRate(&s,TARGET23);
        if(!r->rc)r->rc=clkrstGetClockRate(&s,&r->actual);
        if(!r->rc && r->actual!=TARGET23)r->rc=0xc236;
        mutexLock(&lock);
        if(!r->rc && cpu_ok_locked()){
            r->state=C_ACTIVE;cpu_report=*r;
            cpu_due=start+300;
            condvarWakeAll(&cpu_cv);
            while(cpu_ok_locked()){
                u64 now=ms();
                if(now>=cpu_due || condvarWaitTimeout(&cpu_cv,&lock,(cpu_due-now)*1000000))break;
            }
        }else if(!r->rc)r->rc=0xc237;
        const bool expired=ms()>=cpu_due;
        mutexUnlock(&lock);
        // Even a failed IPC may have applied the rate.
        cpu_restore(&s,r,expired);
        r->elapsed=(u32)(ms()-start);
    }else if(!r->rc)r->rc=0xc237;
    clkrstCloseSession(&s);clkrstExit();
}
static void cpu_worker(void *arg){
    (void)arg;
    mutexLock(&lock);
    for(;;){
        while(!cpu_busy)condvarWait(&cpu_cv,&lock);
        CpuReport r=cpu_report;
        mutexUnlock(&lock);
        cpu_attempt(&r);
        mutexLock(&lock);
        cpu_report=r;cpu_busy=false;
        if(r.state==C_UNCERTAIN || r.state==C_EXTERNAL)cpu_locked=true;
        condvarWakeAll(&cpu_cv);
    }
}
static bool cpu_begin(void){
    static Thread worker;
    if(!cpu_started){
        condvarInit(&cpu_cv);
        Result rc=threadCreate(&worker,cpu_worker,NULL,NULL,0x4000,42,3);
        if(!rc){
            rc=threadStart(&worker);
            if(rc)threadClose(&worker);
        }
        if(rc){
            mutexLock(&lock);
            cpu_report=(CpuReport){CPU_TAG23,cpu_report.seq+1,C_SKIP,rc,0,0,0,0};
            mutexUnlock(&lock);return false;
        }
        cpu_started=true;
    }
    mutexLock(&lock);
    if(cpu_busy || cpu_locked || pm_busy_for_clock()){
        mutexUnlock(&lock);return false;
    }
    cpu_report=(CpuReport){.tag=CPU_TAG23,.seq=cpu_report.seq+1,.state=C_PENDING};
    cpu_busy=true;cpu_cancel=false;cpu_due=ms()+20;
    condvarWakeAll(&cpu_cv);
    while(cpu_busy && !cpu_cancel && cpu_report.state==C_PENDING){
        u64 now=ms();
        if(now>=cpu_due || condvarWaitTimeout(&cpu_cv,&lock,(cpu_due-now)*1000000))break;
    }
    bool active=cpu_busy && cpu_report.state==C_ACTIVE && cpu_ok_locked();
    if(!active)cpu_abort_locked();
    mutexUnlock(&lock);
    return active;
}
static bool cpu_end(void){
    mutexLock(&lock);
    cpu_abort_locked();
    const u64 limit=ms()+20;
    while(cpu_busy){
        u64 now=ms();
        if(now>=limit || condvarWaitTimeout(&cpu_cv,&lock,(limit-now)*1000000))break;
    }
    bool ok=!cpu_busy && cpu_report.state==C_RESTORED;
    mutexUnlock(&lock);return ok;
}
