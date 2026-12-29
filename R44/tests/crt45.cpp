// SPDX-License-Identifier: GPL-2.0-only
#include "../overlay/crt45.hpp"
#include <cassert>
#include <cstdio>
int main(int argc,char**){
    for(int gain=5;gain<=32;gain++)for(int x=0;x<2;x++){
        for(int p=0;p<65536;p++){
            auto color=ui45::phosphor46(p,x,gain);
            assert((color&0xf00f)==0xe000 && ((color>>4)&15)<=7);
            assert(((color>>8)&15)==((color>>4)&15)/4);
        }
    }
    for(int y=0;y<720;y++){
        assert(ui45::gain46(y,y)>ui45::gain46(y,-24));
        if(!(y&1))assert(ui45::gain46(y,y)>ui45::gain46(y+1,y));
    }
    ui45::Clicks seq;
    for(int n=1;n<=12;n++){
        seq={};
        for(int i=0;i<n;i++){
            assert(seq.tap(i*150,104)==(i==9));
            assert(!seq.single(i*150+350,104));
        }
        assert(seq.single((n-1)*150+351,104)==(n==1));
        assert(!seq.single(n*150+400,104));
    }
    seq.tap(100,104);assert(!seq.single(480,166));
    seq.tap(1000,166);assert(!seq.single(2000,166));
    ui45::Fade f;f.set(true,100);
    assert(!f.value(100)&&f.value(140)==127&&f.value(180)==255);
    f.set(false,220);assert(!f.value(300));
    ui45::CRT crt{};
    for(int ms=0;ms<4000;ms+=40){
        unsigned char buf[ui45::H][ui45::W][3]{};
        crt.render(ms,[&](int x,int y,int r,int g,int b){
            assert(x>=0&&x<ui45::W&&y>=0&&y<ui45::H&&r<=15&&g<=15&&b<=15);
            buf[y][x][0]=r*17;buf[y][x][1]=g*17;buf[y][x][2]=b*17;
        });
        if(argc>1)fwrite(buf,1,sizeof(buf),stdout);
    }
    if(argc==1)puts("PASS green phosphor, scanlines, CRT loop, 80 ms fade, single tap, 2-12 taps and stale events");
}
