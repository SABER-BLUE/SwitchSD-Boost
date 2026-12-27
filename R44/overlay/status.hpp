// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdio>
#include <cstring>
struct Sample {
    unsigned seq,id,mode,busy,err,width,tap,trim,a,b,c,checks,scans,op;
    unsigned target=0;
    bool native=false,cached=false;
    char guard=0,fast32=0;
    unsigned expected() const {return cached?19u:native?1536u:target;}
    bool parse(const char* p,std::size_t capacity=0){
        // Short legacy text is valid for display only. A level requires
        // a full sector, including its terminal newline, plus a terminator.
        if(capacity>=513 && p[511]==10 && p[512]==0 && !std::memcmp(p+504,"N26:",4) && p[508]>='1' && p[508]<='6' &&
           p[508]+p[509]=='1'+'6')target=(p[508]-'0')*256u;
        else target=0;
        fast32=capacity>=513 && p[511]==10 && p[512]==0 && p[501]=='F' && p[502] &&
            std::strchr("YNCSBIX",p[502])?p[502]:0;
        guard=target && p[503]>='0' && p[503]<='4' ? p[503] : 0;
        cached=target==1536 && p[510]=='C';
        native=target && p[510]=='R';
        char end[8]={};
        return std::sscanf(p,"S166/1 %u %u %u %u %u %u %u %u %u %u %u %u %u %u %7s",
            &seq,&id,&mode,&busy,&err,&width,&tap,&trim,&a,&b,&c,&checks,&scans,&op,end)==15 &&
            !std::strcmp(end,"END") && seq && busy<=1 && width<=128 && tap<=255 && trim<=31 &&
            (mode==0 || mode==104 || mode==166 || mode==200) &&
            (!cached || (mode==166 && width>=9 && width<128 && tap<=127 && checks==4 && scans==19 && !a && !b && !c)) &&
            (mode!=166 || err || (checks==4 && width>=8));
    }
};
static void command(char *p,unsigned id,bool up){
    std::snprintf(p,512,"S166-v1:%c%08x%08x",up?'1':'0',id,~id);
    std::memset(p+25,' ',486);p[511]='\n';
}
