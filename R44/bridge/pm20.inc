// SPDX-License-Identifier: GPL-2.0-only
// R20.2. Only desk_worker accesses FS, psm and the shared scratch page.
// The PSC listener only queues work, waits a bounded time and acknowledges.
// State and the seven diagnostic words are protected by lock.
#define PM_MAGIC 0x30324d50u
#define PM_CRC 0xfa342235u
enum { PM_START, PM_OBSERVE, PM_PREPARE, PM_ASLEEP, PM_SETTLE, PM_VERIFY,
       PM_READY, PM_RAISE, PM_RESTORED, PM_STOP, PM_OFF };
// Timings are measured on the device. Never infer completion from USB arrival.
#ifdef __SWITCH__
static CondVar work_signal,down_done;
static u64 pm_us(void){return armTicksToNs(armGetSystemTick())/1000;}
static void pm_signal(void){condvarWakeOne(&work_signal);}
#else
static u64 pm_us(void){return ms()*1000;}
static void pm_signal(void){}
#endif
// Snapshot from a completed worker. Never publish half-read kernel tickets.
typedef struct {
    unsigned magic,cycle,prior,prepare,cut,head,prefix,first_bad,why,gates,
             first_age_us,verify_us,worker_us,awake_delay_us,flags,id;
} Probe39;
_Static_assert(sizeof(Probe39)==64,"R39 wire size");
static struct {
    unsigned phase,rc,cycles,events,sleep_ms,success;
    unsigned epoch,boot,hi,before,id,repeats;
    bool carry,cancel43,issued43,slow43;
    bool registered,armed,blocked,queued,running,restore,lowered;
    u64 due,limit,awake_us;
    unsigned detail33[8];
    Probe39 probe;
    unsigned floor39;
    u64 cut_us39;
    unsigned timing[3]; // FullAwake ACK -> worker start, marker submission, completion
} pm;
// Worker-private until a successful restore publishes the whole set.
static u64 start33;
static unsigned trace33[8];
static void mark33(unsigned slot){
    u64 dt=pm_us()-start33;
    trace33[slot]=dt>=UINT32_MAX?UINT32_MAX:(unsigned)dt;
}
static void pm_stamp(unsigned slot){
    u64 dt=pm_us()-pm.awake_us;
    pm.timing[slot]=dt>=UINT32_MAX?UINT32_MAX:(unsigned)dt;
}
static void pm_wire(Desk *d){
    unsigned *w=d->reserved;
    w[0]=PM_MAGIC;w[1]=pm.phase|(pm.armed<<8)|(pm.blocked<<9)|(pm.restore<<10)|
        (pm.registered<<11)|(pm.running<<12)|(pm.lowered<<13)|0xc000u|
        ((pm.repeats>65535?65535u:pm.repeats)<<16);
    w[2]=pm.rc;w[3]=pm.cycles;w[4]=pm.events;w[5]=pm.sleep_ms;w[6]=pm.success;
}
static bool pm_busy(void){return pm.blocked || pm.running || pm.queued;}
#ifdef CPU23
static bool pm_busy_for_clock(void){
    return pm.blocked || pm.queued || !pm.armed || !pm.registered ||
        (pm.running ? pm.phase!=PM_RAISE :
        (job_generation!=power_generation || desk.state!=RUNNING || desk.op!=RAISE));
}
#include "cpu23.inc"
#endif
static bool pm_allowed(unsigned op,unsigned mode){
    if(pm_busy())return false;
    if(op==RAISE || (op==SHORT_POWER && mode==166))return pm.registered && pm.armed;
    return op!=SHORT_POWER || pm.registered;
}
static void pm_stop(unsigned rc){
    pm.epoch++;pm.phase=PM_STOP;pm.rc=rc;
#ifdef __SWITCH__
    condvarWakeOne(&down_done);
#endif
    pm.queued=pm.restore=pm.armed=pm.carry=false;
}
static bool pm_same(void){
    return (pm.boot||pm.hi) && hist.boot==pm.boot && hist.hi==pm.hi &&
        !err && !hist.fault.seq && !hist.raw_irq && !hist.failed &&
        !hist.guards && !hist.rejects && !hist.aborts;
}
// Called under the IPC lock after a valid driver batch, including heartbeats.
static inline unsigned pm_gate27(void){
    if(!pm.registered || pm.phase==PM_STOP || pm.phase==PM_OFF)return G_STOP;
    if(pm.blocked || !healthy_locked(104))return G_LOCK;
    if(pm.phase==PM_OBSERVE && !pm.armed)return G_CAL;
    if(!pm.armed || !pm_same())return G_LOCK;
    if(pm.restore && (pm.phase==PM_SETTLE || pm.phase==PM_VERIFY || pm.phase==PM_RAISE))return G_WAKE;
    if(!pm_busy() && (pm.phase==PM_READY || pm.phase==PM_RESTORED))return G_READY;
    return G_LOCK;
}
static bool pm_valid(unsigned gen){
    mutexLock(&lock);
    bool ok=gen==pm.epoch && pm_same() && ms()<pm.limit;
    mutexUnlock(&lock);
    return ok;
}
// Require exactly one coherent SC7 cycle after the completed sleep work.
// R38: this board's short sleep contains two NO_IOPOWER transitions,
// both DPD requests and their readbacks, but no SC7 events. Read only.
// Match all 90 tickets, including the intervening wake status accesses.
static bool pmc38(unsigned j,u64 arg,u64 access){
    static const u64 edges[][2]={
        {0x44,0},{0x44,0x200ffffffffULL},{0x20000000044ULL,0},{0x20000000044ULL,0},
        {0x20,0x1ffffffffULL},{0x100000020ULL,0},
        {0x1b8,0x80000070ffffffffULL},{0x80000070000001b8ULL,0},{0x73000001bcULL,0},
        {0x20,0xffffffffu},{0x20,0},
        {0x14,UINT64_MAX},{0x14,0},{0x168,UINT64_MAX},{0x168,0},
        {0x20,0x1ffffffffULL},{0x100000020ULL,0},
        {0x1b8,0x40000070ffffffffULL},{0x40000070000001b8ULL,0},{0x3000001bcULL,0},
        {0x20,0xffffffffu},{0x20,0},
        {0x20000000044ULL,0},{0x44,0xffffffffu},{0x44,0},{0x44,0}
    };
    if(j>=90)return false;
    if(j>=15 && j<79)return arg==(j<47?0x14u:0x168u) && !access;
    if(j>=79)j-=64;
    return edges[j][0]==arg && edges[j][1]==access;
}
// Read each kernel ticket twice, including its frame number.
// Up to four NO_IOPOWER operations can precede the PSC notification.
// Require the entire missing prefix in the same ring, newer than the last
// accepted wake, close to the cut, and followed by all 86 remaining rows.
static bool prefix39(unsigned cut,unsigned count,u64 cut_us,Probe39 *q){
    if(!count || count>4 || cut<count || cut-count<q->prior || !q->prior ||
       !cut_us || q->prepare>cut || q->prepare<cut-count){q->why=4;return false;}
    u64 first=0,last=0;
    for(unsigned j=0;j<count;j++){
        unsigned n=cut-count+1+j,b=2+4*(n&511);
        u64 t,again,tick,arg,access;
        if(svcGetInfo(&t,SL_INFO,0,b) || (unsigned)t!=n ||
           svcGetInfo(&tick,SL_INFO,0,b+1) || svcGetInfo(&arg,SL_INFO,0,b+2) ||
           svcGetInfo(&access,SL_INFO,0,b+3) || svcGetInfo(&again,SL_INFO,0,b) || again!=t){
            q->why=5;q->first_bad=n;return false;
        }
        if(((t>>32)&255)!=16 || ((t>>40)&3)!=3 || !pmc38(j,arg,access)){
            q->why=6;q->first_bad=n;return false;
        }
        if(!j)first=tick;
        if(!tick || tick<last || tick-first>192000){q->why=7;q->first_bad=n;return false;}
        last=tick;
    }
    u64 us=first/96*5+(first%96)*5/96;
    u64 end=last/96*5+(last%96)*5/96;
    if(end>cut_us || cut_us-us>300000){q->why=7;return false;}
    q->first_age_us=(unsigned)(cut_us-us);
    return true;
}
static u64 edge43;
static bool pm_trace_check(unsigned before,bool *pmc_only,bool *short38,Probe39 *q,u64 cut_us){
    edge43=0;*short38=false;
    *pmc_only=false;
    bool only=true;
    unsigned head;
    if(kernel_head(&head)){q->why=1;return false;}
    q->head=head;
    if(head<=before||head-before>512){q->why=2;return false;}
    unsigned delta=head-before, prefix=delta<90?90-delta:0;
    q->prefix=prefix;
    bool match38=delta==90;
    if(delta>=86 && delta<90)match38=prefix39(before,prefix,cut_us,q);
    else if(!match38)q->why=3;
    unsigned stage=0,saved=0,resumed=0,returned=0;
    bool map=false,match=false,mc=false;
    u64 asid=0;
    for(unsigned i=1;i<=head-before;i++){
        unsigned n=before+i,base=2+4*(n&511);
        u64 t,arg,again,access=0;
        if(svcGetInfo(&t,SL_INFO,0,base) || (unsigned)t!=n ||
           svcGetInfo(&arg,SL_INFO,0,base+2) ||
           (match38 && svcGetInfo(&access,SL_INFO,0,base+3)) ||
           svcGetInfo(&again,SL_INFO,0,base) || again!=t){q->why=8;q->first_bad=n;return false;}
        if(match38 && i+2==delta && arg==0x44 && access==0xffffffff && ((t>>32)&255)==16){
            u64 ticks;
            if(!svcGetInfo(&ticks,SL_INFO,0,base+1) &&
               !svcGetInfo(&again,SL_INFO,0,base) && again==t)
                edge43=ticks/96*5+(ticks%96)*5/96;
        }
        unsigned core=1u<<((t>>40)&3);
        if(((t>>32)&255)!=16)only=false;
        if(match38 && (!only || core!=8 || !pmc38(prefix+i-1,arg,access))){
            q->first_bad=n;q->why=9;match38=false;
        }
        switch((t>>32)&255){
            case 1:if(stage)return false;stage=1;break;
            case 3:if(stage==1)saved|=core;break;
            case 4:if(stage==1){map=true;asid=arg;}break;
            case 8:if(stage!=1)return false;stage=2;break;
            case 9:if(stage!=2)return false;stage=3;break;
            case 11:if(stage==3)resumed|=core;break;
            case 13:if(!map||stage!=3||asid!=arg)return false;match=true;break;
            case 19:if(stage==3)returned|=core;break;
            case 20:if(stage!=3||arg!=1)return false;mc=true;break;
            case 15:if(stage!=3)return false;stage=4;break;
            case 24:return false;
        }
    }
    *pmc_only=only;
    if(match38 && only){
        unsigned end;
        if(kernel_head(&end) || end!=head){q->why=10;*pmc_only=false;return false;}
        *short38=true;
    }
    bool sc7=stage==4 && saved==15 && resumed==15 && returned==15 && match && mc;
    if(sc7){q->why=0;q->prefix=0;q->first_bad=0;q->flags|=1;}
    if(only)q->flags|=2;
    if(*short38)q->flags|=4;
    return sc7;
}
#ifndef __SWITCH__
static inline bool pm_trace(unsigned before){
    bool only,short38;
    Probe39 q={0};return pm_trace_check(before,&only,&short38,&q,0);
}
#endif
static Result pm_pair31(FsFileSystem *sd,unsigned gen,Desk *d,unsigned mode,unsigned id,bool check,bool *pending){
    if(pending)*pending=false;
    // File commands always open a fresh post-write handle.
    // Still invalidate both reads. If FS returns the cached first sequence,
    // close and try one fresh handle, requiring a distinct verified sample.
    if(!pm_valid(gen))return 0xe201;
    FsFile f;
    Result rc=fsFsOpenFile(sd,status_path,FsOpenMode_Read,&f);
    if(rc)return rc;
    s64 size=0;
    rc=fsFileGetSize(&f,&size);
    if(!rc && size!=512)rc=0xd010;
    unsigned first=0,seq=0;
    for(unsigned i=0;!rc && i<2;i++){
        if(!pm_valid(gen)){rc=0xe201;break;}
        FsRangeInfo info={};u64 got=0;
        fsFileOperateRange(&f,FsOperationId_InvalidateCache,0,512,&info);
        rc=fsFileRead(&f,0,block,512,0,&got);
        if(rc)break;
        if(got!=512){rc=0xd012;break;}
        if(!parse_panel(&d->panel,block)){rc=0xd013;break;}
        if(!i){
            first=d->panel.v[1];seq=d->panel.v[0];
            if(pending){
                if(first!=id){rc=0xe206;break;}
                if(d->panel.v[3]){*pending=true;break;}
                if(!valid_panel(&d->panel,mode)||d->panel.v[13]!=mode){rc=0xe207;break;}
            }
            if(!valid_panel(&d->panel,mode)||(check && first!=id))rc=0xe202;
        }
    }
    fsFileClose(&f);
    if(rc || (pending && *pending))return rc;
    if(!valid_panel(&d->panel,mode)||first!=d->panel.v[1])return 0xe203;
    if(seq==d->panel.v[0]){
        if(!pm_valid(gen))return 0xe201;
        if((rc=sample_panel(sd,d)))return rc;
    }
    unsigned delta44=d->panel.v[0]-seq;
    return pm_valid(gen) && (!pending || d->panel.v[13]==mode) && valid_panel(&d->panel,mode) && delta44 && delta44<0x80000000u && first==d->panel.v[1]?0:0xe203;
}
static Result pm_panel(FsFileSystem *sd,unsigned gen,Desk *d,unsigned mode,unsigned id,bool check){
    return pm_pair31(sd,gen,d,mode,id,check,NULL);
}
static Result pm_reference(FsFileSystem *sd,unsigned gen,Ref44 *r){
    unsigned crc=0;
    Result rc=r?pass44(sd,NULL,gen,&crc,r):read_reference(sd,NULL,gen,&crc);
    if(rc)return rc;
    return crc==PM_CRC?0:0xe204;
}
// Keep this separate from the PC command path: no USB liveness required,
// no 18s poll, no retry of a flushed marker under any outcome.
// A wake may keep read handles until the IPC reply. Never cross a write.
typedef struct { FsFile file; bool open,virtual43,ipc; Ref44 ref; } Panel42;
static unsigned measurements44;
#if defined(__SWITCH__) || defined(IPC43_MOCK)
static CondVar offerSignal43;
static bool pending43;
static unsigned offerId43;
static unsigned send43(unsigned gate){
    // Only the next request proves the driver has processed the reply.
    if(pending43){pending43=false;condvarWakeOne(&offerSignal43);return 0;}
    if(!offerId43 || pm.cancel43 || gate!=G_WAKE || pm.phase!=PM_RAISE || !pm.running || pm.blocked)return 0;
    unsigned id=offerId43;
    offerId43=0;pending43=true;pm.issued43=true;
    return id;
}
#endif
static void close42(Panel42 *p){
    if(p && p->open){fsFileClose(&p->file);p->open=false;}
}
static Result sample42(FsFileSystem *sd,Panel42 *p,Desk *d){
    if(!p->open){
        Result rc=fsFsOpenFile(sd,status_path,FsOpenMode_Read,&p->file);
        if(rc)return rc;
        p->open=true;
    }
    s64 size=0;
    Result rc=fsFileGetSize(&p->file,&size);
    if(rc || size!=512)return rc?rc:0xd010;
    FsRangeInfo info={};u64 got=0;
    fsFileOperateRange(&p->file,FsOperationId_InvalidateCache,0,512,&info);
    rc=fsFileRead(&p->file,0,block,512,0,&got);
    if(rc || got!=512)return rc?rc:0xd012;
    return parse_panel(&d->panel,block)?0:0xd013;
}
static Result check_req44(FsFile *file,const unsigned char *prev){
    FsRangeInfo info={};u64 got=0;
    fsFileOperateRange(file,FsOperationId_InvalidateCache,0,512,&info);
    Result rc=fsFileRead(file,0,block,512,0,&got);
    if(rc || got!=512)return rc?rc:0xd012;
    return memcmp(prev,block,512)?0xe205:0;
}
static Result submit33(Panel42 *p,FsFileSystem *sd,FsFile *file,unsigned gen,Desk *d,unsigned from,unsigned *id){
    s64 size=0;
    Result rc=fsFileGetSize(file,&size);
    if(rc || size!=512)return rc?rc:0xd010;
    unsigned char prev[512];
    request_page(prev,*id,from==166 && !p->virtual43);
    // The driver checks the entire DOWN page, ID and gate under SD lock
    // before arming. Reuse that one physical read for the bridge comparison.
    bool single44=from==104 && p->ipc && *id;
    if(!single44 && (rc=check_req44(file,prev)))return rc;
    if(from==104)mark33(5);
    if(from==104){
        // Second half of the same wake validation. The first sample was
        // taken BEFORE the reference CRC. Demand a newer serial after CRC,
        // battery and marker checks, including at the unsigned wrap.
        unsigned prev_seq=d->panel.v[0];
        if(!pm_valid(gen))return 0xe201;
        rc=sample42(sd,p,d);
        if(!single44)close42(p);
        if(rc)return rc;
        if(!valid_panel(&d->panel,104) || d->panel.v[1]!=*id)return 0xe203;
        if(d->panel.v[0]==prev_seq){
            close42(p);
            if(!pm_valid(gen))return 0xe201;
            if((rc=sample_panel(sd,d)))return rc;
        }
        unsigned delta=d->panel.v[0]-prev_seq;
        if(!delta || delta>=0x80000000u || !valid_panel(&d->panel,104) ||
           d->panel.v[1]!=*id || !pm_valid(gen))return 0xe203;
    }else if((rc=pm_panel(sd,gen,d,from,*id,true)))return rc;
    // Wait only for the driver's fresh wake grant. Do not flush a marker
    // when the worker has not yet processed its first post-wake reply.
    if(from==104){
        for(unsigned n=0;block[503]!='3';n++){
            if(n>=12 || !pm_valid(gen))return 0xe212;
            // A new sequence and a wake gate are both mandatory.
            svcSleepThread(n<2?500000ULL:2000000ULL);
            if((rc=pm_panel(sd,gen,d,from,*id,true)))return rc;
        }
    }
    unsigned next=*id+1;if(!next)next=1;
    unsigned want=from==166?104:166;
    request_page(block,next,want==166);
    if(!pm_valid(gen))return 0xe201;
    // Refuse to start a downshift near the ACK deadline. An issued I/O
    // cannot be cancelled, so leave time for its follow-up panel reads.
    mutexLock(&lock);
    bool enough=gen==pm.epoch && ms()+(want==104?500:2000)<pm.limit &&
        healthy_locked(from);
    if(enough && want==166){
        if(pm.cancel43){mutexUnlock(&lock);return 0xe244;}
        pm.issued43=!single44;pm_stamp(1);
    }
#if defined(__SWITCH__) || defined(IPC43_MOCK)
    // The driver validates the on-disk DOWN page under the SD lock.
    if(enough && want==166 && p->ipc && *id && pm_gate27()==G_WAKE){
        u64 grant44=pm_us();
        pending43=false;offerId43=*id;
        u64 left44=2500;
        do{
            condvarWaitTimeout(&offerSignal43,&lock,left44*1000);
            u64 dt=pm_us()-grant44;
            if(!dt || dt>=2500 || gen!=pm.epoch || pm.blocked || pm.cancel43)break;
            left44=2500-dt;
        }while(offerId43 || pending43);
        u64 waited=pm_us()-grant44;
        measurements44|=2048|((unsigned)(waited>65535?65535:waited)<<16);
        bool dispatched=!offerId43;
        offerId43=0;
        if(!dispatched && pm.cancel43){mutexUnlock(&lock);return 0xe244;}
        if(pending43){pending43=false;mutexUnlock(&lock);return 0xe245;}
        enough=gen==pm.epoch && !pm.blocked && pm.phase==PM_RAISE &&
               ms()+2000<pm.limit && pm_gate27()==G_WAKE;
        if(dispatched){
            mutexUnlock(&lock);
            if(!enough)return 0xe211;
            // Never retry a dispatched operation as a write.
            if(!pm_valid(gen))return 0xe201;
            if((rc=check_req44(file,prev)))return rc;
            measurements44|=4096;
            p->virtual43=true;
            return 0;
        }
    }
#endif
    mutexUnlock(&lock);
    if(!enough)return 0xe211;
    close42(p);
    close_ref44(&p->ref);
    if(single44){
        if(!pm_valid(gen))return 0xe201;
        if((rc=check_req44(file,prev)))return rc;
        request_page(block,next,true);
        mutexLock(&lock);
        enough=gen==pm.epoch && pm.phase==PM_RAISE && ms()+2000<pm.limit && pm_gate27()==G_WAKE;
        if(pm.cancel43){mutexUnlock(&lock);return 0xe244;}
        if(enough)pm.issued43=true;
        mutexUnlock(&lock);
        if(!enough)return 0xe211;
    }
    if((rc=fsFileWrite(file,0,block,512,FsWriteOption_Flush)))return rc;
    *id=next;
    return 0;
}
static Result pm_change(Panel42 *p,FsFileSystem *sd,unsigned gen,Desk *d,unsigned from,unsigned *id){
    // Validate and flush through one handle, always closed before polling.
    if(!pm_valid(gen))return 0xe201;
    FsFile file;
    Result rc=fsFsOpenFile(sd,req_path,FsOpenMode_Read|FsOpenMode_Write,&file);
    if(rc)return rc;
    rc=submit33(p,sd,&file,gen,d,from,id);
    fsFileClose(&file);
    if(rc)return rc;
    if(from==104)mark33(6);
    unsigned next=*id,want=from==166?104:166;
    unsigned polls=0;
    // A dispatched virtual request never writes the file system. Reuse the
    // read-only status handle only for two fresh, advancing confirmations.
    if(from==104 && p->virtual43 && p->open){
        bool complete=true;
        for(unsigned i=0;i<2;i++){
            unsigned prev=d->panel.v[0];
            if(!pm_valid(gen))return 0xe201;
            if((rc=sample42(sd,p,d)))return rc;
            unsigned delta=d->panel.v[0]-prev;
            if(!delta || d->panel.v[3]){complete=false;break;}
            if(delta>=0x80000000u || d->panel.v[1]!=next)return 0xe203;
            if(!valid_panel(&d->panel,166) || d->panel.v[13]!=166)return 0xe207;
            if(block[500]!='I')return 0xe243;
        }
        close42(p);
        if(complete){measurements44|=8192;return pm_valid(gen)?0:0xe201;}
    }
    bool immediate41=from==104;
    while(pm_valid(gen)){
        // A completed poll is the first sample of the confirmation pair.
        bool pending;
        if((rc=pm_pair31(sd,gen,d,want,next,true,&pending)))return rc;
        if(!pending){
            if(from==104 && p->virtual43 && block[500]!='I')return 0xe243;
            return 0;
        }
        if(immediate41){immediate41=false;continue;}
        // Short initial waits for either outstanding transition. No write retry.
        if(polls<5)svcSleepThread(1000000ULL<<polls++);
        else svcSleepThread(25000000);
    }
    return 0xe201;
}
static Result run42(Panel42 *p,FsFileSystem *sd,unsigned gen,bool wake,bool *restore,unsigned *id){
    Desk d={0};Result rc;
    if(!wake){
        unsigned head;
        if((rc=kernel_head(&head)))return rc;
        if(!pm_valid(gen))return 0xe201;
        if((rc=sample_panel(sd,&d)))return rc;
        unsigned mode=d.panel.v[2];*id=d.panel.v[1];
        if(mode!=104 && mode!=166)return 0xe208;
        if(!valid_panel(&d.panel,mode))return 0xe202;
        if(mode==104){
            *restore=false;
            return pm_panel(sd,gen,&d,104,*id,true);
        }
        if(!*restore || d.panel.v[13]!=166)return 0xe209;
        p->virtual43=block[500]=='I';
        return pm_change(p,sd,gen,&d,166,id);
    }
    mark33(1);
    if(*restore){
        if(!pm_valid(gen))return 0xe201;
        if((rc=sample42(sd,p,&d)))return rc;
        if(!valid_panel(&d.panel,104) || d.panel.v[1]!=*id || !pm_valid(gen))return 0xe202;
    }else if((rc=pm_panel(sd,gen,&d,104,*id,true)))return rc;
    p->ipc=*restore && block[502]=='Y' && block[500]!='I' && d.panel.v[13]==104;
    mark33(2);
    if((rc=pm_reference(sd,gen,p->ipc?&p->ref:NULL)))return rc;
    mark33(3);
    if(!*restore)return 0;
    if(!pm_valid(gen))return 0xe201;
    unsigned battery=0;
    if((rc=psmInitialize()))return rc;
    rc=psmGetBatteryChargePercentage(&battery);
    psmExit();
    if(rc||battery<25||battery>100)return 0xe20a;
    mutexLock(&lock);
    bool ok=gen==pm.epoch && healthy_locked(104);
    if(ok)pm.phase=PM_RAISE;
    mutexUnlock(&lock);
    if(!ok)return 0xe20b;
#ifdef CPU23
    // Only a confirmed T upshift authorizes subsequent FullAwake boosts.
    bool boosted=cpu_follow && cpu_begin();
#endif
    mark33(4);
    rc=pm_change(p,sd,gen,&d,104,id);
    if(!rc && p->virtual43)trace33[0]=1;
    mark33(7);
#ifdef CPU23
    if (boosted) {
        if(!cpu_end())cpu_follow=false;
    } else cpu_follow=false;
    if(rc)cpu_follow=false;
    mutexLock(&lock);
    bool unsafe=cpu_busy || cpu_report.state==C_UNCERTAIN;
    mutexUnlock(&lock);
    if((!rc || rc==0xe244) && unsafe)rc=0xe223;
#endif
    if(rc)return rc;
    return pm_reference(sd,gen,p->virtual43?&p->ref:NULL);
}
static Result pm_run(FsFileSystem *sd,unsigned gen,bool wake,bool *restore,unsigned *id){
    Panel42 p={0};
    Result rc=run42(&p,sd,gen,wake,restore,id);
    close42(&p);
    if(p.ref.reused)measurements44|=1024;
    close_ref44(&p.ref);
    return rc;
}
// Called with lock held; release around every possible FS or power IPC.
static bool pm_work(void){
    if(!pm.queued || ms()<pm.due)return false;
    unsigned gen=pm.epoch,id=pm.id,before=pm.before;
    bool wake=pm.phase==PM_SETTLE,carry=pm.carry,slow43=pm.slow43;
    bool restore=(wake||carry)?pm.restore:pm.armed;
    // FullAwake is acknowledged. Do not race a still-suspended FS driver:
    // defer only when telemetry isn't ready, without granting a new deadline.
    if(wake && !healthy_locked(104)){
        if(pm_same() && ms()<pm.due+2000)return false;
        pm_stop(0xe20b);return true;
    }
    Probe39 q=pm.probe;
    u64 cut_us=pm.cut_us39,start39=pm_us();
    if(!wake && !carry)q=(Probe39){.magic=0x39334d50,.prior=pm.floor39};
    q.cycle=pm.cycles;
    if(wake)q.awake_delay_us=(unsigned)(start39-pm.awake_us);
    pm.running=true;pm.queued=false;
    measurements44=0;
    if(wake){pm.phase=PM_VERIFY;pm_stamp(0);start33=pm.awake_us;trace33[0]=0;}
    mutexUnlock(&lock);
    Result rc=0;
    bool only=false,short38=false;
    if(!wake && !carry && kernel_head(&q.prepare))q.prepare=UINT32_MAX;
    if((wake||carry) && !pm_trace_check(before,&only,&short38,&q,cut_us)){
        // No new authorization from a short wake. Only a previous full
        // calibration can survive, and only after a complete foreground ACK.
        mutexLock(&lock);
        bool foreground=only && wake && !carry && gen==pm.epoch && pm.phase==PM_VERIFY &&
           (pm.events&0xfffffu)==0x34521u && !pm.blocked && pm_same() &&
           healthy_locked(104) && ms()<pm.limit;
        q.gates=(!only)|(!wake<<1)|(carry<<2)|((gen!=pm.epoch)<<3)|
            ((pm.phase!=PM_VERIFY)<<4)|(((pm.events&0xfffffu)!=0x34521u)<<5)|
            (pm.blocked<<6)|(!pm_same()<<7)|(!healthy_locked(104)<<8)|
            ((ms()>=pm.limit)<<9)|(!short38<<10)|(!pm.armed<<11)|
            ((pm.lowered!=restore)<<12)|(!pm.id<<13);
        if(foreground && !(short38 && pm.armed && pm.lowered==restore && pm.id)){
            q.verify_us=q.worker_us=(unsigned)(pm_us()-start39);
            pm.probe=q;
            pm.running=false;
            pm_stop(0);
            pm.phase=PM_OBSERVE;pm.lowered=false;
            return true;
        }
        mutexUnlock(&lock);
        if(!foreground)rc=0xe20c;
    }
    q.verify_us=(unsigned)(pm_us()-start39);
    if(!rc && !pm_valid(gen))rc=0xe201;
    // One cautious retry window only after a measured long restore.
    if(!rc && wake && restore && short38 && slow43 && edge43 && pm_us()-edge43<100000){
        q.flags|=512;
        for(unsigned n=0;n<200 && pm_us()-edge43<200000;n++){
            mutexLock(&lock);
            bool stop=pm.cancel43 || gen!=pm.epoch || pm.blocked || ms()>=pm.limit;
            mutexUnlock(&lock);
            if(stop)break;
            svcSleepThread(1000000);
        }
        if(!pm_valid(gen))rc=0xe201;
    }
    if(!rc && !(rc=fsInitialize())){
        FsFileSystem sd;
        if(!(rc=fsOpenSdCardFileSystem(&sd))){
            if(carry){
                // A second ReadySleep replaces a pending wake. Check two fresh
                // samples against the SAME request; never issue a marker here.
                Desk d={0};
                rc=pm_panel(&sd,gen,&d,104,id,true);
                if(!rc && restore && d.panel.v[13]!=104)rc=0xe209;
            }else rc=pm_run(&sd,gen,wake,&restore,&id);
            fsFsClose(&sd);
        }
        fsExit();
    }
    if(!rc && !wake){rc=kernel_head(&before);cut_us=pm_us();q.cut=before;}
    q.worker_us=(unsigned)(pm_us()-start39);
    q.id=id;
    if(wake)q.flags|=measurements44;
    mutexLock(&lock);
    pm.running=false;
    if(gen!=pm.epoch)return true;
    if(wake && rc==0xe244 && pm.cancel43 && !pm.issued43 && pm_same() &&
       ms()<pm.limit && healthy_locked(104)){
        pm.phase=PM_SETTLE;pm.queued=true;pm.due=pm.limit;return true;
    }
    pm.probe=q;
    if(!wake)pm.cut_us39=cut_us;
    if(rc || !pm_same() || ms()>=pm.limit){pm_stop(rc?rc:0xe201);return true;}
    if(carry){
        if(!healthy_locked(104)){pm_stop(0xe20b);return true;}
        pm.carry=false;
        pm.repeats++;
    }
    pm.id=id;pm.before=before;
    if(wake){
        pm.floor39=q.head;pm.armed=true;pm.restore=false;
        if(restore){
            pm.success++;pm_stamp(2);
            pm.slow43=short38 && !(q.flags&512) && pm.timing[2]>=100000;
            if(trace33[0]==1)pm.probe.flags|=0x100;
            trace33[0]=short38?0x38334d50u:0x33334d50u;
            memcpy(pm.detail33,trace33,sizeof(trace33));
        }
        pm.phase=restore?PM_RESTORED:PM_READY;
    }else{
        pm.lowered=pm.restore=restore;pm.phase=PM_ASLEEP;
#ifdef __SWITCH__
    condvarWakeOne(&down_done);
#endif
    }
    return true;
}
// Enter with lock held. FullAwake work starts only after a successful ACK.
// MinimumAwake can be a background wake. It never grants an upgrade.
static bool pm_event(unsigned state){
#ifdef CPU23
    if(state==2 || state==5)cpu_abort_locked();
#endif
    unsigned prev=pm.events;
    pm.events=(prev<<4)|((state&7)+1);
    if(pm.phase==PM_OFF)return false;
    if(state==5){
        pm_stop(0);pm.phase=PM_OFF;pm.blocked=true;
    }else if(state==2){
        // Only accept a real resume with no worker in flight. A partial
        // wake ends in 3452. A full wake may be put back to sleep while
        // still queued, before the worker claims the wake under this lock.
        bool partial=pm.phase==PM_ASLEEP && pm.blocked && !pm.queued &&
            (prev&0xffffu)==0x3452u;
        bool settling=pm.phase==PM_SETTLE && !pm.blocked && pm.queued &&
            ((prev&0xfffffu)==0x34521u || (prev&0xffffffu)==0x345212u);
        bool repeat=partial||settling;
        // PANEL/READ64 share our single worker. pm_busy cancels their next
        // step. An in-flight marker or wake worker cannot be superseded.
        bool collision=pm.running || (!repeat && (pm.blocked||pm.queued)) ||
            (desk.state==RUNNING && desk.op!=SHORT_POWER && desk.op!=PANEL && desk.op!=READ64);
        power_generation++;pm.cycles++;pm.blocked=true;
        if(desk.state==ACKED){desk.state=DONE;desk.rc=0xe20d;}
        pm.sleep_ms=0;pm.lowered=false;
        memset(pm.timing,0,sizeof(pm.timing));
        memset(pm.detail33,0,sizeof(pm.detail33));
        if(collision){pm_stop(0xe20d);return false;}
        if(!healthy_locked(hist.mode) || (hist.mode!=104 && hist.mode!=166) ||
           (pm.armed && !pm_same()) || (!pm.armed && hist.mode!=104)){
            pm_stop(0xe20b);return false;
        }
        if(repeat){
            if(!pm_same() || hist.mode!=104 || (pm.restore && !pm.armed)){
                pm_stop(0xe20b);return false;
            }
        }else{
            pm.boot=hist.boot;pm.hi=hist.hi;pm.restore=false;pm.repeats=0;
        }
        pm.carry=repeat;
        pm.epoch++;pm.rc=0;
        pm.phase=PM_PREPARE;pm.queued=true;
        pm.due=ms();pm.limit=pm.due+1100;
        pm_signal();
        return true;
    }else if(state==0){
        pm.blocked=false;
        if(pm.phase==PM_ASLEEP && !pm.running && pm_same()){
            pm.phase=PM_SETTLE;pm.queued=true;pm.cancel43=pm.issued43=false;
            pm.awake_us=pm_us();pm.due=ms();pm.limit=pm.due+8000;
            pm_signal();
        }else if(pm.phase==PM_ASLEEP || pm.phase==PM_PREPARE)pm_stop(0xe20e);
    }else if(state==3||state==4||state==1){
        if(!pm.blocked && state!=1){pm_stop(0xe20f);pm.blocked=true;}
    }else pm_stop(0xe20f);
    return false;
}
static void pm_error(Result rc){
    mutexLock(&lock);
    pm_stop(rc);pm.registered=false;pm.blocked=false;
    mutexUnlock(&lock);
}
static void pm_listener(void *arg){
    (void)arg;
    PscPmModule module={0};
    Result rc=pscmInitialize();
    if(rc){pm_error(rc);return;}
    const u32 dependency=PscPmModuleId_Fs;
    rc=pscmGetPmModule(&module,(PscPmModuleId)0x342,&dependency,1,true);
    if(rc){pm_error(rc);pscmExit();return;}
    mutexLock(&lock);pm.registered=true;pm.phase=PM_OBSERVE;mutexUnlock(&lock);
    for(;;){
        rc=eventWait(&module.event,UINT64_MAX);
        if(rc)break;
        PscPmState state;u32 flags;
        rc=pscPmModuleGetRequest(&module,&state,&flags);
        if(rc)break;
        if(state!=PscPmState_Awake){
            mutexLock(&lock);
            u64 received=ms();
            if((state==2 || state==5) && auto_running44){
                auto_cancel44=true;
                // Let an already flushed request finish before preparing sleep.
                while(auto_running44 && ms()-received<200){
                    mutexUnlock(&lock);svcSleepThread(1000000);mutexLock(&lock);
                }
            }
            if(state==2 && pm.running && pm.armed && pm.restore &&
               (pm.phase==PM_VERIFY || pm.phase==PM_RAISE) &&
               ((pm.events&0xfffffu)==0x34521u || (pm.events&0xffffffu)==0x345212u)){
                if(!pm.issued43)pm.cancel43=true;
                while(pm.running && ms()-received<200){
                    mutexUnlock(&lock);svcSleepThread(1000000);mutexLock(&lock);
                }
            }
            bool wait=pm_event(state);
            if(wait)pm.limit=received+1100;
            mutexUnlock(&lock);
            if(wait){
                u64 start=received;
                for(;;){
                    mutexLock(&lock);
                    if(pm.phase==PM_PREPARE && (ms()>=pm.limit || ms()-start>=1150))pm_stop(0xe210);
                    bool done=pm.phase!=PM_PREPARE;
                    pm.sleep_ms=(unsigned)(ms()-start);
#ifdef __SWITCH__
                    // Test predicate and release the same lock atomically. Keep
                    // the old 2ms timeout for missed signals and deadline checks.
                    Result wr=done?0:condvarWaitTimeout(&down_done,&lock,2000000ULL);
                    mutexUnlock(&lock);
                    if(done)break;
                    if(wr && wr!=KERNELRESULT(TimedOut))svcSleepThread(1000000);
#else
                    mutexUnlock(&lock);
                    if(done)break;
                    svcSleepThread(2000000);
#endif
                }
            }
        }
        rc=pscPmModuleAcknowledge(&module,state);
        if(rc)break;
        if(state==PscPmState_Awake){
            mutexLock(&lock);pm_event(state);mutexUnlock(&lock);
        }
    }
    pm_error(rc);
    pscPmModuleFinalize(&module);
    pscPmModuleClose(&module);
    pscmExit();
}
static void pm_start(void){
    static Thread listener;
    Result rc=threadCreate(&listener,pm_listener,NULL,NULL,0x4000,40,3);
    if(!rc)rc=threadStart(&listener);
    if(rc)pm_error(rc);
}
