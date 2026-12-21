// SPDX-License-Identifier: GPL-2.0-only
#define EMUMMC_CONTROL
#define EMUMMC_DDR_PANEL
typedef unsigned UINT;
#define boost_read_chunk(s,o,u) 0
#include <stdlib.h>
#define main v3_unused
#ifndef TEST_WAKE
#define boost_prepare_lower(s) (present && powered)
#define wake166_sdr_boundary(s) (present && powered)
#define nx_sd_initialize(c) nx_sd_init_retry(c)
#endif
#include "tools/test_idle166.c"
#undef main

static char page[513];
static void req(unsigned id,unsigned op){
    char cfg[512];snprintf(cfg,512,"S166-v1:%u%08x%08x",op,id,~id);
    memset(cfg+25,' ',486);cfg[511]='\n';
    boost_io(cfg,512,10,1,1,0,1);
}
static void status(unsigned expect,unsigned expected_error){
    panel_read(page);
    unsigned seq,id,mode,busy,error;
    assert(sscanf(page,"S166/1 %u %u %u %u %u",&seq,&id,&mode,&busy,&error)==5);
    assert(fwrite(page,1,512,stdout)==512);
    if(mode!=expect || error!=expected_error || busy)fprintf(stderr,"bad: %.96s\n",page);
    assert(!busy && mode==expect && error==expected_error);
}
int direct_check(void){
    opened();
    snprintf(files[0],512,"S166-v1:1ffffffff00000000");
    memset(files[0]+25,' ',486);files[0][511]='\n';
    static const char header[] =
#include "panel_marker.inc"
    ;
    memset(files[1],' ',511);memcpy(files[1],header,sizeof(header)-1);files[1][511]='\n';
    deep_register(true);
    assert(config_sector==10 && panel_sector==60 && deep.cap==104 && last_id==~0u && !last_op);
    req(~0u,1);assert(!deep.lower);
    memcpy(page,files[1],512);deep_report(page,512,60,1);assert(!memcmp(page,"S166/1 ",7));
    finish_read();assert(step()&&!cycles);
    status(104,0);
    for(unsigned n=1;n<=40;n+=2){
        probes=0;req(n,1);assert(deep.lower==3 && v2_before_read() && v2.armed);
        finish_read();int res=step();if(!res||v2.state!=4){fprintf(stderr,"n=%u state=%d res=%d mask=%u probe=%d err=%d good=%d compare=%d tries=%d\n",n,v2.state,res,v3.mask,deep.probe,deep.compare_err,v3.good,deep.compare_ok,v2.tries);return 1;}
        status(166,0);req(n,0);assert(!deep.lower);
        req(n+1,0);assert(deep.lower==1 && step());
        status(104,0);
    }
    probes=0;scenario=2;req(41,1);assert(step());finish_read();assert(step());status(104,25);
    req(42,2);assert(last_id==41 && !deep.lower);
    req(1,1);assert(!deep.lower && last_id==41);
    req(42,1);ticks+=16000000;assert(step());status(104,14);
    for(int k=0;k<6;k++){
        unsigned test[]={5,6,10,11,9,8},error[]={21,42,43,41,22,24};
        opened();deep.cap=104;deep.minimum=8;scenario=test[k];
        req(43+k,1);assert(step());finish_read();assert(step());status(104,error[k]);
    }
    fprintf(stderr,"PASS boot stale ON ignored, marker, wrap, 20x on/off, replay, invalid, timeout, probe, verification, 200 refused\n");
    return 0;
}

#ifndef REPEAT_TEST
int main(void){return direct_check();}
#endif
