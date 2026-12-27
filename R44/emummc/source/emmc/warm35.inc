// SPDX-License-Identifier: GPL-2.0-or-later
// Only on explicit R44 opt-in and an exact pair of valid mode-0 responses.
static bool signature35(const u8 *b,unsigned ma,unsigned sel){
    return !b[0] && b[1]==ma && b[9]==15 && b[10]==0xc0 && b[11]==1 &&
        (b[13]&8) && (!b[15] || (b[15]==0x30 && (b[7]&SD_MAX_CURRENT_800))) &&
        b[16]==sel && !b[17];
}
static bool pair37(bool first,u8 prev,const u8 *b){
    return first && prev==b[15] && signature35(b,250,0xe3);
}
// ACMD41 bit 24 controls a signaling change, not a voltmeter.
// Only reachable after a known 1.8 V session, CMD0 and a successful CMD8.
static unsigned guard36(sdmmc_t *h,u32 ocr){
    if(!(ocr&MMC_CARD_BUSY))return 1;
    if(!(ocr&SD_OCR_CCS))return 2;
    if(!(ocr&SD_OCR_VDD_32_33))return 3;
    if((h->regs->pwrcon&15)!=(SDHCI_POWER_ON|SDHCI_POWER_180))return 4;
    if((h->regs->hostctl2&15)!=SDHCI_CTRL_VDD_180)return 5;
    if(!h->divisor || h->divisor>400 || sdmmc_get_bus_width(h)!=SDMMC_BUS_WIDTH_1)return 6;
    if(h->regs->errintsts)return 7;
    if(!(ocr&SD_ROCR_S18A) && (ocr>>16)!=0xc0ff)return 8;
    return 0;
}
static unsigned sdr35(sdmmc_storage_t *s,u8 *buf){
    sdmmc_t *h=s->sdmmc;
    // Require the same current-limit capability used in the cold SDR104 path.
    rec_push(EV_INIT,0x37170000u|((u32)buf[7]<<8)|buf[13]);
    if(!(buf[7]&SD_MAX_CURRENT_800))return 1;
    if(!_sd_storage_switch(s,buf,SD_SWITCH_SET,3,SD_SET_CURRENT_LIMIT_800))return 2;
    if(buf[15]!=(SD_SET_CURRENT_LIMIT_800<<4) || buf[16])return 3;
    for(unsigned mode=0;mode<=1;mode++){
        if(!_sd_storage_switch(s,buf,mode,0,UHS_SDR104_BUS_SPEED))return 4+2*mode;
        if(buf[15]!=(SD_SET_CURRENT_LIMIT_800<<4) || buf[16]!=3 ||
           (((u32)buf[0]<<8)|buf[1])>800)return 5+2*mode;
    }
    if(!sdmmc_setup_clock(h,SDHCI_TIMING_UHS_SDR104))return 8;
    if(!sdmmc_tuning_execute(h,SDHCI_TIMING_UHS_SDR104,MMC_SEND_TUNING_BLOCK))return 9;
    if(!_sdmmc_storage_check_status(s))return 10;
    s->csd.busspeed=104;
    return 0;
}
static bool __attribute__((noinline)) report35(u32 *prev,unsigned k,bool ok){
    u32 now=get_tmr_us(),dt=now-*prev;
    rec_push(EV_INIT,0x37000000u|(k<<16)|(!ok<<15)|(dt>32767?32767:dt));
    *prev=now;
    return ok;
}
// A failed stage never returns to normal I/O. v2 forces the cold path.
static int __attribute__((noinline,optimize("Os"))) warm35(sdmmc_storage_t *s,void *base,void *verify){
    sdmmc_t *h=s->sdmmc;
    u32 t=get_tmr_us(),tmp=0,ocr=0;
    u32 id[4];
    static u8 buf[64] __attribute__((aligned(64)));
#define STEP35(k,expr) do { if(!report35(&t,k,(expr) && !h->regs->errintsts))return 3; } while(0)
    STEP35(1,s->has_sector_access && h->id==SDMMC_1 &&
        (h->regs->pwrcon&15)==(SDHCI_POWER_ON|SDHCI_POWER_180) &&
        wake166_query(s,get_tmr_us()+20000)==1 && deep.r1_166==0x900 &&
        idle166_profile(h) && (h->regs->prnsts&SDHCI_DATA_0_LVL_MASK));
    STEP35(2,_sdmmc_storage_go_idle_state(s));
    s->rca=0;
    usleep(10);
    sdmmc_set_bus_width(h,SDMMC_BUS_WIDTH_1);
    STEP35(3,sdmmc_id35(h) && h->divisor && h->divisor<=400 &&
        (h->regs->hostctl2&SDHCI_CTRL_VDD_180) && (h->regs->pwrcon&15)==(SDHCI_POWER_ON|SDHCI_POWER_180));
    usleep(250);
    STEP35(4,!_sd_storage_send_if_cond(s));
    // Same signaling voltage. Do not repeat CMD11. Bound the ACMD41 polling loop.
    unsigned polls36=0;
    while(polls36<32 && (u32)get_tmr_us()-t<20000){
        polls36++;
        if(!_sd_storage_get_op_cond_once(s,&ocr,0,1)){ocr=0;break;}
        if(ocr&MMC_CARD_BUSY)break;
        usleep(500);
    }
    rec_push(EV_INIT,0x37120000u|(ocr>>16));
    rec_push(EV_INIT,0x37130000u|(ocr&65535));
    unsigned why36=guard36(h,ocr);
    rec_push(EV_INIT,0x37140000u|(polls36<<8)|why36);
    rec_push(EV_INIT,0x37150000u|((h->regs->pwrcon&255u)<<8)|(h->regs->hostctl2&255u));
    STEP35(5,!why36);
    STEP35(6,_sdmmc_storage_get_cid(s,id) && !memcmp(id,s->raw_cid,16));
    STEP35(7,_sd_storage_get_rca_limit(s,0) && s->rca &&
        _sdmmc_storage_get_csd(s,id) && !memcmp(id,s->raw_csd,16));
    STEP35(8,sdmmc_setup_clock(h,SDHCI_TIMING_UHS_SDR12) &&
        _sdmmc_storage_select_card(s) && _sdmmc_storage_set_blocklen(s,512));
    STEP35(9,_sd_storage_execute_app_cmd_type1(s,&tmp,SD_APP_SET_CLR_CARD_DETECT,0,0,R1_STATE_TRAN) &&
        _sd_storage_execute_app_cmd_type1(s,&tmp,SD_APP_SET_BUS_WIDTH,SD_BUS_WIDTH_4,0,R1_STATE_TRAN));
    sdmmc_set_bus_width(h,SDMMC_BUS_WIDTH_4);
    bool reset36=_sd_storage_switch_get(s,buf);
    if(reset36)rec_push(EV_INIT,0x37160000u|((u32)buf[15]<<8)|buf[16]);
    STEP35(10,reset36 && !buf[16] && (buf[13]&8) && !(buf[15]&15));
    unsigned tuneError36=sdr35(s,buf);
    rec_push(EV_INIT,0x37190000u|tuneError36);
    rec_push(EV_INIT,0x37180000u|((u32)buf[15]<<8)|buf[16]);
    STEP35(11,!tuneError36 &&
        s->csd.busspeed==104 && wake166_sdr_profile(h) && (h->regs->hostctl2&SDHCI_CTRL_TUNED_CLK));
    STEP35(12,_sd_storage_switch_get(s,buf) && buf[16]==3 && buf[15]==(SD_SET_CURRENT_LIMIT_800<<4));
    for(unsigned i=0;i<8192;i++)((u8*)verify)[i]=(u8)~((u8*)base)[i];
    STEP35(13,v4_probe(s,verify) && !memcmp(base,verify,8192));
    STEP35(14,wake166_sdr_profile(h) && _sdmmc_storage_check_status(s));
    sdmmc_card_clock_powersave(h,SDMMC_POWER_SAVE_ENABLE);
    return 0;
#undef STEP35
}
