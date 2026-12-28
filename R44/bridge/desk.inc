// SPDX-License-Identifier: GPL-2.0-only
#include "desk.h"
// The port thread remains independent of USB, FS, and power requests.
static Desk desk={.magic=DESK_MAGIC,.worker_rc=0xd001};
static uint64_t dispatch_until;
static uint32_t sent_id,job_boot,job_hi;
static unsigned char block[65536] __attribute__((aligned(4096)));
static char status_path[4096]="/S166.INI",req_path[4096]="/S166.REQ";
static char image_path[4096]="/bootloader/sleeptrace/mesosphere.bin";
static int healthy_locked(unsigned mode){
    return heartbeat && ms()-heartbeat<1500 && !err && hist.mode==mode && hist.head &&
        !hist.fault.seq && !hist.failed && !hist.guards && !hist.rejects && !hist.aborts && !hist.raw_irq;
}
#ifdef PM20
#include "../boot44.h"
static Desk auto44;
static char boot_path44[0x301]=BOOT44_PATH;
static bool auto_running44,auto_cancel44;
static int auto_valid44(int check_mode);
static bool pm_busy(void);
static unsigned job_generation, power_generation;
#endif
static int still_valid(Desk *d,int check_mode){
    mutexLock(&lock);
#ifdef PM20
    if(d==&auto44){
        int valid=auto_valid44(check_mode);
        mutexUnlock(&lock);
        return valid;
    }
#endif
    int ok=
#ifdef PM20
        !pm_busy() && job_generation==power_generation &&
#endif
        desk.id==d->id && d->link==links && usb_phase==2 &&
        hist.boot==job_boot && hist.hi==job_hi && !hist.fault.seq && !hist.raw_irq &&
        (!check_mode || (ms()<dispatch_until && healthy_locked(d->from)));
    mutexUnlock(&lock);
    return ok;
}
static Result file_io(FsFileSystem *sd,char *path,int write,unsigned length,unsigned offset){
    FsFile file;
    Result rc=fsFsOpenFile(sd,path,write?FsOpenMode_Write:FsOpenMode_Read,&file);
    if(rc)return rc;
    s64 size=0;
    rc=fsFileGetSize(&file,&size);
    if(!rc && (path==image_path?size<65536:size!=512))rc=0xd010;
    if(!rc && write){
        if(path!=req_path || offset || length!=512)rc=0xd011;
        else rc=fsFileWrite(&file,0,block,512,FsWriteOption_Flush);
    }else if(!rc){
        FsRangeInfo info={};u64 got=0;
        fsFileOperateRange(&file,FsOperationId_InvalidateCache,offset,length,&info);
        rc=fsFileRead(&file,offset,block,length,0,&got);
        if(!rc && got!=length)rc=0xd012;
    }
    fsFileClose(&file);
    return rc;
}
static Result sample_panel(FsFileSystem *sd,Desk *d){
    Result rc=file_io(sd,status_path,0,512,0);
    if(rc)return rc;
    if(!parse_panel(&d->panel,block))return 0xd013;
    return 0;
}
#ifdef PM20
static bool pm_valid(unsigned gen);
#endif
static bool reference_valid(Desk *client,unsigned gen){
    if(client)return still_valid(client,0);
#ifdef PM20
    return pm_valid(gen);
#else
    (void)gen;return false;
#endif
}
typedef struct { FsFile file; bool open,reused; } Ref44;
static void close_ref44(Ref44 *r){
    if(r->open){fsFileClose(&r->file);r->open=false;}
}
// A handle may survive only a single synchronous wake, never another PSC cycle.
// Every pass rechecks size, invalidates, reads all bytes and computes a new CRC.
static Result pass44(FsFileSystem *sd,Desk *client,unsigned gen,unsigned *result,Ref44 *r){
    if(!reference_valid(client,gen))return 0xe201;
    bool reuse=r->open;
    Result rc=0;
    if(!reuse){
        rc=fsFsOpenFile(sd,image_path,FsOpenMode_Read,&r->file);
        if(rc)return rc;
        r->open=true;
    }
    s64 size=0;FsRangeInfo info={};
    rc=fsFileGetSize(&r->file,&size);
    if(!rc && size<65536)rc=0xd010;
    if(!rc){
        Result inv=fsFileOperateRange(&r->file,FsOperationId_InvalidateCache,0,65536,&info);
        if(inv && reuse){
            close_ref44(r);
            return pass44(sd,client,gen,result,r);
        }
        r->reused=reuse;
    }
    unsigned crc=~0u;
    for(unsigned i=0;!rc && i<65536;i+=sizeof(block)){
        if(!reference_valid(client,gen)){rc=0xe201;break;}
        u64 got=0;
        rc=fsFileRead(&r->file,i,block,sizeof(block),0,&got);
        if(!rc && got!=sizeof(block))rc=0xd012;
        if(!rc){
            crc=crc32_page(crc,block,sizeof(block));
            if(client){
                if(!i && memcmp(block+4,"MSS1",4)){rc=0xd014;break;}
                client->bytes+=sizeof(block);
            }
        }
    }
    if(rc)return rc;
    *result=~crc;return 0;
}
static Result read_reference(FsFileSystem *sd,Desk *client,unsigned gen,unsigned *result){
    Ref44 r={0};
    Result rc=pass44(sd,client,gen,result,&r);
    close_ref44(&r);
    return rc;
}
#ifdef PM20
#include "pm20.inc"
#endif
static Result disk_action(FsFileSystem *sd,Desk *d){
    Result rc;
    d->stage=4;
    if(!still_valid(d,1))return 0xd002;
#ifdef PM20
    if(d==&auto44){
        unsigned crc;
        if((rc=read_reference(sd,d,0,&crc)))return rc;
        if(crc!=PM_CRC)return 0xe204;
        if((rc=file_io(sd,boot_path44,0,512,0)))return rc;
        if(boot_mode44(block)!=1)return 0xd002;
    }
#endif
    if(d->op==READ64)return read_reference(sd,d,0,&d->crc);
    if((rc=sample_panel(sd,d)))return rc;
    unsigned seq=d->panel.v[0],id=d->panel.v[1];
    if((rc=sample_panel(sd,d)))return rc;
    if(d->panel.v[0]==seq || id!=d->panel.v[1])return 0xd015;
    if(!valid_panel(&d->panel,d->from))return 0xd016;
    if(d->op==PANEL)return 0;
    if(d->op!=RAISE && d->op!=LOWER)return 0xd017;
    unsigned want=d->op==RAISE?166:104;
    d->stage=5;
    if((rc=file_io(sd,req_path,0,512,0)))return rc;
    unsigned char expected[512];
    request_page(expected,id,block[8]=='1');
    if(memcmp(block,expected,512))return 0xd018;
    // Verify the live ID again before exactly one flushed marker write.
    if((rc=sample_panel(sd,d)))return rc;
    if(!valid_panel(&d->panel,d->from)||id!=d->panel.v[1]||!still_valid(d,1))return 0xd019;
    if(d->op==RAISE && block[503]!='2')return 0xe212;
#ifdef CPU23
    cpu_follow=false;
    if(d->op==RAISE && d->reserved[0]==CPU_TAG23){
        if(!cpu_begin())return 0xd023;
        if(!still_valid(d,1))return 0xd002;
    }
#endif
#ifdef PM20
    if(d==&auto44 && (d->panel.v[13] || memcmp(block+504,"N26:",4) || !still_valid(d,1)))return 0xd002;
#endif
    if(++id==0)id=1;
    request_page(block,id,want==166);
    d->stage=6;d->written=id;
    if((rc=file_io(sd,req_path,1,512,0)))return rc;
    d->stage=7;
    uint64_t finish=ms()+18000;
    unsigned polls=0;
    do{
        if(d->op==RAISE && polls<8){
            unsigned index=polls++;
            if(index)svcSleepThread(1000000ULL<<(index-1));
        }
        else svcSleepThread(80000000);
        if(!still_valid(d,0))return 0xd002;
        if((rc=sample_panel(sd,d)))return rc;
        if(d->panel.v[1]==id && !d->panel.v[3]){
            if(!valid_panel(&d->panel,want)||d->panel.v[13]!=want)return 0xd01a;
            d->checked=1;return 0;
        }
    }while(ms()<finish);
    return 0xd01b;
}
static Result action(Desk *d){
    d->stage=1;
    d->battery=UINT32_MAX;
    d->psm_rc=psmInitialize();
    if(!d->psm_rc){
        d->psm_rc=psmGetBatteryChargePercentage(&d->battery);
        psmExit();
    }
    if(d->op==SHORT_POWER||d->op==RAISE){
        if(d->psm_rc || d->battery<25 || d->battery>100)return 0xd020;
    }
    if(d->op==SHORT_POWER){
        d->stage=8;
        Result rc=spsmInitialize();
        if(rc)return rc;
        // HOS 17+. Short press only. Never call shutdown or enter sleep directly.
        d->stage=9;
        rc=still_valid(d,1)?serviceDispatch(spsmGetServiceSession(),12):0xd002;
        spsmExit();
        return rc;
    }
    d->stage=2;
    Result rc=fsInitialize();
    if(rc)return rc;
    FsFileSystem sd;
    d->stage=3;rc=fsOpenSdCardFileSystem(&sd);
    if(!rc){
        rc=disk_action(&sd,d);
        fsFsClose(&sd);
    }
    fsExit();
    return rc;
}
#ifdef PM20
#include "boot44.inc"
#endif
static void desk_worker(void *arg){
    (void)arg;
    mutexLock(&lock);desk.worker_rc=0;mutexUnlock(&lock);
    for(;;){
        mutexLock(&lock);
#ifdef PM20
        if(pm_work() || boot_work44()){mutexUnlock(&lock);continue;}
#endif
        if(desk.state!=ACKED || sent_id!=desk.id){
#if defined(PM20) && defined(__SWITCH__)
            // A signal before this wait is covered by the predicates above.
            // Keep the original 20 ms idle fallback. Poll stale wake data
            // more closely only while waiting for the first fresh heartbeat.
            Result wait_rc=condvarWaitTimeout(&work_signal,&lock,pm.queued?2000000ULL:20000000ULL);
            mutexUnlock(&lock);
            if(wait_rc && wait_rc!=KERNELRESULT(TimedOut))svcSleepThread(20000000);
#else
            mutexUnlock(&lock);svcSleepThread(20000000);
#endif
            continue;
        }
        desk.state=RUNNING;Desk d=desk;
        mutexUnlock(&lock);
        d.rc=still_valid(&d,1)?action(&d):0xd002;
#ifdef CPU23
        if(d.op==RAISE && d.reserved[0]==CPU_TAG23){
            bool restored=cpu_end();
            cpu_follow=restored && !d.rc && d.checked;
            if(!restored && !d.rc)d.rc=0xd024;
        }
#endif
        d.state=DONE;
        mutexLock(&lock);
#ifdef PM20
        if(!d.rc && (pm_busy() || job_generation!=power_generation) && (d.op==PANEL || d.op==READ64))d.rc=0xd002;
#endif
        desk=d;mutexUnlock(&lock);
    }
}
static void desk_packet(Frame *f,const Poll *p){
    if(p->pad[2]!=DESK_MAGIC || f->version!=3)return;
    uint32_t id=p->pad[4],op=p->pad[5];
    uint32_t next=desk.id+1;if(!next)next=1;
    uint32_t krc;memcpy(&krc,(uint8_t*)f+offsetof(Frame,rows)+54*sizeof(Row)+4,4);
    if(
#ifdef PM20
       !auto_running44 && pm_allowed(op,hist.mode) &&
#endif
       id==next && desk.state!=RUNNING && desk.state!=ACKED && !desk.worker_rc &&
       p->pad[3]==links && p->pad[7]==session_id && p->pad[6]==hist.mode &&
       p->boot==hist.boot && p->hi==hist.hi && !krc &&
       healthy_locked(hist.mode) && mode_allowed(op,hist.mode)){
        desk=(Desk){.magic=DESK_MAGIC,.id=id,.op=op,.state=ACKED,.from=hist.mode,.link=links};
#ifdef PM20
        job_generation=power_generation;
#ifdef CPU23
        if(op==RAISE && p->pad[8]==CPU_TAG23 && p->pad[9]==CPU_TAG23)desk.reserved[0]=CPU_TAG23;
#endif
#endif
        job_boot=hist.boot;job_hi=hist.hi;sent_id=0;dispatch_until=ms()+2000;
    }
    Desk copy=desk;copy.link=links;
#ifdef PM20
    pm_wire(&copy);
#ifdef CPU23
    if(p->pad[9]==CPU_TAG23)
        memcpy((uint8_t*)f+932*4,&cpu_report,sizeof(cpu_report));
#endif
    if(p->pad[9]==0x33325043u)
    {
        memcpy((uint8_t*)f+908*4,&pm.probe,sizeof(pm.probe));
        memcpy((uint8_t*)f+924*4,pm.detail33,sizeof(pm.detail33));
    }
    // SleepWire words 5..7 are reserved; neither the row offset nor the
    // frame size changes. Both records are copied under the same lock.
    memcpy((uint8_t*)f+offsetof(Frame,rows)+54*sizeof(Row)+5*4,pm.timing,sizeof(pm.timing));
#endif
    memcpy((uint8_t*)f+940*4,&copy,sizeof(copy));
}
static void desk_down(void){
    if(desk.state==ACKED){desk.state=DONE;desk.rc=0xd003;}
}
