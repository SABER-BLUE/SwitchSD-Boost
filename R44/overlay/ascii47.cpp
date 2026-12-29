// SPDX-License-Identifier: GPL-2.0-only
// Offline conversion: run from overlay/ with menu44.rgb on stdin, LF output.
#include <cstdio>
#include <algorithm>
int main(){
    unsigned char src[360*224*2];
    if(std::fread(src,1,sizeof src,stdin)!=sizeof src)return 1;
    constexpr char ramp[]=" .:-+ixotX0%#@";
    for(int y=0;y<120;y++){
        for(int x=0;x<112;x++){
            int sum=0,peak=0;
            for(int j=0;j<3;j++)for(int i=0;i<2;i++){
                int sx=48+(2*x+i)*70/100,sy=(3*y+j)*70/100;
                auto *q=&src[2*(sy*224+sx)];
                int p=q[0]+256*q[1];
                int ink=532-5*(p&31)-5*((p>>5)&63)-2*(p>>11);
                peak=std::max(ink,peak);sum+=ink;
            }
            int shade=(sum+2*peak)/8;
            shade=shade<13?0:std::max(0,313-shade);
            std::putchar(ramp[std::clamp((shade+14)/25,0,13)]);
        }
        std::putchar(10);
    }
}
