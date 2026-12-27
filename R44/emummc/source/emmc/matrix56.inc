// SPDX-License-Identifier: GPL-2.0-or-later
// One axis per pin field. No changes to the parent PLL, DAT, CMD or voltage.
static u32 pin56(unsigned j,u32 orig){
    static const u32 strength[]={PINMUX_DRIVE_2X,PINMUX_DRIVE_3X,PINMUX_DRIVE_4X,PINMUX_DRIVE_1X};
    unsigned n=j<8?j:15-j;
    return ((orig&~PINMUX_DRIVE_MASK)|strength[n/2])^((n&1)?PINMUX_PULL_DOWN:0);
}
static u32 trim56(unsigned plan,unsigned leg){
    return plan==1?4:plan==2?6:plan==4?7:leg?6:4;
}
// The intersection must contain a bounded interior window with two guarded edges.
static unsigned pick56(const u32 *m,unsigned slow,unsigned *tap,unsigned *left){
    unsigned best=0;
    for(unsigned i=0;i<128;){
        if(!(m[i/32]&(1u<<(i&31)))){i++;continue;}
        unsigned lo=i;
        while(i<128 && (m[i/32]&(1u<<(i&31))))i++;
        unsigned width=i-lo;
        if(lo<=24 || i>103 || width<8 || width>20 || width<=best)continue;
        unsigned mid=slow?40:(lo<60?41:83);
        if(lo+3>mid || mid+3>=i)continue;
        *tap=mid;*left=lo;best=width;
    }
    return best;
}
