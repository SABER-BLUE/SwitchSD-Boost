// SPDX-License-Identifier: GPL-2.0-or-later
// Called only for the verified marker sector under the existing FS mutex.
// Never issue file operations or recursively access the SD card here.
static int can_request(void)
{
    return custom_driver && sd_storage.initialized && !v2.blocked && !v2.armed &&
        deep.cap && !deep.lower && !fault166() && !deep.compare_err;
}

static unsigned panel_seq;
static void panel_read(char *page){
    const v2_regs r=v2_read_regs();
    unsigned mode=v2_mode(r),speed=sd_storage.csd.busspeed;
    if(!custom_driver || mode!=speed || v2.blocked)mode=0;
    bool ddr=mode==166 && last_speed==166 && sd_sdmmc.divisor==166400 &&
        v2.state==4 && deep.probe==3 && deep.compare_ok==4 && !deep.compare_err &&
        deep.confirmed>=8 && r.tap==deep.tap &&
        ((sd_sdmmc.regs->venclkctl>>24)&31)==deep.trim;
    bool busy=v2.armed || deep.lower;
    unsigned code=result166;
    if(!config_sector)code=11;
    else if(!mode || (mode==166 && !ddr))code=15;
    else if(fault166())code=deep.first_fault166;
    else if(!busy && !code && last_op && last_op!=mode){
        if(last_op==104)code=17;
        else if(deep.compare_err)code=40+deep.compare_err;
        else if(deep.tune_stop)code=100+deep.tune_stop;
        else if(deep.probe==1 || deep.probe==2)code=20+deep.probe;
        else if(deep.probe==4)code=24;
        else if(v3.end==1)code=14;
        else code=25;
    }
    if(++panel_seq==0)panel_seq++;
    int n=snprintf(page,512,"S166/1 %u %u %u %u %u %u %u %u %u %u %u %u %u %u END\n",
        panel_seq,last_id,mode,busy,code,ddr?deep.confirmed:0,ddr?r.tap:0,ddr?deep.trim:0,
        ddr?deep.widths7[0]:0,ddr?deep.widths7[1]:0,ddr?deep.widths7[2]:0,
        ddr?deep.compare_ok:0,ddr?deep.samples[0]+deep.samples[1]+deep.samples[2]:0,last_op);
    if(n<=0 || n>=511)return;
    memset(page+n,' ',511-n);page[511]='\n';
    armDCacheClean(page,512);
}

// Pair with the immediately preceding live status. Never change S166/1 padding.
static void diag_read(char *page)
{
    int n;
    if (deep.tune_stop==6 && deep.train_reason && !deep.first_fault166)
        n=snprintf(page,512,"S166T/1 %u %u %u %u %u %u %u END\n",
            panel_seq,last_id,deep.train_reason,deep.train_pass,deep.train_tap,
            deep.train_irq,deep.train_retry);
    else n=snprintf(page,512,"S166D/1 %u %u %u %u %u %u %u %u END\n",
        panel_seq,last_id,deep.first_fault166,deep.read_outcome,deep.read_stage,
        deep.read_irq,deep.read_blocks,deep.read_errors);
    if(n<=0 || n>=511)return;
    memset(page+n,' ',511-n);page[511]='\n';
    armDCacheClean(page,512);
}
