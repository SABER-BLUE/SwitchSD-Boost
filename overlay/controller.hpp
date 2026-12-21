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
        bool read=file166("/S166.INI",p,false) && a.parse(p);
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
            if(local==1 || local==2)local=0;
            if(waitId && s.id==waitId && !s.busy){
                local=(!s.err && (s.mode!=want || s.op!=want))?5:0;
                waitId=0;
            }
        }
        if(waitId && nowMs()>=deadline){waitId=0;local=4;}
        next=nowMs()+(waitId||s.busy?80:500);
    }
    void flip(){
        readStatus();
        if(!online || waitId || s.busy)return;
        if(s.mode!=166 && s.mode!=104){local=s.err?s.err:13;return;}
        want=s.mode==104?166:104;
        unsigned id=s.id+1;if(!id)id=1;
        alignas(64) char buf[512];command(buf,id,want==166);
        if(!file166("/S166.REQ",buf,true)){local=3;return;}
        local=0;waitId=id;deadline=nowMs()+18000;next=0;
    }
    bool working() const {return online && (waitId || (s.busy && local!=4));}
    unsigned error() const {return local?local:!online?1:waitId?0:s.err;}
};
