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
    assert(fread(status,1,512,stdin)==512&&fread(diag,1,512,stdin)==512);
    Controller c;c.readStatus();
    assert(c.s.mode==166&&c.error()==16301&&c.detail.outcome==2&&c.detail.irq==32&&c.detail.stage==5);
    assert(c.detail.blocks==3&&c.detail.errors==1&&reads==1);
    c.readStatus();assert(c.error()==2&&!c.detail.outcome&&reads==1);
    c={};missing=true;c.readStatus();assert(c.error()==16301&&!c.detail.outcome);
    missing=false;
    ReadDetail d;Sample s=c.s;
    s.seq++;assert(!d.parse(diag,s));s=c.s;s.id++;assert(!d.parse(diag,s));
    strcpy(status,"S166/1 99 1 166 0 0 14 89 14 14 14 14 4 1536 166 END\n");
    c={};c.readStatus();assert(!c.error()&&reads==2&&!c.detail.outcome);
    puts("PASS actual S166/1 and S166D/1 paired, stale, missing, mismatched and clean pages");
}
