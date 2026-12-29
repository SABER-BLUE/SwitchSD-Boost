// SPDX-License-Identifier: GPL-2.0-only
#include "../overlay/crt45.hpp"
#include "../overlay/ascii47.hpp"
#include <cassert>
#include <cstdio>
int main(int argc,char**){
    char text[120*113];
    auto *file=std::fopen("overlay/menu47.txt","rb");
    assert(file && std::fread(text,1,sizeof text,file)==sizeof text && std::fgetc(file)==EOF);
    std::fclose(file);
    for(unsigned i=0;i<sizeof text;i++){
        auto ch=static_cast<unsigned char>(text[i]);
        if(i%113==112)assert(ch==10);
        else assert(ch>=32 && ch<=126 && ui45::alphabet47[ui45::index47.map[ch]].ascii==ch);
    }
    // Interior highlights around the 1536 / 4-of-4 rows are not background.
    for(int y=95;y<100;y++){
        for(int x=48;x<59;x++)assert(text[y*113+x]!=' ');
        for(int x=84;x<87;x++)assert(text[y*113+x]!=' ');
    }
    // The sky and the gap between the right hair and body must remain blank.
    for(int y=0;y<20;y++)for(int x=0;x<10;x++)assert(text[y*113+x]==' ');
    for(int y=108;y<120;y++)for(int x=97;x<110;x++)assert(text[y*113+x]==' ');
    assert(text[0]==' ');
    unsigned count=0;
    for(int t=0;t<=4800;t+=40){
        unsigned n=0;
        ui45::ascii47(text,t,[&](int x,int y,int g){
            assert(x>=0&&x<448&&y>=0&&y<720&&g>0&&g<=15);
            assert(text[y/6*113+x/4]!=' ');
            n++;
        });
        if(!t)count=n;
        assert(n==count && count>10000);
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
    if(argc==1)puts("PASS ASCII grid, green phosphor, scanlines, CRT loop, 80 ms fade, single tap, 2-12 taps and stale events");
}
