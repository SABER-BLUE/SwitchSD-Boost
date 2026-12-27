// SPDX-License-Identifier: GPL-2.0-only
#include "libtesla/include/edge_swipe.hpp"
#include <cassert>
#include <cstdio>
using namespace switchsd;
struct Sample {
    uint64_t sampling_number;
    int count;
    struct { unsigned x, finger_id; } touches[1];
};
int main() {
    EdgeSwipe sw;
    uint64_t seq=0, ms=0;
    auto input = [&](unsigned x, int count=1, unsigned delay=20, unsigned id=0, bool visible=false) {
        Sample f{++seq,count,{{x,id}}};
        ms+=delay;
        return sw.poll(&f,1,ms*1000000,visible);
    };
    assert(!input(2) && !input(180)); // already held at launch
    assert(!input(0,0));
    assert(!input(17) && !input(2) && !input(150) && !input(0,0));
    assert(!input(16) && !input(100) && input(101,1,130));
    assert(!input(250) && !sw.allowTouch());
    sw.transition();
    assert(!input(230,1,20,0,true) && !sw.allowTouch());
    assert(!sw.poll<Sample>(nullptr,0,0,true) && !sw.allowTouch());
    assert(!input(0,0,20,0,true) && sw.allowTouch());
    assert(!input(5,1,20,0,true) && !input(140,1,20,0,true));
    sw.hidden();
    assert(!input(5) && !input(160) && !input(0,0));
    assert(!input(0) && !input(150,1,151) && !input(0,0));
    assert(!input(2) && !input(24,2) && !input(200) && !input(0,0));
    assert(!input(3) && !input(120,1,20,2) && !input(0,0));
    sw.settings=SwipeSettings::parse("false","","");
    assert(!input(1) && !input(200) && !input(0,0));
    sw.settings=SwipeSettings::parse("true","true","10");
    assert(!input(1) && !input(200) && !input(0,0));
    assert(!input(1254) && !input(1170) && input(1169) && !input(0,0));
    sw.settings=SwipeSettings::parse("","","20");
    assert(!input(36) && !input(120) && input(121) && !input(0,0));
    assert(SwipeSettings::parse("","","999999999999").offset==640);
    assert(SwipeSettings::parse("","","-3").offset==0);
    sw.settings={};
    for (int n=0;n<1000;++n) {
        Sample batch[]={{seq+3,0,{}},{seq+2,1,{{150,1}}},{seq+1,1,{{5,1}}},{seq,0,{}}};
        seq+=3;
        assert(sw.poll(batch,4,ms*1000000,false)); // fast swipe between polls
        assert(!sw.poll(batch,4,ms*1000000,false)); // stale history
        sw.transition();
        assert(!input(0,0,20,0,true) && sw.allowTouch());
        sw.hidden();
        assert(!sw.poll(batch+3,0,ms*1000000,false));
    }
    seq=0;
    assert(!input(0,0) && !input(2) && input(120)); // HID serial reset
    sw.transition();
    assert(!input(1) && !input(300) && !input(0,0));
    assert(!input(1) && input(120));
    puts("PASS edge, timing, settings, contact isolation, HID batches, reset, 1000 reopen cycles");
}
