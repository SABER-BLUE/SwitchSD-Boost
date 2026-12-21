// SPDX-License-Identifier: GPL-2.0-or-later
// Scope: explicit SD52 diagnostic only, after SDR identity and data checks.
// Keep the supply and pad calibration unchanged. Never raise the active card limit.
static int power52_reply(const u8 *b,u32 system){
    return (((u32)b[0]<<8)|b[1])<=800 && (b[7]&2) && b[15]==0x10 &&
           (b[16]&15)==UHS_SDR104_BUS_SPEED && (b[16]>>4)==system;
}
static int power52_select(sdmmc_storage_t *s,u8 *b){
    u32 *p=suite.power;
    if(!suite.direct || !deep.trace.active || !p[0])return 1;
    suite.reason=13;
    p[1]=1;p[2]=b[15]>>4;p[3]=b[7]&15;
    if(suite.count!=LEG51 || !deep.fast || !s->initialized || !s->is_low_voltage ||
       s->csd.busspeed!=104 || !(p[3]&2) || (b[15]&15) ||
       (b[16]>>4)!=UHS_DDR200_BUS_SPEED || (b[16]&15)!=UHS_SDR104_BUS_SPEED ||
       (((u32)b[0]<<8)|b[1])>800 || (p[2]!=3 && p[2]!=1))return 0;
    if(p[2]==3){
        p[1]=2;
        if(!_sd_storage_switch(s,b,SD_SWITCH_CHECK,3,1))return 0;
        p[4]=b[15]>>4;
        if(!power52_reply(b,0))return 0;
        p[1]=3;
        if(!_sd_storage_switch(s,b,SD_SWITCH_SET,3,1))return 0;
        p[5]=b[15]>>4;
        if(!power52_reply(b,0))return 0;
        p[1]=4;
        if(!_sd_storage_switch(s,b,SD_SWITCH_CHECK,SD_SWITCH_GRP_CMDSYS,UHS_DDR200_BUS_SPEED))return 0;
    }
    p[6]=b[15]>>4;
    if(!power52_reply(b,UHS_DDR200_BUS_SPEED))return 0;
    p[1]=5;
    return 1;
}
static int power52_confirm(const u8 *b){
    if(!suite.direct || !deep.trace.active || !suite.power[0])return 1;
    suite.power[7]=b[15]>>4;
    if(suite.power[1]!=5 || !power52_reply(b,UHS_DDR200_BUS_SPEED))return 0;
    suite.power[1]=6;
    suite.reason=11;
    return 1;
}
