// SPDX-License-Identifier: GPL-2.0-only
// Replay alternating access after native host timing has changed.
#define TEST_WAKE
#include "repeat.c"
#include "build/pretransfer.inc"
int main(void){
    boot104();up(1);idle166_park(&sd_storage);sdr();
    for(unsigned i=0;i<10000;i++){
        bool write=(i%3)==1;
        ticks+=i%2?80000:21000;
        if(!write)assert(v2_before_read());
        assert(_sdmmc_storage_readwrite_ex(&sd_storage,NULL,0,8,NULL,write));
        assert(!deep.lower && !v2.armed && sd_storage.csd.busspeed==166);
        idle166_park(&sd_storage);
    }
    assert(tuning==1 && cycles==1 && probes==5 && lower==0 && deep.checked==10000);
    puts("PASS R8: 10000 mixed transfer guards with one host restoration, zero protocol transitions after ON");
}
