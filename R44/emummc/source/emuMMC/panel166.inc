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
    unsigned gate29=rec_gate27();
    // E30 means a rejected ON without a marker in flight. Once a fresh
    // calibration/ready grant arrives, do not poison its SDR panel checks.
    if(result166==30 && !busy && mode==104 && !last_op &&
       (gate29==G_CAL || gate29==G_READY))result166=0;
    unsigned code=result166;
    if(!config_sector)code=11;
    else if(deep.first_fault166>=16320 && deep.first_fault166<=16325) {
        code=deep.first_fault166;
        if (!ddr) mode=0;
    }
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
        ddr?deep.compare_ok:0,ddr?(deep.cached29?19:deep.samples[0]+deep.samples[1]+deep.samples[2]):0,last_op);
    if(n<=0 || n>=511)return;
    memset(page+n,' ',511-n);page[511]='\n';
#ifdef SDREC
#ifndef DEEP_TEST
    if(virtual43)page[500]='I';
#endif
    page[501]='F';page[502]=fast28_failed?'X':opt32;
#endif
    page[503]='0'+gate29;
    if(cfg_sector26 && deep.level26 && deep.level26<=6){
        memcpy(page+504,"N26:",4);
        page[508]='0'+deep.level26;page[509]='7'-deep.level26;
        if(ddr && deep.cached29)page[510]='C';
        else if(ddr && deep.native26 && deep.rounds26==12)page[510]='R';
    }
    armDCacheClean(page,512);
}

// Pair with the immediately preceding live status. S166/1 first line remains compatible.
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
    if(n<=0 || n>=W14_OFFSET)return;
    memset(page+n,' ',511-n);page[511]='\n';
    wake14_packet *p=&deep.history14;
    p->tag=W14_TAG;
    p->mode=sd_storage.csd.busspeed;
    p->fault=deep.first_fault166;
    p->seq++;
    p->end=~p->seq;
    memcpy(page+W14_OFFSET,p,sizeof(*p));
#if defined(SDREC) && !defined(DEEP_TEST)
    _Static_assert(W14_OFFSET+sizeof(*p)<=PROBE_OFFSET,"probe overlaps R14");
    rec_export(page,p->seq);
#endif
    armDCacheClean(page,512);
}
