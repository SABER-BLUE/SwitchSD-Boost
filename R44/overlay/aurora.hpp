// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>
namespace aurora {
struct Field {
    std::string label,value="--";
    bool faint=false;
    void setText(const std::string& t){label=t;}
    void setValue(const std::string& v,bool f=false){value=v;faint=f;}
};
struct Board {
    Field protocol,result,samples,check,groups,window,tap;
    std::string request="--";
    bool online=false,busy=false,fault=false,active=false;
};
// RGB444. The Switch compositor applies its own opacity on entry and exit.
constexpr int white=0xeff, muted=0xabc, mint=0x5fd, gold=0xfc7, red=0xf89;
inline int spectrum(unsigned phase){
    constexpr int ramp[]={0x3fd,0x4cf,0x88f,0xd7f,0xf7b,0xd7f,0x79f,0x3df,0x3fd};
    unsigned i=(phase>>5)&7;
    int f=phase&31,v=0;
    for(int k=0;k<=8;k+=4)
        v|=((((ramp[i]>>k)&15)*(32-f)+((ramp[i+1]>>k)&15)*f+16)>>5)<<k;
    return v;
}
inline int wave(unsigned i){
    // Parabolic approximation, no floating point or per-frame allocation.
    int x=i&127;
    int v=(x*(128-x)+128)/256;
    return (i&128)?-v:v;
}
template<class Canvas>
void banner(Canvas& c,unsigned t,bool menu){
    // The decorative traces never represent measured throughput.
    for(int x=0;x<447;x++){
        int color=spectrum(x/2-t);
        c.rect(x,0,1,3,color);
        int y=97+wave(x/2+t)*3/4+wave(x-t)/4;
        int other=97+wave(x/2+95-t);
        int low=y<other?y:other;
        int span=(y<other?other-y:y-other)+1;
        int bright=((color>>1)&0x777)|0x113;
        c.rect(x,low-4,1,span+9,((color>>2)&0x333)|0x112);
        c.rect(x,low,1,span,((color>>1)&0x777)|0x112);
        for(int k=1;k<=4;k++)
            c.rect(x,y+(other-y)*k/5,1,1,spectrum(x/2-t+k*6)&0xbbb);
        c.rect(x,other,1,1,spectrum(x/2-t+35));
        c.rect(x,y-3,1,7,bright);
        c.rect(x,y-1,1,3,color);
        if(((x-t*2)&127)<8)c.rect(x,y-1,1,3,white);
        if(x%29==0)c.rect(x,96+wave(x*7+t/2)*3/2,2,2,color);
    }
    // MicroSD silhouette and three contact fingers.
    for(int i=0;i<32;i++){
        int cut=i<9?9-i:0;
        c.rect(23+cut,19+i,26-cut,1,spectrum(i*2-t));
    }
    for(int i=0;i<3;i++)c.rect(33+5*i,22,3,9,0x112);
    c.rect(27,42,17,3,0x112);
    c.text(60,43,27,white,"SwitchSD Boost");
    c.text(336,41,18,spectrum(130-t),"R44.2");
    c.text(23,66,15,muted,menu?SD_TEXT("CMD19  /  训练采样","CMD19  /  TRAINING"):
        "SABER-BLUE   /   emuMMC   +   SleepTrace");
}
template<class Canvas>
void dashboard(Canvas& c,unsigned t,const Board& b){
    banner(c,t,false);
    int state=b.fault?red:b.busy?gold:!b.online?muted:b.active?mint:0x8df;
    c.rect(23,137,4,27,state);
    c.text(36,159,27,state,b.protocol.value.c_str());
    c.text(188,156,17,muted,b.protocol.label.c_str());
    c.text(23,192,18,white,b.result.label.c_str());
    c.text(210,192,18,b.fault?red:b.result.faint?gold:mint,b.result.value.c_str());
    const Field *cells[]={&b.samples,&b.check,&b.window,&b.groups,&b.tap};
    for(int i=0;i<6;i++){
        int x=22+(i%3)*136,y=210+(i/3)*75;
        c.rect(x,y,130,69,0x223);
        c.rect(x,y,130,2,spectrum(i*32-t));
        c.text(x+8,y+25,14,muted,i==5?SD_TEXT("请求编号","Request ID"):cells[i]->label.c_str());
        const char* v=i==5?b.request.c_str():cells[i]->value.c_str();
        c.text(x+8,y+55,std::char_traits<char>::length(v)>=10?15:20,
               v[0]=='-'?0x889:white,v);
    }
    c.text(23,386,16,muted,SD_TEXT("待机降至 SDR104  ·  唤醒后尝试恢复","Sleep at SDR104  /  Restore on wake"));
    for(int x=22;x<425;x+=2)c.rect(x,401,2,2,spectrum(x/2-t));
}
template<class Canvas>
void selection(Canvas& c,unsigned t){
    banner(c,t,true);
    c.text(24,149,19,white,SD_TEXT("每轮 128 个采样点   /   默认 1536 次","128 taps per pass   /   Default 1536"));
    c.text(24,176,16,muted,SD_TEXT("仅影响下次训练。降低采样后请复测稳定性。","Next training only. Retest after reducing samples."));
}
} // namespace aurora
