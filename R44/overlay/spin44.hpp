// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cmath>
#include <cstdint>

// Inverse map about the pixel centre (31.5, 31.5), clockwise, 12 s per turn.
template<class Draw>
inline void spin44(const uint16_t (&src)[4096],uint64_t ms,Draw draw){
    const float angle=float(ms%12000)*(6.28318530718f/12000.f);
    const int c=std::lround(std::cos(angle)*128),s=std::lround(std::sin(angle)*128);
    for(int y=0;y<64;y++)for(int x=0;x<64;x++){
        int dx=2*x-63,dy=2*y-63;
        if(dx*dx+dy*dy>4096)continue;
        auto bound=[](int v){return v<0?0:v>63*256?63*256:v;};
        int u=bound(63*128+dx*c+dy*s),v=bound(63*128-dx*s+dy*c);
        int i=(v>>8)*64+(u>>8),right=u>=63*256?0:1,below=v>=63*256?0:64;
        // Interpolate the three 4-bit channels to avoid shimmer at slow speeds.
        auto mix=[](unsigned a,unsigned b,int f){
            unsigned rb=((a&0xf0f)*(16-f)+(b&0xf0f)*f+0x808)>>4;
            unsigned g=((a&0xf0)*(16-f)+(b&0xf0)*f+0x80)>>4;
            return (rb&0xf0f)|(g&0xf0);
        };
        unsigned top=mix(src[i],src[i+right],(u>>4)&15);
        unsigned bottom=mix(src[i+below],src[i+below+right],(u>>4)&15);
        draw(x,y,0xf000|mix(top,bottom,(v>>4)&15));
    }
}
