// SPDX-License-Identifier: GPL-2.0-only
#define TEST_WAKE
#include "repeat.c"
#include "build/pretransfer.inc"
static void start_ddr(void){
    init_fault=resume_fault=0;status_ok=1;status_checks=tuning=0;
    sd_storage.raw_cid[0]=42;sd_storage.sec_cnt=123456;
    boot104();up(1);status(166,0);idle166_park(&sd_storage);
    assert(deep.parked && (r.hostctl2&15)==12 && probes==5);
}
static int access_guard(int write){
    if(!write && !step())return 0;
    return _sdmmc_storage_readwrite_ex(&sd_storage,NULL,0,1,NULL,write);
}
static void assert_resident_session(void){
    assert(!v2.armed && !deep.lower && !deep.parked && can_request());
    assert(sd_storage.csd.busspeed==166 && last_speed==166 && v2.state==4);
    assert(last_op==166 && last_id==1 && deep.phase166==PH_DDR166);
    assert(cycles==1 && !lower && probes==5 && deep.compare_ok==4);
    status(166,0);
    idle166_park(&sd_storage);
    assert(deep.parked && sd_storage.csd.busspeed==166 && (r.hostctl2&15)==12);
}
int main(void){
    for(int write=0;write<=1;write++){
        start_ddr();
        for(unsigned i=0;i<1000;i++){
            assert(access_guard(!write) && tuning==(int)i);
            assert_resident_session();
            ticks+=60000000;
            v2_open_begin();sdr();v2_open_end(true);
            assert(access_guard(write));
            assert(deep.resume_seen==i+1 && deep.resume_ok==i+1);
            assert(tuning==(int)i+1 && status_checks==2*(int)(i+1));
            assert_resident_session();
            // No scheduled change after 5s, 15s, nor on a replayed OFF.
            ticks+=20000000;req(1,0);
            assert(access_guard(0) && tuning==(int)i+1);assert_resident_session();
        }
        req(2,0);assert(step() && lower==1);status(104,0);
        sdr();assert(step() && !v2.armed && cycles==1);status(104,0);
        up(3);status(166,0);
        fprintf(stderr,"PASS 1000 %s-first host resets, no card re-init, promotion, or DMA probes, explicit OFF/ON\n",write?"write":"read");
    }
    boot104();sdr();assert(step() && !cycles && !lower);status(104,0);
    req(1,1);assert(step() && v2.armed);finish_read();v2_open_begin();v2_open_end(true);
    assert(step() && !cycles && !v2.armed);status(104,14);
    start_ddr();req(2,0);sdr();assert(step() && !tuning && lower==1);status(104,0);
    for(int i=1;i<=4;i++){
        start_ddr();req(2,0);init_fault=i;
        assert(!step() && v2.blocked && !step());
    }
    for(int w=0;w<2;w++){
        start_ddr();sdr();assert(access_guard(w));
        if(w)deep.write_errors++;else deep.read_errors++;
        (void)fault166();status(166,16301+w);assert(!can_request());
        idle166_park(&sd_storage);req(2,0);assert(step());status(104,16301+w);
        req(3,1);assert(!deep.lower);
        for(int i=1;i<=5;i++){
            start_ddr();sdr();resume_fault=i;status_ok=i!=1;
            assert(!access_guard(w) && !access_guard(w));
            assert(deep.first_fault166==(unsigned)(16310+(i==5?4:i)));
            assert(!lower && cycles==1 && !deep.lower && !v2.armed && !can_request());
        }
        start_ddr();sdr();present=0;assert(!access_guard(w));
        start_ddr();sdr();r.prnsts|=SDHCI_DATA_INHIBIT;assert(!access_guard(w));
        start_ddr();sdr();r.venclkctl=14u<<24;assert(!access_guard(w));
        start_ddr();sdr();powered=0;assert(!access_guard(w));
        start_ddr();sdr();r.pwrcon=0;assert(!access_guard(w));
        start_ddr();sdr();sd_storage.rca=0;assert(!access_guard(w));sd_storage.rca=1;
        start_ddr();sdr();sd_storage.is_low_voltage=0;assert(!access_guard(w));sd_storage.is_low_voltage=1;
        start_ddr();sdr();mmio[1]=0;assert(!access_guard(w));
    }
    fprintf(stderr,"PASS cold boot, stale request, interrupted ON, CMD13, clock, window, tap, power, busy, removal, CID, capacity and sticky faults\n");
}
