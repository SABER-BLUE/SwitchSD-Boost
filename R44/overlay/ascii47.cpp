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
    for(int i:{119*w+49,114*w+106,117*w+150,201*w+201,246*w+197,58*w+70,
               193*w+31,308*w+133,288*w+176})
        visit(i);
    while(!queue.empty()){
        int i=queue.front();queue.pop();
        if(i>=w)visit(i-w);
        if(i<w*(h-1))visit(i+w);
        if(i%w)visit(i-1);
        if(i%w!=w-1)visit(i+1);
    }
    // The floor is shaded gray. Trace the contact edges of the hip and
    // fingers in the 224x360 source rather than keying out white clothing.
    for(int y=333;y<h;y++){
        constexpr int right[]={179,180,182,184,185,185,184,182,181,178,173,169,165,161,157,153};
        int end=y<340?179:right[y-340];
        for(int x=92;x<w;x++){
            int hipBottom=353-(x-92)*4/24;
            if(x>=end || (x<116 && y>hipBottom) ||
               (x>=116 && x<134 && y>=347) ||
               (y>=350 && x>=134 && x<142+(y-350)*2))
                outside[y*w+x]=true;
        }
    }
    // Suppress the antialiased white rim along the inside of the forearm.
    for(int y=288;y<=326;y++)outside[y*w+136]=true;
    for(int y=268;y<=272;y++)for(int x=131;x<=133;x++)outside[y*w+x]=true;
    constexpr char ramp[]=" .:-+ixotX0%#@";
    char cells[172][112];
    for(int y=0;y<172;y++){
        for(int x=0;x<112;x++){
            int sum=0,peak=0,bg=0;
            // Preserve R44.7 sampling and contrast. Ignore white canvas when
            // averaging edge cells so they cannot create a bright fringe.
            for(int j=0;j<3;j++)for(int i=0;i<2;i++){
                int k=std::min(h-1,(3*y+j)*7/10)*w+48+(2*x+i)*7/10;
                if(outside[k]){++bg;continue;}
                sum+=ink[k];peak=std::max(peak,ink[k]);
            }
            int shade=(sum+2*peak)/(8-bg);
            int level=std::clamp((313-shade+14)/25,0,13);
            cells[y][x]=bg>=3?' ':ramp[level];
        }
    }
    // Ignore single cells and disconnected pairs. Diagonal strands count
    // as connected. Only the offline converter pays for this pass.
    auto neighbors=[&](int x,int y,int& nx,int& ny){
        int n=0;
        for(int j=std::max(0,y-1);j<=std::min(171,y+1);j++)
            for(int i=std::max(0,x-1);i<=std::min(111,x+1);i++)
                if((i!=x || j!=y) && cells[j][i]!=' '){nx=i;ny=j;n++;}
        return n;
    };
    for(int y=0;y<172;y++){
        for(int x=0;x<112;x++){
            int nx=0,ny=0,tx,ty;
            int count=neighbors(x,y,nx,ny);
            bool keep=count>1 || (count==1 && neighbors(nx,ny,tx,ty)>1);
            std::putchar(keep?cells[y][x]:' ');
        }
        std::putchar(10);
    }
}
