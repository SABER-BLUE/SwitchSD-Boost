// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
namespace ui45 {
// Each cell contains exactly one printable ASCII glyph. The last row and
// column use lower intensity to separate adjacent 3x5 glyphs.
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
template<class Dot>
void ascii47(const char* text,uint64_t ms,Dot dot){
    int beam=int(ms%4800)*768/4800-24;
    for(int row=0;row<144;row++){
        int d=5*row+2-beam;
        if(d<0)d=-d;
        int glow=d<24?(24-d)/8:0;
        for(int col=0;col<149;col++){
            auto &g=alphabet47[index47.map[uint8_t(text[row*150+col])]];
            if(!g.green)continue;
            int level=g.green+glow+1;
            // Feather the text contrast instead of drawing rectangular masks.
            if(row>=25 && row<130){
                int offset=(row*5+2-125)%70-35;
                int weight=35-(offset<0?-offset:offset);
                int side=col<74?62-col:col-87;
                if(side>0)level-=(weight*(side>30?30:side)*level+1300)/2700;
            }
            for(int dy=0;dy<5;dy++){
                int intensity=level-(dy&1);
                int bits=g.rows[dy];
                for(int dx=0;dx<3;dx++)if(bits&(4>>dx))
                    dot(col*3+dx,row*5+dy,(dx==2 || dy==4)?(intensity+1)/2:intensity);
            }
        }
    }
}
}
