// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#define PLAN57_CODES "123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwx"
#define PLAN57_COUNT 59u
#define FIRST59 1u
#define LAST59 18u
// 1..4 historical controls, then B/AUTO/C x T4/6/7 x five entry timings.
// The final ten isolate PTO and the extra delay after programming Tap.
static inline unsigned decode57(char c){
    for(unsigned i=0;i<PLAN57_COUNT;i++)if(PLAN57_CODES[i]==c)return i+1;
    return 0;
}
static inline unsigned decode59(char c){
    unsigned id=decode57(c);
    return id>=FIRST59 && id<=LAST59?id:0;
}
static inline unsigned when57(unsigned id){return id<5?0:(id-5)%5;}
static inline unsigned drive57(unsigned id){
    return id<=4?id:id<20?3:id<35?1:id<50?2:3;
}
static inline unsigned trim57(unsigned id){
    return id>=50?4:((id-5)/5)%3==0?4:((id-5)/5)%3==1?6:7;
}
static inline unsigned wait57(unsigned id){return id>=55 || id==4?0:2;}
static inline unsigned skip57(unsigned id){return id>=50 && id<55;}

// Queue: B/AUTO/C x T4/6/7, pull-down before CHECK or after clock change.
static inline unsigned mapped59(unsigned job){
    return job && job<=LAST59 ? 5+5*((job-1)%9)+(job<=9?1:4) : 0;
}
// Balance position within each eight-group block. Profiles are 0..7.
// 6.1+: bit 0 re-entry, bits 1..2 order; cfg62 can override either.
static inline unsigned profile59(unsigned job,unsigned index){
    return (index+(job<=9?job-1:7-(job-10)))&7;
}

// 6.2: bounded SDMMC1 sweeps only. No device addresses on the wire.
typedef struct { unsigned wait,pre,post,gate,gap,late,reenter,order; } Timing62;
static inline Timing62 timing62(unsigned cfg,unsigned profile){
    static const unsigned delay[]={0,1,2,4},gap[]={2000,1000,3000,4000};
    static const unsigned order[]={0,0,4,5,6,1,2,3};
    unsigned policy=(cfg>>12)&3,dir=(cfg>>14)&7;
    return (Timing62){delay[cfg&3],1u<<((cfg>>2)&3),delay[(cfg>>4)&3],delay[(cfg>>6)&3],
        gap[(cfg>>8)&3],delay[(cfg>>10)&3],policy?policy-1:profile&1,
        dir?order[dir]:order[1+((profile>>1)&3)]};
}
static inline int allowed62(unsigned cfg){
    Timing62 t=timing62(cfg,0);
    return !(cfg>>19) && ((cfg>>12)&3)!=3 && t.wait+t.pre+t.post+t.gate+t.late<=12;
}
// Padding at [64,80) holds cfg and its complement. A blank slot means defaults.
static inline unsigned config62(const char *s){
    unsigned a=0,b=0,blank=0;
    for(unsigned i=64;i<80;i++){
        char c=s[i];
        if(c==' '){blank++;continue;}
        if(!((c>='0' && c<='9') || (c>='a' && c<='f')))return ~0u;
        unsigned n=c<='9'?c-'0':c-'a'+10;
        if(i<72)a=(a<<4)|n;else b=(b<<4)|n;
    }
    if(blank==16)return 0;
    return !blank && a==~b && allowed62(a)?a:~0u;
}
