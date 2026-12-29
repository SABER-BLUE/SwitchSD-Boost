// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
namespace ui45 {
// RGBA4444: retain one intensity step and the background opacity.
constexpr uint16_t faintMenu(uint16_t pixel,uint16_t background){
    return (background&0xf000u)|((pixel&0x0888u)>>3);
}
constexpr bool portraitExpired(uint64_t start,uint64_t now){
    return now-start>=5000;
}
struct AccountTaps {
    int left=0,right=0;
    void reset(){count=0;last=0;pressed=false;}
    unsigned count=0;
    uint64_t last=0;
    bool pressed=false;
    bool hit(int x,int y)const{return x>=left && x<right && y>=51 && y<82;}
    void press(int x,int y){
        pressed=hit(x,y);
        if(!pressed)count=0;
    }
    bool release(int x,int y,uint64_t now){
        if(!pressed || !hit(x,y)){reset();return false;}
        pressed=false;
        if(now-last>350)count=0;
        last=now;
        if(++count<5)return false;
        count=0;
        return true;
    }
};
#include "ice.inc"
constexpr int W=392,H=58;
struct Ink { int r,g,b; };
constexpr Ink portraitInk(int level){
    if(level>10)return {2+(level-10)*2,6+(level-10)*8/5,level<13?level+2:15};
    return {level/5,(level*3+2)/5,level+((level<13)?2:15-level)};
}
struct CRT {
    uint64_t started=0;
    bool fresh=true;
    void open(){fresh=true;}
    static int ease(int t,int span){
        if(t<=0)return 0;
        if(t>=span)return 256;
        int k=t*256/span;
        return k*k*(768-2*k)/65536;
    }
    template<class Draw> void render(uint64_t now,Draw pixel){
        if(fresh){started=now;fresh=false;}
        const int t=now-started>=500?500:int(now-started);
        const int scale=ease(t-115,270)+12*(ease(t-300,85)-ease(t-385,115))/256;
        const int radius=6+169*ease(t,115)/256;
        const int beam=256-ease(t-160,160);
        for(int y=0;y<H;y++){
            int dy=y-32;
            int row=scale?32+(dy*256+(dy<0?-scale/2:scale/2))/scale:-1;
            int strength=beam*12/(12+dy*dy*5);
            if((row<0||row>=H)&&strength<16)continue;
            for(int x=0;x<W;x++){
                int v=(row>=0&&row<H)?icePalette[iceIndex[row][x]]:0;
                int r=v>>8,g=(v>>4)&15,b=v&15;
                if(strength && x>=186-radius && x<=186+radius){
                    int l=strength*15/256;
                    if(l>b)b=l;
                    if(l>g)g=l;
                    if(l*3/4>r)r=l*3/4;
                }
                if(b)pixel(x,y,r,g,b);
            }
        }
    }
};
}
