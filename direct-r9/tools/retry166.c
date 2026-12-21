// SPDX-License-Identifier: GPL-2.0-only
// The real driver's guard and retry loop, with simulated MMIO and no actual data I/O.
#define TEST_WAKE
#include "repeat.c"
#ifndef MIN
#define MIN(a,b) ((a)<(b)?(a):(b))
#endif
static int transfers, delays;
static void msleep(unsigned ms){
    assert(ms==50);
    ticks+=ms*1000;
    delays++;
    if(wake_dat==3)r.prnsts=SDHCI_DATA_0_LVL_MASK;
}
#include "build/retry.inc"
static void parked(void){
    transfers=delays=resume_fault=init_fault=status_checks=tuning=0;
    status_ok=1;boot104();up(1);idle166_park(&sd_storage);
    assert(deep.parked && !deep.lower && cycles==1 && !lower);
}
static int access_one(int write){
    unsigned char payload[512]={0};
    if(!write && !v2_before_read())return 0;
    return _sdmmc_storage_readwrite(&sd_storage,0,1,payload,write);
}
int main(void){
    for(int w=0;w<=1;w++){
        for(int k=0;k<3;k++){
            parked();
            if(k==0){r.prnsts=0;wake_dat=3;} // DAT0 rises on the next poll
            if(k==1)r.clkcon|=4;              // host left card clock enabled
            if(k==2)mmio[0]=LAB_SRC;          // host already restored the DDR clock
            int ok=access_one(w);
            printf("%s case %d %s transfers=%d retry_delays=%d fault=%u\n",
                w?"write":"read",k,ok?"OK":"FAILED",transfers,delays,deep.first_fault166);
#ifdef R7_REFERENCE
            assert(!ok && !transfers && delays==5 && deep.first_fault166);
#else
            assert(ok && transfers==1 && !delays && !fault166());
            assert(!deep.parked && !deep.lower && !lower && cycles==1 && probes==5);
#endif
        }
#ifndef R7_REFERENCE
        parked();r.prnsts=0;
        assert(!access_one(w)&&!transfers && !lower && delays==5 && fault166());
        parked();r.prnsts=0;wake_dat=4;assert(!access_one(w) && !transfers && !lower);
        parked();r.clkcon|=4;status_ok=0;
        assert(!access_one(w) && !transfers && deep.parked && !lower && status_checks==5);
        parked();mmio[0]=LAB_SRC;status_ok=0;
        assert(!access_one(w) && !transfers && deep.parked && !lower);
        parked();mmio[0]=LAB_SRC;r.venclkctl^=1u<<16;
        assert(!access_one(w)&&!transfers && !lower);
        parked();r.venclkctl^=1u<<16;
        assert(!access_one(w)&&!transfers && !lower && fault166());
        parked();r.hostctl2=7;assert(!access_one(w)&&!transfers && !lower);
        parked();present=0;assert(!access_one(w)&&!transfers && !lower);
        parked();sdr();r.prnsts=0;wake_dat=3;
        assert(access_one(w)&&tuning==1&&!fault166()&&transfers==1&&!lower);
#endif
    }
    return 0;
}
