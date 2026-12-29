// SPDX-License-Identifier: GPL-2.0-only
// Offline conversion: run from overlay/ with menu44.rgb on stdin, LF output.
#include <cstdio>
#include <algorithm>
#include <queue>
int main(){
    constexpr int w=224,h=360;
    unsigned char src[h*w*2];
    if(std::fread(src,1,sizeof src,stdin)!=sizeof src)return 1;
    int ink[w*h];
    bool outside[w*h]={};
    std::queue<int> queue;
    auto visit=[&](int i){
        if(!outside[i] && ink[i]<13){outside[i]=true;queue.push(i);}
    };
    // Only white connected to the outer canvas is empty. Work on the
    // uncropped asset so highlights touching the crop survive.
    for(int i=0;i<w*h;i++){
        int p=src[2*i]+256*src[2*i+1];
        ink[i]=532-5*(p&31)-5*((p>>5)&63)-2*(p>>11);
        if(i<w||i>=w*(h-1)||i%w==0||i%w==w-1)visit(i);
    }
    while(!queue.empty()){
        int i=queue.front();queue.pop();
        if(i>=w)visit(i-w);
        if(i<w*(h-1))visit(i+w);
        if(i%w)visit(i-1);
        if(i%w!=w-1)visit(i+1);
    }
    constexpr char ramp[]=" .:-+ixotX0%#@";
    for(int y=0;y<144;y++){
        for(int x=0;x<149;x++){
            int sum=0,peak=0,bg=0;
            // Area sample the original R44.7 crop in 3x5 display cells.
            for(int j=0;j<5;j++)for(int i=0;i<3;i++){
                int k=((5*y+j)*7/20)*w+48+(3*x+i)*7/20;
                sum+=ink[k];peak=std::max(peak,ink[k]);bg+=outside[k];
            }
            int shade=(sum+5*peak)/20;
            int level=std::clamp((313-shade+14)/25,0,13);
            std::putchar(bg>=10?' ':ramp[level]);
        }
        std::putchar(10);
    }
}
