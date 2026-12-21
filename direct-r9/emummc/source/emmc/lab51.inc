// SPDX-License-Identifier: GPL-2.0-or-later
// SDMMC1 source monitor. Hekate BDK clock_get_dev_freq, 16 periods of 32768 Hz.
// This CAR counter is shared. Leave configured/busy hardware alone. Never alter PLLC4.
#ifndef LAB51_CNT
#define LAB51_CNT CLOCK(0x60)
#define LAB51_STS CLOCK(0x64)
#endif
// A read after enabling the counter is observational until the full window
// has elapsed. Never restart PTO to replace a failed measurement.
static int sample591(u32 *out,u32 start,u32 mode,u32 status){
    out[0]=(u32)get_tmr_us()-start;
    out[1]=LAB51_CNT;
    out[2]=status;
    if(out[1]==mode || out[1]==(mode|512u))return 1;
    suite.raw_ctrl58=out[1];suite.raw_status58=status;
    suite.pto_fault=3; // ownership lost, do not clear another user's counter
    return 0;
}
static u32 khz591(u32 status){
    return (u32)(((u64)(status&0xffffffu)*32768u)/16000u);
}
static int range591(u32 khz,unsigned slow){
    u32 expected=slow?332800:399360;
    return khz>=expected-expected/50 && khz<=expected+expected/50;
}
static u32 lab51_pto(unsigned slow)
{
    const u32 mode=(1u<<23)|(0x20u<<14)|(1u<<13)|15u;
    const u32 en=1u<<9, rst=1u<<10, busy=1u<<31;
    if(suite.pto_skip || suite.pto_fault) return 0;
    suite.raw_status58=0;
    if((suite.raw_ctrl58=LAB51_CNT) || ((suite.raw_status58=LAB51_STS)&busy)) {suite.pto_skip=1;return 0;}
    usleep(2);
    if((suite.raw_ctrl58=LAB51_CNT) || ((suite.raw_status58=LAB51_STS)&busy)) {suite.pto_skip=1;return 0;}
    u32 *t=suite.pto591[1];
    const u32 steps[]={mode,mode|rst,mode,mode|en};
    for(unsigned j=0;j<4;j++){
        LAB51_CNT=steps[j];
        u32 back=LAB51_CNT;
        suite.raw_ctrl58=back;
        if((back&~(en|rst))!=mode) {suite.pto_fault=3;return 0;}
        if(j!=3)usleep(2);
    }
    u32 origin=(u32)get_tmr_us();
    usleep(32);
    if(!sample591(t+3,origin,mode,LAB51_STS))return 0;
    usleep(608); // settle at least 640us after enable, then bound the busy wait

    u64 began=get_tmr_us();
    u32 status=LAB51_STS;
    while(status&busy){
        if(get_tmr_us()-began>=1200) {suite.pto_fault=1;break;}
        status=LAB51_STS;
    }
    if(!sample591(t+6,origin,mode,status))return 0;
    if(!suite.pto_fault){
        usleep(16);
        u32 second=LAB51_STS;
        if(!sample591(t+9,origin,mode,second))return 0;
        // Neither a later good sample nor a zero count can erase a bad result.
        if(second&busy)suite.pto_fault=3;
        else if(range591(khz591(status),slow) && !range591(khz591(second),slow)){
            status=second;
            if(!(second&0xffffffu))suite.pto_fault=3;
        }else if(!(status&0xffffffu) && (second&0xffffffu))suite.pto_fault=3;
        if(!range591(khz591(status),slow) || suite.pto_fault){
            usleep(64);
            if(!sample591(t+12,origin,mode,LAB51_STS))return 0;
            usleep(512);
            if(!sample591(t+15,origin,mode,LAB51_STS))return 0;
        }
    }
    u32 back=LAB51_CNT;
    suite.raw_status58=status;
    suite.raw_ctrl58=back;
    if(back!=mode && back!=(mode|en)){suite.pto_fault=3;return 0;}
    LAB51_CNT=0;
    if(LAB51_CNT)suite.pto_fault=2;
    usleep(2);
    if(suite.pto_fault) return 0;
    u32 count=status&0xffffff;
    if(!count){suite.pto_fault=3;return 0;}
    return khz591(status);
}

static int lab51_freq(u32 khz,unsigned slow) {
    if(suite.pto_fault)return 0;
    // Missing counter access remains explicitly unmeasured.
    if((!khz && suite.pto_skip) || range591(khz,slow))return 1;
    suite.bad_khz=khz;
    return 0;
}

// stage 1 = pre-CMD19, 2 = post-CMD19, 3 = before native tuning.
static int measure58(sdmmc_t *h,unsigned index,unsigned stage,unsigned slow,u32 target,u32 *khz){
    const u32 start=(u32)get_tmr_us();
    u32 *t=suite.pto591[1];
    if(!suite.pto_skip && !suite.pto_fault){
        memset(t,0,sizeof(suite.pto591[1]));
        t[0]=stage;t[1]=index;t[2]=slow?166:200;
    }
    *khz=lab51_pto(slow);
    int ok=lab51_freq(*khz,slow);
    if(ok && *khz)memcpy(suite.pto591[0],t,sizeof(suite.pto591[0]));
    u32 *v=suite.monitor58;
    if(!ok || (!v[0] && suite.pto_skip && suite.pto_skip!=5)){
        v[0]=stage;v[1]=index;v[2]=slow?166:200;v[3]=*khz;
        v[4]=target;v[5]=PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK);
        v[6]=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
        v[7]=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
        v[8]=suite.raw_ctrl58;v[9]=suite.raw_status58;
        v[10]=start-deep.trace.start;v[11]=(u32)get_tmr_us()-start;
        v[12]=((u32)h->regs->hostctl2<<16)|h->regs->clkcon;
        v[13]=h->regs->venclkctl;v[14]=h->regs->autocalsts;
        v[15]=((u32)h->regs->errintsts<<16)|h->regs->norintsts;
    }
    return ok;
}

// Autonomous tuning is strictly observational. Never use its selected tap for data.
static int lab51_native(sdmmc_t *h,unsigned slow) {
    u32 *a=suite.native[slow];
    u32 trim=slow?14:4;
    if((u32)get_tmr_us()-deep.trace.start>=2400000 || get_tmr_us()-deep.search_start>=1200000 || !_sdmmc_wait_cmd_data_inhibit(h,true) ||
       !v4_clock_ok(h,!deep.fast) || h->regs->errintsts)return 0;
    if(slow==deep.fast){
        if(!sdmmc_setup_clock(h,slow?SDHCI_TIMING_UHS_DDR166:SDHCI_TIMING_UHS_DDR200))return 0;
        deep.fast=!slow;
        usleep(100);
    }
    if(!v4_clock_ok(h,slow) || !_sdmmc_wait_cmd_data_inhibit(h,true) ||
       (h->regs->autocalcfg&0xa0007f7fu)!=0x20000606u || (h->regs->autocalsts&0x80000000u))return 0;
    h->regs->clkcon&=~SDHCI_CLOCK_CARD_EN;
    _sdmmc_commit_changes(h);
    if(h->regs->clkcon&SDHCI_CLOCK_CARD_EN)return 0;
    h->regs->venclkctl=(h->regs->venclkctl&~0x1f000000u)|(trim<<24);
    _sdmmc_commit_changes(h);
    h->regs->clkcon|=SDHCI_CLOCK_CARD_EN;
    _sdmmc_commit_changes(h);
    usleep(2000);
    if(!v4_clock_ok(h,slow) || ((h->regs->venclkctl>>24)&31)!=trim ||
       (h->regs->hostctl2&0x7f)!=(12u|(suite.drive54[4]<<4)))return 0;
    if(!measure58(h,CASES51,3,slow,suite.pin_before,&a[0]))return 0;
    deep.trace.extra=0;
    h->regs->hostctl2&=~SDHCI_CTRL_EXEC_TUNING;
    _sdmmc_commit_changes(h);
    h->regs->ventunctl1=0;
    h->regs->ventunctl0=(h->regs->ventunctl0&0xffff003fu)|(2u<<13)|(1u<<6)|TEGRA_MMC_VNDR_TUN_CTRL0_TAP_VAL_UPDATED_BY_HW;
    h->regs->hostctl2|=SDHCI_CTRL_EXEC_TUNING;
    _sdmmc_commit_changes(h);
    u64 start=get_tmr_us();
    while(a[1]<128 && (h->regs->hostctl2&SDHCI_CTRL_EXEC_TUNING)){
        if(get_tmr_us()-start>=50000){a[2]=2;break;}
        a[1]++;
        if(!_sdmmc_tuning_execute_once(h,MMC_SEND_TUNING_BLOCK,SDMMC_HW_TAP_TUNING)){a[2]=1;break;}
        if(h->regs->errintsts){a[2]=3;break;}
    }
    a[3]=h->regs->hostctl2;a[4]=h->regs->venclkctl;
    a[5]=h->regs->ventunsts0;a[6]=h->regs->ventunsts1;
    a[7]=((u32)h->regs->errintsts<<16)|h->regs->norintsts;
    a[8]=h->regs->venerrintsts;a[9]=(u32)(get_tmr_us()-start);
    h->regs->hostctl2&=~SDHCI_CTRL_EXEC_TUNING;
    _sdmmc_commit_changes(h);
    return a[1] && !a[2] && !(h->regs->hostctl2&SDHCI_CTRL_EXEC_TUNING) && v4_clock_ok(h,slow);
}
