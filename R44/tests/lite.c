// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include "../bridge/history.h"
int main(void){
    Batch b={.h1=54,.tag=REC_TAG,.boot=1,.count=1};
    for(unsigned i=1;i<=8192;i++){
        b.last=i;
        b.rows[0]=(Row){.seq=i,.kind=i==64?EV_FAIL:EV_OK,.mode=i<32?104:166};
        assert(ingest(&b));
    }
    assert(hist.n==32 && hist.mode==166 && hist.head==8192);
    assert(hist.failed==1 && hist.fault.seq==64 && hist.w[FIRST].at==64);
    assert(hist.w[FIRST].rows[31].seq==64 && hist.w[FIRST].n==48);
    assert(ingest(&b) && hist.failed==1);
    b.last=10; assert(!ingest(&b));
    b.boot=2;b.rows[0]=(Row){.seq=1,.kind=EV_OK,.mode=104};b.last=1;
    assert(ingest(&b) && hist.mode==104 && !hist.failed && !hist.fault.seq);
    puts("PASS Lite history wrap, sticky fault, replay, stale IPC and boot reset");
}
