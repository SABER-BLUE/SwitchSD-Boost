// SPDX-License-Identifier: GPL-2.0-only
#include <cstdio>
#include <cstring>
#include <cassert>
static char status[513],diag[513];
static int reads;
static bool missing;
static unsigned long long nowMs(){return 1;}
static bool file166(const char *path,char *p,bool write){
    assert(!write);
    if(!strcmp(path,"/S166.INI"))memcpy(p,status,513);
    else {assert(!strcmp(path,"/S166.DIA"));reads++;if(missing)return false;memcpy(p,diag,513);}
    return true;
}
#include "overlay/controller.hpp"
int main(){
    Controller c;
    for(unsigned i=0;i<2;i++){
        assert(fread(status,1,512,stdin)==512&&fread(diag,1,512,stdin)==512);
        c.readStatus();
        assert(c.error()==106 && c.s.mode==104 && !c.working());
        assert(c.tune.reason==3 && c.tune.retry==1-i && c.tune.irq==(i?0x10020:0));
        assert(c.tune.tap==(i?119:127) && c.tune.pass==(i?1:12) && !c.detail.outcome);
        TuneDetail t;Sample s=c.s;
        s.seq++;assert(!t.parse(diag,s));s=c.s;s.id++;assert(!t.parse(diag,s));
        s=c.s;s.busy=1;assert(!t.parse(diag,s));s=c.s;s.op=104;assert(!t.parse(diag,s));
    }
    c.readStatus();assert(c.error()==2&&!c.tune.reason);
    missing=true;c={};c.readStatus();assert(c.error()==106&&!c.tune.reason);
    puts("PASS E106 #1/#2, 17-bit IRQ, round/tap, missing or stale and mismatched details");
}
