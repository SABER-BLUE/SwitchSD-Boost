// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
namespace ui45 {
struct Clicks {
    unsigned count=0;
    uint64_t last=0;
    unsigned mode=0;
    bool tap(uint64_t now,unsigned current){
        if(now-last>350)count=0;
        if(!count)mode=current;
        last=now;
        return ++count==10;
    }
    bool single(uint64_t now,unsigned current){
        if(!count || now-last<=350)return false;
        bool ok=count==1 && now-last<=600 && mode==current && current;
        count=0;
        return ok;
    }
};
struct Fade {
    int from=0,target=0;
    uint64_t start=0;
    int value(uint64_t now)const{
        auto elapsed=now-start;
        return elapsed>=80?target:from+(target-from)*int(elapsed)/80;
    }
    void set(bool active,uint64_t now){
        int next=active?255:0;
        if(next!=target){from=value(now);target=next;start=now;}
    }
};
inline uint16_t dim(uint16_t p,int x,int y){
    int b=5+((x&1)*2+(y&1))*8;
    int r=((p&31)*6+b)>>5,g=(((p>>5)&63)*6+b*2)>>6,blue=((p>>11)*6+b)>>5;
    return 0xe000|(blue<<8)|(g<<4)|r;
}
constexpr int W=336,H=56;
struct CRT {
    uint8_t light[H][W]{};
    void dot(int x,int y,int brightness){
        if(x>=0&&x<W&&y>=0&&y<H&&brightness>light[y][x])light[y][x]=uint8_t(brightness);
    }
    template<class Draw>
    void render(uint64_t ms,Draw pixel){
        for(auto &row:light)for(auto &v:row)v=0;
        const unsigned t=(ms%4000)/40;
        constexpr unsigned digits[]={0x7b6f,0x2497,0x410,0x80};
        for(int i=0;i<53;i++){
            unsigned seed=unsigned(i+1)*2654435761u;
            if((seed>>19)%7==0)continue;
            int x=9+6*i;
            int head=(seed%84+t*84*(1+(seed>>12)%3)/100)%84;
            for(int j=0;j<6;j++){
                int y=(head+84-j*7)%84;
                unsigned bits=digits[(seed>>(j*3))&3];
                int level=(155-j*24)*(x>219?330-x:111)/111;
                for(int k=0;k<15;k++)if(bits&(1u<<k)){
                    int py=y-k/3;
                    if(py>1&&py<54)dot(x+k%3,py,level*(py<9?py:9)/9);
                }
            }
        }
        constexpr int glyphs[7][7]={{15,16,16,14,1,1,30},{30,17,17,17,17,17,30},
            {30,17,17,30,17,17,30},{0,0,14,17,17,17,14},{0,0,14,17,17,17,14},
            {0,0,15,16,14,1,30},{8,8,30,8,8,9,6}};
        int beam=int(t%50)*72/50-8;
        for(int n=0;n<7;n++)for(int j=0;j<28;j++)for(int i=0;i<20;i++){
            if(!(glyphs[n][j/4]&(16>>(i/4))))continue;
            int x=20+n*24+(n>=2?12:0)+i,y=22+j;
            int pulse=int((x+t*3)%50)-25;
            int level=223-(pulse<0?-pulse:pulse)-(y%2)*47-(i%4==3)*38;
            if(y>=beam && y<beam+4)level+=32;
            dot(x,y,level);
        }
        for(int y=2;y<H-2;y++)for(int x=2;x<W-2;x++){
            int v=light[y][x],a=light[y][x-1]+light[y][x+1]+light[y-1][x]+light[y+1][x];
            int b=light[y][x-2]+light[y][x+2]+light[y-2][x]+light[y+2][x];
            int g=(v+a/6+b/16)/17;
            if(g)pixel(x,y,v*v/11000,g>15?15:g,v*v/9500);
        }
    }
};
}
