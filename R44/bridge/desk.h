// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdint.h>
#include <string.h>
#define DESK_MAGIC 0x34435353u
enum { PANEL=1, READ64, RAISE, LOWER, SHORT_POWER };
enum { ACKED=1, RUNNING, DONE };
typedef struct { uint32_t v[14]; } Panel;
typedef struct {
    uint32_t magic,id,op,state,rc,stage,battery,psm_rc;
    Panel panel;
    uint32_t crc,bytes,written,from,worker_rc,link,checked,reserved[7];
} Desk;
_Static_assert(sizeof(Desk)==144,"desk wire");
static inline int parse_panel(Panel *s,const unsigned char *p){
    if(memcmp(p,"S166/1 ",7))return 0;
    unsigned i=7;
    for(unsigned j=0;j<14;j++){
        uint32_t v=0;
        if(i>=512 || p[i]<'0'||p[i]>'9')return 0;
        while(i<512 && p[i]>='0' && p[i]<='9'){
            unsigned d=p[i++]-'0';
            if(v>(UINT32_MAX-d)/10)return 0;
            v=v*10+d;
        }
        if(i>=512 || p[i++]!=' ')return 0;
        s->v[j]=v;
    }
    const uint32_t *v=s->v;
    // Keep a strict 1536 default for legacy/absent configuration. R26
    // must report the exact selected count on every successful DDR panel.
    unsigned expected=1536;
    if(!memcmp(p+504,"N26:",4)){
        if(p[508]<'1'||p[508]>'6'||p[508]+p[509]!='1'+'6')return 0;
        // A native controller reset runs the original full sequence.
        // Its measured count must also be exact, regardless of next level.
        if(p[510]=='C'){
            if(p[508]!='6' || v[2]!=166 || v[5]<9 || v[5]>=128 || v[6]>127 ||
               v[8] || v[9] || v[10] || v[11]!=4 || v[12]!=19)return 0;
            expected=19;
        }else expected=p[510]=='R'?1536u:(unsigned)(p[508]-'0')*256u;
    }
    if(v[2]==166 && !v[3] && !v[4] && v[12]!=expected)return 0;
    return i<=508 && !memcmp(p+i,"END\n",4) && v[0] && v[3]<=1 && v[5]<=128 &&
        v[6]<=255 && v[7]<=31 && (v[2]==104||v[2]==166||v[2]==0||v[2]==200);
}
static inline void request_page(unsigned char *p,uint32_t id,int up){
    memset(p,' ',512);
    memcpy(p,"S166-v1:",8);p[8]=up?'1':'0';
    for(unsigned i=0;i<16;i++)p[9+i]="0123456789abcdef"[((i<8?id:~id)>>(28-4*(i%8)))&15];
    p[511]='\n';
}
static inline int mode_allowed(unsigned op,unsigned mode){
    if(mode!=104 && mode!=166)return 0;
    return op==PANEL || op==READ64 || op==SHORT_POWER ||
        (op==RAISE && mode==104) || (op==LOWER && mode==166);
}
static inline int valid_panel(const Panel *s,unsigned mode){
    const uint32_t *v=s->v;
    return v[2]==mode && !v[3] && !v[4] &&
       (mode==104 || (mode==166 && v[5]>=8 && v[11]==4));
}
// Reflected IEEE CRC-32. The Switch target already builds with +crc.
// Keep the identical portable algorithm for host tests and other CPUs.
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32) && defined(__AARCH64EL__)
#include <arm_acle.h>
#define FAST_CRC25
#endif
static inline uint32_t crc32_page(uint32_t crc,const unsigned char *data,unsigned size){
#ifdef FAST_CRC25
    // Keep a single CRC stream. Load the next cache line ahead of the chain.
    while(size>=64){
        uint64_t w[8];
        memcpy(w,data,sizeof(w));
        #pragma GCC unroll 8
        for(unsigned i=0;i<8;i++)crc=__crc32d(crc,w[i]);
        data+=64;size-=64;
    }
    while(size>=8){
        uint64_t word;
        memcpy(&word,data,sizeof(word));
        crc=__crc32d(crc,word);
        data+=8;size-=8;
    }
    while(size){crc=__crc32b(crc,*data++);size--;}
#else
    static const uint32_t lut[16]={
        0,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
        0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c
    };
    for(unsigned i=0;i<size;i++){
        crc^=data[i];
        crc=(crc>>4)^lut[crc&15];
        crc=(crc>>4)^lut[crc&15];
    }
#endif
    return crc;
}
