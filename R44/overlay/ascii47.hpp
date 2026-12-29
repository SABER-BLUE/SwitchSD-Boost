// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
namespace ui45 {
// Each cell contains exactly one printable ASCII glyph. A blank row and
// column separate adjacent 3x5 glyphs in each 4x6 cell.
struct Glyph47 {char ascii; int rows[5]; int green;};
constexpr Glyph47 alphabet47[]={
    {' ',{0,0,0,0,0},0},{'.',{0,0,0,0,2},3},{':',{0,2,0,2,0},4},
    {'-',{0,0,7,0,0},4},{'+',{0,2,7,2,0},5},{'i',{2,0,2,2,7},5},
    {'x',{0,5,2,5,0},6},{'o',{0,2,5,5,2},6},{'t',{2,7,2,2,3},6},
    {'X',{5,5,2,5,5},7},{'0',{7,5,5,5,7},7},{'%',{5,3,2,6,5},8},
    {'#',{5,7,5,7,5},8},{'@',{7,5,7,4,7},9}
};
constexpr auto index47=[]{
    struct Table {uint8_t map[256]{};} table;
    for(unsigned i=0;i<sizeof(alphabet47)/sizeof(Glyph47);++i)
        table.map[unsigned(alphabet47[i].ascii)]=i;
    return table;
}();
// Each variant lights exactly as many pixels as its source glyph.
// Never substitute spaces or change the source brightness.
inline constexpr uint8_t alt[14][2][5]={
    {{0,0,0,0,0},{0,0,0,0,0}},
    {{0,2,0,0,0},{0,0,2,0,0}},
    {{0,0,0,2,4},{0,5,0,0,0}},
    {{0,4,2,1,0},{0,1,2,4,0}},
    {{0,5,2,5,0},{2,2,2,2,2}},
    {{0,2,5,5,2},{0,7,0,7,0}},
    {{0,2,7,2,0},{0,5,5,2,0}},
    {{2,0,2,2,7},{0,2,5,2,5}},
    {{5,5,5,5,0},{7,2,2,2,3}},
    {{5,3,2,6,5},{5,5,7,1,1}},
    {{7,5,7,4,7},{7,5,7,5,3}},
    {{5,5,2,5,5},{7,1,7,4,4}},
    {{7,4,7,3,7},{7,5,5,5,7}},
    {{7,5,5,5,7},{7,1,7,5,7}}
};
// Change strokes only. The original glyph sets the fixed light level.
constexpr uint32_t mix47(uint32_t v){
    v^=v>>16; v*=0x7feb352du;
    v^=v>>15; v*=0x846ca68bu;
    return v^(v>>16);
}
// Coordinates follow the tilted eyes and jaw of menu47.txt.
// Include the rim of each eye: the iris is mostly negative space.
constexpr unsigned revealUnits47(int row,int col,unsigned hash){
    int dx=col-(col<57?44:70);
    int dy=row-(col<57?41:36);
    int tilt=5*dy+dx;
    if(7*dx*dx+tilt*tilt<=650)return 0;
    int side=col>58?col-58:58-col;
    int jaw=57-(side<22?side*side/60:8);
    if(row<=jaw){
        int x=dx<0?-dx:dx, y=dy<0?-dy:dy;
        int distance=(x>y?x:y)*5+(x>y?y:x)*2;
        if(distance<=34)return 100;
        return 100+(distance-34)*3/4+hash%46;
    }
    if(row<=51)return 400;
    return 400+(row-50)*345/121+hash%55;
}
// One reveal unit spans 2.5 ms. Keep ambient glyph timing independent.
constexpr unsigned reveal47(int row,int col,unsigned hash){
    return (5*revealUnits47(row,col,hash)+1)/2;
}
template<class Dot>
void ascii47(const char* text,uint64_t elapsed,Dot dot,int first=0,int end=172){
    auto level=[&](int r,int c){
        if(r<0||r>=172||c<0||c>=112)return 0;
        return alphabet47[index47.map[uint8_t(text[r*113+c])]].green;
    };
    const unsigned frame=elapsed/20;
    for(int row=first;row<end;row++){
        for(int col=0;col<112;col++){
            const int pos=row*113+col;
            auto index=index47.map[uint8_t(text[pos])];
            if(!index)continue;
            unsigned h=mix47(pos);
            if(elapsed<2000 && elapsed<reveal47(row,col,h))continue;
            const auto &g=alphabet47[index];
            auto edge=[&](int n){return n>g.green+2||n<g.green-2;};
            unsigned variant=0;
            if(h%4 && !edge(level(row-1,col)) && !edge(level(row+1,col))
                    && !edge(level(row,col-1)) && !edge(level(row,col+1))){
                unsigned step=120/(4+h%5);
                variant=((frame+h%step)/step+1)%3;
            }
            for(int dy=0;dy<5;dy++){
                int bits=variant?alt[index][variant-1][dy]:g.rows[dy];
                for(int dx=0;dx<3;dx++)if(bits&(4>>dx))
                    dot(col*4+dx,row*6+dy,g.green);
            }
        }
    }
}
constexpr int portraitTravel47=172*6-(720-84);
constexpr int portraitOffset47(int scroll,int range){
    if(scroll<=0 || range<=0)return 0;
    if(scroll>=range)return portraitTravel47;
    return (scroll*portraitTravel47+range/2)/range;
}
// Translate only the portrait. The fixed title and version stay clear.
template<class Dot>
void portrait47(const char* text,uint64_t elapsed,int scroll,Dot dot){
    scroll=portraitOffset47(scroll,portraitTravel47);
    ascii47(text,elapsed,[&](int x,int y,int level){
        int screenY=84+y-scroll;
        if(screenY>=84 && screenY<720)dot(x,screenY,level);
    },scroll/6,(scroll+636+5)/6);
}
}
