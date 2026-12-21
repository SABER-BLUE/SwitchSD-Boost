// SPDX-License-Identifier: GPL-2.0-or-later
// Direct leg only, after a verified SDR rebuild. No pull change on normal I/O.
static int edge57(sdmmc_t *h,unsigned point){
    if(!suite.direct || !deep.trace.active || !suite.window53 || suite.id57<5)return 1;
    unsigned step=when57(suite.id57);
    if(!point || point>4 || !h->t210b01 || h->id!=SDMMC_1 ||
       suite.pin_before!=0x3040 || suite.count!=LEG51 || suite.second!=1 ||
       !suite.mid_hash || !deep.fast || deep.ref166<8 || h->regs->errintsts ||
       !(APB_MISC(APB_MISC_GP_SDMMC1_CLK_LPBK_CONTROL)&1u) ||
       PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)!=(suite.changed57?0x3044u:0x3040u))
        goto failed;
    if(point==step){
        if(!wake166_idle(h) || (h->regs->hostctl2&SDHCI_CTRL_EXEC_TUNING) ||
           !(h->regs->clkcon&SDHCI_CLOCK_CARD_EN))goto failed;
        h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
        if(h->regs->clkcon & SDHCI_CLOCK_CARD_EN)goto failed;
        suite.changed57=1;
        PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)=0x3044;
        if(PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)!=0x3044)goto failed;
        h->regs->clkcon |= SDHCI_CLOCK_CARD_EN;
        if(!(h->regs->clkcon & SDHCI_CLOCK_CARD_EN))goto failed;
        usleep(100);
    }
    suite.edge57[point-1]=((u32)h->regs->hostctl2<<16)|PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK);
    return 1;
failed:
    suite.reason=14;
    return 0;
}
// Also called on CMD6 rejection, clock setup failure and early tune returns.
static int restore57(sdmmc_t *h){
    if(!suite.direct || !suite.changed57)return 1;
    if(PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)!=suite.pin_before){
        h->regs->clkcon &= ~SDHCI_CLOCK_CARD_EN;
        if(!(h->regs->clkcon&SDHCI_CLOCK_CARD_EN))
            PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)=suite.pin_before;
    }
    suite.pin_after=PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK);
    if(suite.pin_after!=suite.pin_before){suite.reason=14;return 0;}
    suite.changed57=0;
    return 1; // The direct leg ALWAYS power cycles into SDR104.
}
