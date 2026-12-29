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
    // Negative spaces enclosed by hair and the silhouette in menu44.rgb.
    // Seed on the full asset, never on the cropped bottom edge or highlights.
    for(int i:{119*w+49,114*w+106,117*w+150,201*w+201,246*w+197,58*w+70})
        visit(i);
    while(!queue.empty()){
        int i=queue.front();queue.pop();
        if(i>=w)visit(i-w);
        if(i<w*(h-1))visit(i+w);
        if(i%w)visit(i-1);
        if(i%w!=w-1)visit(i+1);
    }
    constexpr char ramp[]=" .:-+ixotX0%#@";
    char cells[120][112];
    for(int y=0;y<120;y++){
        for(int x=0;x<112;x++){
            int sum=0,peak=0,bg=0;
            // Preserve R44.7 sampling and contrast. Ignore white canvas when
            // averaging edge cells so they cannot create a bright fringe.
            for(int j=0;j<3;j++)for(int i=0;i<2;i++){
                int k=((3*y+j)*7/10)*w+48+(2*x+i)*7/10;
                if(outside[k]){++bg;continue;}
                sum+=ink[k];peak=std::max(peak,ink[k]);
            }
            int shade=(sum+2*peak)/(8-bg);
            int level=std::clamp((313-shade+14)/25,0,13);
            cells[y][x]=bg>=3?' ':ramp[level];
        }
    }
    // Omit isolated specks while retaining small connected garment details.
    for(int y=0;y<120;y++){
        for(int x=0;x<112;x++){
            bool connected=false;
            for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
                if((dx||dy) && x+dx>=0 && x+dx<112 && y+dy>=0 && y+dy<120 &&
                   cells[y+dy][x+dx]!=' ')connected=true;
            }
            std::putchar(connected?cells[y][x]:' ');
        }
        std::putchar(10);
    }
}
