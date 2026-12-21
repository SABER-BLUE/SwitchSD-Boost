// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdio>
#include <cstring>
struct Sample {
    unsigned seq,id,mode,busy,err,width,tap,trim,a,b,c,checks,scans,op;
    bool parse(const char* p){
        char end[8]={};
        return std::sscanf(p,"S166/1 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %7s",
            &seq,&id,&mode,&busy,&err,&width,&tap,&trim,&a,&b,&c,&checks,&scans,&op,end)==15 &&
            !std::strcmp(end,"END") && seq && busy<=1 && width<=128 && tap<=255 && trim<=31 &&
            (mode==0 || mode==104 || mode==166 || mode==200) &&
            (mode!=166 || err || (checks==4 && width>=8));
    }
};
static void command(char *p,unsigned id,bool up){
    std::snprintf(p,512,"S166-v1:%c%08x%08x",up?'1':'0',id,~id);
    std::memset(p+25,' ',486);p[511]='\n';
}
