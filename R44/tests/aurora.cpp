// SPDX-License-Identifier: GPL-2.0-only
#include "../language.h"
#include "../overlay/aurora.hpp"
#include <cassert>
#include <cstdio>
struct Probe {
    int height=414;
    bool dump=false;
    void rect(int x,int y,int w,int h,int color){
        assert(x>=0 && y>=0 && x+w<=448 && y+h<=height && color>=0 && color<=4095);
        if(dump)printf("R %d %d %d %d %03x\n",x,y,w,h,color);
    }
    void text(int x,int y,int size,int color,const char* v){
        assert(x>=0 && y>=size && y<height && x<448);
        if(dump)printf("T %d %d %d %03x %s\n",x,y,size,color,v);
    }
};
int main(int argc,char**){
    aurora::Board b;
    b.online=b.active=true;
    b.protocol={SD_TEXT("当前协议 · 快降已启用","SD mode · Fast drop"),"DDR166"};
    b.result={SD_TEXT("状态","Status"),SD_TEXT("成功","Success")};
    b.samples={SD_TEXT("实测采样","Actual samples"),"1536"};
    b.check={SD_TEXT("参考读校验","Read checks"),"4 / 4"};
    b.window={SD_TEXT("有效窗口","Valid window"),"14"};
    b.groups={SD_TEXT("各组窗口","Window widths"),"14 / 14 / 14"};
    b.tap={"Tap / Trim","89 / 14"};
    b.request="3";
    Probe p;
    for(unsigned i=0;i<256;i++){
        p.dump=argc>1 && i%4==0;
        p.height=414;
        aurora::dashboard(p,i,b);
        if(p.dump)puts("END");
        p.dump=false;
        p.height=192;
        aurora::selection(p,i);
    }
}
