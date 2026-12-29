// SPDX-License-Identifier: GPL-2.0-only
#include "../overlay/crt45.hpp"
#include "../overlay/ascii47.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main(int argc,char**){
    static_assert(ui45::faintMenu(0xffff,0xe000)==0xe111);
    static_assert(ui45::faintMenu(0xff80,0xe000)==0xe110);
    static_assert(ui45::faintMenu(0x0000,0xe000)==0xe000);
    char text[172*113];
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
    // Keep the gap inside the arm and the floor beyond the hand clear.
    for(int y=137;y<=158;y++)for(int x=54;x<=62;x++)assert(text[y*113+x]==' ');
    for(int y=161;y<172;y++)for(int x=99;x<112;x++)assert(text[y*113+x]==' ');
    for(int y=169;y<172;y++)for(int x=32;x<112;x++)assert(text[y*113+x]==' ');
    assert(text[162*113+82]!=' ' && text[148*113+68]!=' ');
    assert(text[0]==' ');
    for(int i=0;i<14;i++)for(int v=0;v<2;v++){
        int delta=0;
        for(int y=0;y<5;y++)
            delta+=__builtin_popcount(ui45::alphabet47[i].rows[y])-__builtin_popcount(ui45::alt[i][v][y]);
        assert(!delta);
    }
    static_assert(ui45::reveal47(44,43,7)==0 && ui45::reveal47(39,70,7)==0);
    for(int y=0;y<172;y++)for(int x=0;x<112;x++){
        unsigned at=ui45::reveal47(y,x,ui45::mix47(y*113+x));
        assert(at<2000 && (!at || at>=250));
        if(y>=58)assert(at>=1000);
        if(y<=48)assert(at<1000);
    }
    unsigned short previous[172*112]={};
    unsigned count=0,peak=0;
    for(int t=0;t<=3600;t+=10){
        unsigned n=0;
        unsigned short cells[172*112]={};
        ui45::ascii47(text,t,[&](int x,int y,int g){
            assert(x>=0&&x<448&&y>=0&&y<1032&&g>0&&g<=15);
            auto index=ui45::index47.map[uint8_t(text[y/6*113+x/4])];
            assert(index && g==ui45::alphabet47[index].green);
            cells[y/6*112+x/4]|=1u<<((y%6)*3+x%4);
            if(unsigned(g)>peak)peak=g;
            auto ink=ui45::portraitInk(g);
            assert(ink.r<=ink.g && ink.g<ink.b && ink.b<=15);
            n++;
        });
        unsigned changed=0;
        for(int i=0;i<172*112;i++){
            int pos=i/112*113+i%112;
            bool visible=text[pos]!=' ' && unsigned(t)>=ui45::reveal47(i/112,i%112,ui45::mix47(pos));
            assert(bool(cells[i])==visible);
            if(previous[i])assert(__builtin_popcount(cells[i])==__builtin_popcount(previous[i]));
            if(previous[i] && previous[i]!=cells[i])changed++;
            previous[i]=cells[i];
        }
        if(!t)assert(n>0 && n<5000);
        if(t && t<250)assert(n==count);
        if(t==250 || t==1000)assert(n>count);
        if(t<250)assert(!cells[20*112+55]);
        if(t==980)assert(cells[20*112+55]);
        if(t<1000)assert(!cells[70*112+31]);
        if(t==2000)assert(cells[70*112+31]);
        if(t==2000){
            assert(n>10000);
            for(int y=2;y<=15;y++){
                int row=y;
                bool strand=false;
                for(int col=13;col<=(row<9?33:16);col++)strand|=cells[row*112+col]!=0;
                assert(strand);
            }
        }
        if(t>2000)assert(n==count);
        if(t==2500)assert(changed>0 && changed<1000);
        assert(n>=count);
        count=n;
    }
    assert(peak==9);
    static unsigned char original[1032][448];
    ui45::ascii47(text,2200,[](int x,int y,int g){original[y][x]=g;});
    for(int offset : {0,1,37,84,178,228,395,396,20,0}){
        unsigned dots=0,expected=0;
        ui45::portrait47(text,2200,offset,[&](int x,int y,int g){
            assert(x>=0 && x<448 && y>=84 && y<720);
            assert(y-84+offset<1032 && original[y-84+offset][x]==g);
            ++dots;
        });
        for(int y=offset;y<1032 && y<636+offset;y++)
            for(auto ink:original[y])expected+=ink!=0;
        assert(dots==expected && dots>10000);
    }
    static_assert(ui45::portraitOffset47(228,228)==396);
    static_assert(ui45::portraitOffset47(0,228)==0);
    static_assert(ui45::portraitOffset47(114,228)==198);
    static_assert(ui45::portraitOffset47(999,0)==0);
    static_assert(!ui45::portraitExpired(123,5122) && ui45::portraitExpired(123,5123));
    assert(text[112*113+75]==' ' && text[136*113+89]==' ' && text[138*113+92]==' ' && text[149*113+110]==' ');
    ui45::AccountTaps seq{170,280};
    auto tap=[&](int x,int y,unsigned ms){seq.press(x,y);return seq.release(x,y,ms);};
    for(unsigned i=1;i<=5;i++)assert(!tap(40,64,i*50));
    for(unsigned i=1;i<=10;i++)assert(tap(200,64,i*350)==(i%5==0));
    for(unsigned i=0;i<10;i++)assert(!tap(30,110,4000+i*50));
    for(unsigned i=0;i<4;i++)assert(!tap(200,64,5000+i*100));
    assert(!tap(200,64,5651));
    seq.press(200,64);assert(!seq.release(130,64,5700));
    assert(!seq.release(200,64,5800));
    assert(!seq.count);
    ui45::CRT crt{};
    unsigned fixed=0,first=0;
    for(int ms=0;ms<4000;ms+=20){
        unsigned total=0;
        unsigned char buf[ui45::H][ui45::W][3]{};
        crt.render(ms,[&](int x,int y,int r,int g,int b){
            assert(x>=0&&x<ui45::W&&y>=0&&y<ui45::H&&r<=15&&g<=15&&b<=15);
            assert(r>=0 && g>=r && b>=g);
            if(ms>=500)assert(y>0 && y<ui45::H-1 && x>0 && x<ui45::W-1);
            total+=b;
            buf[y][x][0]=r*17;buf[y][x][1]=g*17;buf[y][x][2]=b*17;
        });
        if(!ms)first=total;
        if(ms==500){fixed=total;assert(first>0 && fixed>100000);}
        if(ms>=500)assert(total==fixed);
        if(argc>1)fwrite(buf,1,sizeof(buf),stdout);
    }
    crt.open();
    unsigned restart=0;
    crt.render(9000,[&](int,int,int,int,int b){restart+=b;});
    assert(first==restart);
    if(argc==1)puts("PASS ASCII grid, eyes, head and body reveal and independent glyphs, fixed cell luminance, ice blue portrait, honeycomb, steady glow, reopen, account five-tap, auto return, timeout, outside and drag cancellation");
}
