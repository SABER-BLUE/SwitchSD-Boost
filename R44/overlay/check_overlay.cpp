// SPDX-License-Identifier: GPL-2.0-only
#include <cassert>
#include <cstdio>
#include <cstring>
static unsigned long long ticks;
static unsigned long long nowMs(){return ticks;}
static bool missing,stuck,noWrite;
static unsigned seq,id,mode=104,busy,err,op,writes;
static char request[512];
static bool file166(const char *path,char *p,bool write){
    if(write){
        assert(!strcmp(path,"/S166.REQ"));
        if(noWrite)return false;
        writes++;memcpy(request,p,512);return true;
    }
    if(!strcmp(path,"/S166.DIA"))return false;
    assert(!strcmp(path,"/S166.INI"));
    if(missing)return false;
    if(!stuck)seq++;
    snprintf(p,512,"S166/1 %u %u %u %u %u %s %u END\n",seq,id,mode,busy,err,
        mode==166?"14 89 14 14 14 14 4 1536":"0 0 0 0 0 0 0 0",op);
    p[503]='2';memcpy(p+504,"N26:61",6);p[511]='\n';
    return true;
}
#include "controller.hpp"
int main(){
    char block[513]={};unsigned count=0;
    while(fread(block,1,512,stdin)==512){
        Sample response{};assert(response.parse(block));
        if(count==0)assert(response.mode==104 && !response.op);
        else if(count<=40)assert(response.id==count && response.mode==((count%2)?166:104) && response.op==response.mode && !response.err);
        else assert(response.mode==104 && response.err);
        ++count;
    }
    assert(count==49);
    Sample check32{};
    char frame[513]={};
    assert(file166("/S166.INI",frame,false));
    frame[501]='F';
    for(char code:"YNCSBIX"){
        if(!code)break;
        frame[502]=code;
        assert(check32.parse(frame,sizeof(frame)) && check32.fast32==code);
    }
    frame[502]='?';assert(check32.parse(frame,sizeof(frame)) && !check32.fast32);
    frame[502]='Y';assert(check32.parse(frame) && !check32.fast32);
    puts("PASS R32 fast marker states and legacy panel");
    Controller c;
    c.readStatus();assert(c.online && !c.error() && c.s.mode==104);
    c.flip();assert(writes==1 && !memcmp(request,"S166-v1:100000001fffffffe",25) && request[511]=='\n');
    c.flip();assert(writes==1 && c.working() && !c.error());
    id=1;busy=1;op=166;c.readStatus();assert(c.working() && c.s.mode==104);
    c.s.busy=0;auto before=ticks;auto seq34=seq;
    c.prime34([](){ticks+=2;});
    assert(writes==1 && c.working() && ticks==before+2 && seq==seq34+2);
    c.prime34([](){assert(false);});assert(writes==1);
    puts("PASS R34 immediate pair, one write, 2ms idle wait");
    busy=0;mode=166;c.readStatus();assert(!c.working() && !c.error() && c.s.mode==166 && c.s.scans==1536);
    c.flip();assert(writes==2 && request[8]=='0');
    id=2;op=mode=104;c.readStatus();assert(!c.working() && !c.error() && c.s.mode==104);
    c.flip();id++;op=166;err=104;c.readStatus();assert(c.error()==104 && !c.working() && c.s.mode==104);
    c.flip();assert(c.working() && !c.error());id++;err=0;c.readStatus();assert(c.error()==5);
    missing=true;c.flip();assert(c.error()==1 && !c.online);missing=false;
    stuck=true;c.flip();assert(c.error()==2 && !c.online);stuck=false;
    noWrite=true;c.flip();assert(c.error()==3);noWrite=false;
    c.flip();ticks+=18001;c.readStatus();assert(c.error()==4 && !c.working());
    mode=200;c.flip();assert(c.error()==13 && writes==5 && c.s.mode==200);
    Sample s{};
    assert(!s.parse("S166/1 2 9 166 0 0 0 0 0 0 0 0 0 0 166 END"));
    assert(!s.parse("[S166]\nversion=1\nstatus=offline\n"));
    puts("PASS overlay ack, immediate status, duplicate, stale, offline, timeout, write error, training, mismatch, 200 read only");
}
