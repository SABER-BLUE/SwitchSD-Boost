// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "status.hpp"
struct ReadDetail {
    unsigned outcome=0,stage=0,irq=0,blocks=0,errors=0;
    bool parse(const char *p, const Sample& s) {
        unsigned seq=0,id=0,code=0;
        char end[8]={};
        return s.err==16301 && std::sscanf(p,"S166D/1 %u %u %u %u %u %u %u %u %7s",
            &seq,&id,&code,&outcome,&stage,&irq,&blocks,&errors,end)==9 &&
            seq==s.seq && id==s.id && code==s.err && !std::strcmp(end,"END") &&
            outcome>=1 && outcome<=3 && stage<=6 && irq<=65535 && blocks && blocks<=65535 && errors;
    }
};
struct TuneDetail {
    unsigned reason=0,pass=0,tap=0,irq=0,retry=0;
    bool parse(const char *p,const Sample& s) {
        unsigned seq=0,id=0;
        char end[8]={};
        return s.err==106 && !s.busy && s.op==166 &&
            std::sscanf(p,"S166T/1 %u %u %u %u %u %u %u %7s",
            &seq,&id,&reason,&pass,&tap,&irq,&retry,end)==8 &&
            seq==s.seq && id==s.id && !std::strcmp(end,"END") &&
            reason>=1 && reason<=4 && pass>=1 && pass<=12 && tap<128 && irq<=0x1ffff && retry<=1;
    }
};
struct Controller {
    TuneDetail tune{};
    ReadDetail detail{};
    Sample s{};
    unsigned long long next=0,deadline=0;
    unsigned waitId=0,want=0,local=0;
    bool online=false;
    void readStatus(){
        alignas(64) char p[513]={}; Sample a{};
        detail={};tune={};
        bool read=file166("/S166.INI",p,false) && a.parse(p,sizeof(p));
        if(!read || a.seq==s.seq){
            online=false;local=read?2:1;
        }else{
            online=true;s=a;
            if(a.err==16301 && !a.busy) {
                ReadDetail d{};
                if(file166("/S166.DIA",p,false) && d.parse(p,s)) detail=d;
            }
            if(a.err==106 && !a.busy) {
                TuneDetail t{};
                if(file166("/S166.DIA",p,false) && t.parse(p,s)) tune=t;
            }
            if(local==30 && (s.guard=='2' || s.mode!=104))local=0;
            if(local==1 || local==2 || (local==26 && s.mode==104))local=0;
            if(waitId && s.id==waitId && !s.busy){
                local=(!s.err && (s.mode!=want || s.op!=want))?5:0;
                if(!local && !s.err && want==166 && s.scans!=s.expected())local=29;
                waitId=0;
            }
        }
        if(waitId && nowMs()>=deadline){waitId=0;local=4;}
        // Poll at most once per frame for the first four frames, then back off.
        unsigned long long now=nowMs();
        next=now+(waitId && deadline>now+17920?8:waitId||s.busy?80:500);
    }
    void selectCount(unsigned count){
        readStatus();
        if(!online || waitId || s.busy)return;
        if(s.mode!=104 || s.err){local=s.err?s.err:26;return;}
        if(!s.target || !count || count>1536 || count%256){local=27;return;}
        local=0;
        alignas(64) char cfg[513]={};
        if(!file166("/S166.CFG",cfg,false) || std::memcmp(cfg,"S166-N26:",9) ||
           cfg[9]!='0'+int(s.target/256) || cfg[10]!='7'-int(s.target/256) ||
           cfg[511]!=10){local=27;return;}
        for(unsigned i=11;i<511;i++)if(cfg[i]!=' '){local=27;return;}
        if(count==s.target)return;
        cfg[9]='0'+count/256;cfg[10]='7'-count/256;
        if(!file166("/S166.CFG",cfg,true)){local=3;return;}
        readStatus();
        if(online && (s.target!=count || s.mode!=104 || s.busy))local=28;
    }
    void flip(unsigned expectedMode=0){
        readStatus();
        if(expectedMode && s.mode!=expectedMode)return;
        if(!online || waitId || s.busy)return;
        if(s.mode!=166 && s.mode!=104){local=s.err?s.err:13;return;}
        if(s.mode==104 && (!s.target || (local==28 || local==27))){local=27;return;}
        if(s.mode==104 && (s.guard!='2' || s.err==30)){local=30;return;}
        want=s.mode==104?166:104;
        unsigned id=s.id+1;if(!id)id=1;
        alignas(64) char buf[512];command(buf,id,want==166);
        if(!file166("/S166.REQ",buf,true)){local=3;return;}
        local=0;waitId=id;deadline=nowMs()+18000;next=0;
    }
    // Only fresh pending ON can issue a second read in this click.
    // No command replay. Driver still enforces its own minimum idle time.
    template<class Wait> void prime34(Wait waitIdle){
        if(!waitId || want!=166 || !online || s.busy)return;
        readStatus();
        if(waitId && online && s.id==waitId && s.busy && !s.err &&
           s.mode==104 && s.op==166 && s.guard=='2'){
            waitIdle();
            if(nowMs()<deadline)readStatus();
        }
    }
    bool working() const {return online && (waitId || (s.busy && local!=4));}
    unsigned error() const {
        if(!online)return local?local:1;
        if(!waitId && s.err)return s.err;
        if(!s.busy && !waitId && s.mode==166 && s.target && s.scans!=s.expected())return 29;
        return local;
    }
};
