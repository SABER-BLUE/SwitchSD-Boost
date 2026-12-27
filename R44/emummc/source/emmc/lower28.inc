// SPDX-License-Identifier: GPL-2.0-or-later
// Caller owns I/O, has restored active DDR and checked CMD13. Nonzero
// means state unknown: force normal power cycle before returning to FS.
static bool reply28(const u8 *b){
    return (((u32)b[0]<<8)|b[1])<=800 && (b[9]&1) && !(b[15]&15) &&
           b[16]==UHS_SDR104_BUS_SPEED;
}
// Keep the response alongside its exact CMD6 argument. A failed CHECK
// never authorizes SET. Do not log between a successful SET and host clock setup.
static void log33(unsigned phase,u32 *d,const u8 *b){
    unsigned tag=0x33000000u|(phase<<20);
    unsigned fail=d[0]?d[0]:(((u32)b[0]<<8)|b[1])>800?4:!(b[9]&1)?5:
        (b[15]&15)?6:b[16]!=UHS_SDR104_BUS_SPEED?7:0;
    rec_push(EV_INIT,tag|(fail<<8)|b[16]);
    rec_push(EV_INIT,tag|0x10000u|(d[1]>>16));
    rec_push(EV_INIT,tag|0x20000u|(d[1]&65535));
    rec_push(EV_INIT,tag|0x30000u|((u32)b[0]<<8)|b[1]);
    rec_push(EV_INIT,tag|0x40000u|((u32)b[9]<<8)|b[15]);
    rec_push(EV_INIT,tag|0x50000u|((u32)b[10]<<8)|b[11]);
}
int wake166_lower28(sdmmc_storage_t *s,void *base,void *verify){
    static u8 b[64] __attribute__((aligned(64)));
    sdmmc_t *h=s->sdmmc;
    if(!s->initialized || !s->rca || !s->is_low_voltage || s->csd.busspeed!=166 ||
       deep.drive || deep.fast || !idle166_profile(h) || h->regs->errintsts)return 1;
    START30(lower31);
    if(!v4_probe(s,base) || !idle166_profile(h) || h->regs->errintsts)return 2;
    END30(lower31,52);
    u32 d[2]={0};
    u32 select=0x00ffff0fu; // standard command system, retain access mode
    memset(b,0xff,sizeof(b));
    int ok=cmd6_raw33(s,b,select,d);
    if(!ok || !reply28(b)){
        log33(1,d,b);
        // Only a clean CHECK reporting retained vendor or unselected group
        // can try the explicit SDR104 pair. No retry after transport/R1 errors.
        // R34: EF itself never approves SET. Limit the extra read-only
        // query to the observed ready/TRAN vendor + default support.
        bool ef34=b[16]==0xef && d[1]==0x900 && (b[10]&0x40);
        if(!ok || d[0] || h->regs->errintsts || !idle166_profile(h) ||
           (((u32)b[0]<<8)|b[1])>800 || !(b[9]&1) || (b[15]&15) ||
           !(b[11]&1) || (!ef34 && b[16]!=0xe3 && b[16]!=0xf3))return 3;
#ifdef SDREC
        u8 first37=b[15];
        bool pair35=ef34 && signature35(b,100,0xef);
        rec_push(EV_INIT,0x37100000u|((u32)b[17]<<8)|b[16]);
#endif
        select=0x00ffff03u;
        memset(b,0xff,sizeof(b));
        ok=cmd6_raw33(s,b,select,d);
        log33(2,d,b);
#ifdef SDREC
        rec_push(EV_INIT,0x37110000u|((u32)b[17]<<8)|b[16]);
        rec_push(EV_INIT,0x371a0000u|((u32)first37<<8)|b[15]);
        if(ok && !d[0] && d[1]==0x900 && pair37(pair35,first37,b) &&
           !h->regs->errintsts && idle166_profile(h))
            return warm35(s,base,verify);
#endif
        if(!ok || d[0] || !reply28(b) || (ef34 && (d[1]!=0x900 || !(b[11]&1))))return 3;
    }
    if(h->regs->errintsts || !idle166_profile(h))return 3;
    END30(lower31,53);
    u8 current=b[15];
    memset(b,0xff,sizeof(b));
    if(!cmd6_raw33(s,b,select|0x80000000u,d) ||
       !reply28(b) || b[15]!=current){log33(3,d,b);return 4;}
    if(!sdmmc_setup_clock(h,SDHCI_TIMING_UHS_SDR104))return 5;
    END30(lower31,54);
    if(!sdmmc_tuning_execute(h,SDHCI_TIMING_UHS_SDR104,MMC_SEND_TUNING_BLOCK) ||
       !(h->regs->hostctl2 & SDHCI_CTRL_TUNED_CLK) || !wake166_sdr_profile(h))return 6;
    END30(lower31,55);
    if(!_sdmmc_storage_check_status(s))return 7;
    memset(b,0xff,sizeof(b));
    if(!cmd6_raw33(s,b,0xffffffu,d) || !reply28(b) || b[15]!=current){
        log33(4,d,b);return 8;
    }
    END30(lower31,56);
    s->csd.busspeed=104;
    for(unsigned k=0;k<8192;k++)((u8*)verify)[k]=(u8)~((u8*)base)[k];
    if(!v4_probe(s,verify) || memcmp(base,verify,8192))return 9;
    END30(lower31,57);
    if(!wake166_sdr_profile(h) || h->regs->errintsts || !_sdmmc_storage_check_status(s))return 10;
    END30(lower31,58);
    sdmmc_card_clock_powersave(h,SDMMC_POWER_SAVE_ENABLE);
    return 0;
}
