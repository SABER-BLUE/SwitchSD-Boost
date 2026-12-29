// SPDX-License-Identifier: GPL-2.0-only
#include "../overlay/spin44.hpp"
#include <cassert>
#include <cstdio>
using u16=uint16_t;
#include "../overlay/avatar44.hpp"
int main(){
    int count=0;
    for(int t=0;t<=12000;t+=10){
        int n=0;
        spin44(avatar44,t,[&](int x,int y,u16 pixel){
            assert(x>=0 && x<64 && y>=0 && y<64 && (pixel>>12)==15);
            if(t%3000==0){
                int a=x,b=y;
                for(int k=0;k<t/3000;k++){int old=a;a=b;b=63-old;}
                assert(pixel==avatar44[b*64+a]);
            }
            n++;
        });
        if(t==0)count=n;
        assert(n==count && n>3200);
    }
    puts("PASS avatar bounds, fixed footprint, clockwise quarter turns and loop");
}
