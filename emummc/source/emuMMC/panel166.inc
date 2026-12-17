// SPDX-License-Identifier: GPL-2.0-or-later
// Called only for the verified marker sector under the existing FS mutex.
// Never issue file operations or recursively access the SD card here.
static char panel_page[512];
static u64 panel_time, panel_rd, panel_wr;
static unsigned panel_seq;
static void panel_rate(char *out, u64 sectors, u64 dt)
{
    if (dt<500000 || dt>4500000) {
        memcpy(out,"--",3);
        return;
    }
    // Decimal MB/s, tenths. Saturate unexpected counter jumps.
    if (sectors>10000000) sectors=10000000;
    u64 rate=sectors*5120ULL/dt;
    snprintf(out,24,"%u.%u MB/s",(u32)(rate/10),(u32)(rate%10));
}

static void panel_read(char *page)
{
    u64 now=get_tmr_us();
    // One coherent sample across independent INI key lookups.
    if (!panel_seq || now-panel_time>=600000) {
        const u64 rd=totals[8].sectors, wr=totals[9].sectors;
        const u64 dt=panel_seq ? now-panel_time : 0;
        char rr[24],ww[24];
        panel_rate(rr,rd-panel_rd,dt);
        panel_rate(ww,wr-panel_wr,dt);
        const v2_regs r=v2_read_regs();
        const unsigned mode=v2_mode(r);
        const bool ddr=mode==166 && last_speed==166 && sd_sdmmc.divisor==166400 &&
            sd_storage.csd.busspeed==166 && v2.state==4 && deep.probe==3 &&
            deep.compare_ok==4 && !deep.compare_err && deep.confirmed>=8 &&
            r.tap==deep.tap && ((sd_sdmmc.regs->venclkctl>>24)&31)==deep.trim;
        const char *state=v2.blocked ? "已阻止读写" : !custom_driver ? "原生路径" :
            ddr ? "DDR166" : mode==104 ? (v2.state==2 || v2.state==4 ? "SDR104 回退" : "SDR104") :
            mode==200 ? "DDR200 异常" : "未确认";
        const char *health=v2.blocked ? "已阻止" : (deep.drift || deep.read_errors ||
            deep.write_errors || deep.irq || deep.recovery || deep.compare_err) ? "有异常记录" :
            ddr ? "校验通过" : v2.armed ? "等待切换" : "未进入 DDR166";
        int n=snprintf(panel_page,sizeof(panel_page),
            "[DDR]\nmode=%s\nhealth=%s\nfreq=%s\nsample=%u\nuptime=%llu s\n"
            "read=%s\nwrite=%s\nrd=%llu MiB\nwr=%llu MiB\n"
            "cmd=%u\nlarge=%u\nsdr=%u\nerrors=%u / %u\nirq=%u\nrecovery=%u\ndrift=%u\n"
            "tap=%u / %u\nwindow=%u\nwidths=%u / %u / %u\ncheck=%u / 4\n"
            "stop=%u\nchecked=%u\nsrc=%08x\npll=%08x\n",
            state,health,ddr ? "166.4 MHz" : mode==104 ? "199.68 MHz SDR" : "--",
            panel_seq+1,(unsigned long long)((now-session)/1000000),rr,ww,
            (unsigned long long)(rd/2048),(unsigned long long)(wr/2048),
            deep.tx166,deep.large166,v2.sdr,deep.read_errors,deep.write_errors,deep.irq,deep.recovery,deep.drift,
            r.tap,deep.trim,deep.confirmed,deep.widths7[0],deep.widths7[1],deep.widths7[2],
            deep.compare_ok,deep.tune_stop,deep.checked,r.src,r.pll);
        if (n<=0 || n>=511) { panel_seq=0; return; }
        memset(panel_page+n,' ',511-n);
        panel_page[511]='\n';
        panel_time=now;
        panel_rd=rd;
        panel_wr=wr;
        panel_seq++;
    }
    memcpy(page,panel_page,512);
    armDCacheClean(page,512);
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
