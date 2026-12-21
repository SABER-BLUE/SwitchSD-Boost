// SPDX-License-Identifier: GPL-2.0-or-later
// Only in an explicit diagnostic, on newly recovered SDR104. The caller
// treats every failure as "state unknown" and power-cycles even on CHECK.
static int drive54_reply(const u8 *b,u32 type,u32 system){
    const u32 *p=suite.drive54;
    return (((u32)b[0]<<8)|b[1])<=800 && (b[9]&BIT(type)) &&
        b[15]==(p[10]|type) && b[16]==((system<<4)|UHS_SDR104_BUS_SPEED);
}
static int drive54_select(sdmmc_storage_t *s,u8 *b){
    if(!deep.trace.active || !suite.direct || !suite.window53)return 1;
    sdmmc_t *h=s->sdmmc;
    u32 *p=suite.drive54;
    suite.reason=15;
    p[1]=1;
    if(suite.count!=LEG51 || suite.second!=1 || !suite.mid_hash ||
       !deep.fast || !s->initialized || !s->is_low_voltage || s->csd.busspeed!=104 ||
       !h->t210b01 || h->id!=SDMMC_1 || (h->regs->hostctl2&0x7f)!=11 ||
       p[0]<1 || p[0]>4)return 0;
    p[2]=b[9]&15;p[3]=1|((h->regs->capareg_1>>3)&14);
    p[10]=b[15]&0xf0;
    const int phy=suite.job59 && (suite.cfg62>>17)>=2;
    if(!drive54_reply(b,0,phy?0:UHS_DDR200_BUS_SPEED))return 0;
    const u32 common=p[2]&p[3];
    const u32 type=p[0]==1?((common&2)?1:(common&4)?2:0):p[0]==2?2:0;
    if(!(common&BIT(type)))return 0;
    p[4]=type;
    if(type){
        p[1]=2;
        if(!_sd_storage_switch(s,b,SD_SWITCH_CHECK,2,type))return 0;
        if(phy && (!drive54_reply(b,type,0) ||
            !_sd_storage_switch(s,b,SD_SWITCH_CHECK,2,type)))return 0;
        p[5]=b[15]&15;
        if(!drive54_reply(b,type,0))return 0;
        p[1]=3;
        if(!_sd_storage_switch(s,b,SD_SWITCH_SET,2,type))return 0;
        p[6]=b[15]&15;
        if(!drive54_reply(b,type,0))return 0;
        p[1]=4;
        h->regs->hostctl2=(h->regs->hostctl2&~0x30u)|(type<<4);
        if(phy)(void)h->regs->clkcon;
        p[9]=(h->regs->hostctl2>>4)&3;
        if(p[9]!=type || (h->regs->hostctl2&0x7f)!=(11u|(type<<4)))return 0;
        p[1]=5;
        if(!_sd_storage_switch(s,b,SD_SWITCH_CHECK,SD_SWITCH_GRP_CMDSYS,UHS_DDR200_BUS_SPEED))return 0;
    }
    if(phy && !type && !_sd_storage_switch(s,b,SD_SWITCH_CHECK,SD_SWITCH_GRP_CMDSYS,UHS_DDR200_BUS_SPEED))return 0;
    p[7]=b[15]&15;
    if(!drive54_reply(b,type,UHS_DDR200_BUS_SPEED))return 0;
    p[1]=6;
    return 1;
}
static int drive54_confirm(const u8 *b){
    if(!deep.trace.active || !suite.direct || !suite.window53)return 1;
    u32 *p=suite.drive54;
    p[8]=b[15]&15;
    if(p[1]!=6 || !drive54_reply(b,p[4],UHS_DDR200_BUS_SPEED))return 0;
    p[1]=7;
    suite.reason=11;
    return 1;
}
