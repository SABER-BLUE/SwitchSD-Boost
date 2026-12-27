// SPDX-License-Identifier: GPL-2.0-only
#include <cassert>
#include <cstdio>
#include <cstring>
static char gate='2';
static unsigned seq,level=6,mode=104,writes,tag=1;
static unsigned long long nowMs(){return 20;}
static bool file166(const char* path,char* p,bool write){
    if(!strcmp(path,"/S166.CFG")){
        if(write){
            assert(mode==104 && p[9]+p[10]=='1'+'6' && p[511]=='\n');
            writes++;if(tag==1)level=p[9]-'0';
        }else{
            memset(p,' ',511);p[511]='\n';
            memcpy(p,"S166-N26:",9);p[9]='0'+level;p[10]='7'-level;
        }
        return true;
    }
    assert(!write && !strcmp(path,"/S166.INI"));
    snprintf(p,512,"S166/1 %u 1 %u 0 0 14 89 14 14 14 14 4 %u %u END\n",++seq,mode,mode==166?level*256:0,mode);
    p[511]='\n';
    p[503]=gate;
    if(tag){memcpy(p+504,"N26:",4);p[508]='0'+level;p[509]='7'-level;}
    return true;
}
#include "../overlay/controller.hpp"
int main(){
    char sample[513]={};
    std::snprintf(sample,sizeof(sample),"S166/1 10 9 166 0 0 14 89 14 14 14 14 4 1536 166 END\n");
    memcpy(sample+504,"N26:16R\n",8);
    Sample a{};
    assert(a.parse(sample,sizeof(sample)) && a.target==256 && a.expected()==1536 && a.native);
    sample[510]=' ';
    assert(a.parse(sample,sizeof(sample)) && a.expected()==256 && !a.native);
    std::snprintf(sample,sizeof(sample),"S166/1 10 9 166 0 0 9 89 14 0 0 0 4 19 166 END\n");
    memcpy(sample+504,"N26:61C\n",8);
    assert(a.parse(sample,sizeof(sample)) && a.cached && a.expected()==19 && a.scans==19);
    sample[510]=' ';assert(a.parse(sample,sizeof(sample)) && a.expected()!=19);
    Controller c;
    for(char g : "0134 "){
        gate=g;c.flip();assert(c.error()==30 && writes==0 && !c.working());
    }
    gate='2';c.readStatus();assert(!c.error() && c.s.guard=='2');
    for(unsigned n=1;n<=6;n++){
        c.selectCount(n*256);
        assert(c.online && writes==n && !c.error() && c.s.target==n*256);
        mode=166;c.selectCount(256*(n%6+1));assert(writes==n && c.error()==26 && c.s.scans==n*256);mode=104;
    }
    c.selectCount(300);assert(c.error()==27 && writes==6);
    tag=2;c.selectCount(256);assert(c.error()==28 && level==6);
    tag=0;c.selectCount(256);assert(c.error()==27 && writes==7);
    c.flip();assert(c.error()==27 && writes==7);
    puts("PASS R26 overlay select, active lock, invalid, stale reply, old driver");
}
