// SPDX-License-Identifier: GPL-2.0-or-later
// Already in active DDR166. Reuse the normal CMD19 engine, never a DMA buffer.
// Return 0 on success or a specific fault suffix. No later data on failure.
// Sample each volatile field once per check. Never share a snapshot
// across a command, and never read host registers with its clock off.
typedef struct {u32 ctl,ven;} eye24_snapshot;
static bool eye14_host(sdmmc_t *h,eye24_snapshot *s)
{
    if (!clock_sdmmc_is_not_reset_and_enabled(SDMMC_1) || !sdmmc_get_sd_inserted() ||
        h->regs->swrst || (h->regs->hostctl&SDHCI_CTRL_DMA_MASK) ||
        sdmmc_get_bus_width(h)!=SDMMC_BUS_WIDTH_4 ||
        (h->regs->pwrcon&15)!=(SDHCI_POWER_ON|SDHCI_POWER_180) || h->powersave_enabled) return false;
    s->ven=h->regs->venclkctl;
    if (((s->ven>>24)&31)!=deep.trim || !v4_clock_ok(h,1))return false;
    s->ctl=h->regs->hostctl2;
    return (s->ctl&0x303f)==0x300c;
}

// R15: capture the observed point and controller state BEFORE clearing EXEC.
// Steps 1..8: input, host, pre-host, pre-EXEC, post-host, tap, post-EXEC, IRQ.
// 9 is a complete group. No MMIO after loss of the host clock.
static void eye15_trace(sdmmc_t *h,unsigned pass,unsigned step)
{
    const wake14_record *r=&deep.active14;
    unsigned ctl=clock_sdmmc_is_not_reset_and_enabled(SDMMC_1)?h->regs->hostctl2:0;
    rec_push(EV_EYE,(r->samples&511)|((r->tap&127)<<9)|(pass<<16)|(step<<18)|
             (((ctl>>6)&3)<<22)|((r->width&255)<<24));
    (void)ctl;(void)r;
}

// Evaluate complete runs. R15 picked the global maximum first, so a
// distant, equally wide window could veto a valid local one.
static unsigned eye16_select(const u32 *bits,unsigned old,unsigned *picked)
{
    unsigned run=0,peak=0,global=0,width=0,center=0;
    for(unsigned t=0;t<=128;t++){
        if(t<128 && (bits[t/32]&BIT(t%32))){run++;continue;}
        if(!run)continue;
        unsigned mid=t-1-run/2;
        if(run>peak){peak=run;global=mid;}
        if(mid<=old+8 && old<=mid+8 && run>width){width=run;center=mid;}
        run=0;
    }
    unsigned minimum=deep.minimum>8?deep.minimum:8;
    unsigned reason=peak==128?1:peak<minimum?2:width<minimum?3:0;
    deep.active14.width=reason?peak:width;
    rec_push(EV_PICK,old|(global<<7)|(peak<<14)|(width<<22)|(reason<<30));
    (void)global;
    if(reason)return 0;
    *picked=center;
    return width;
}

// Keep the scan orchestration compact. CMD19 transport remains at -O2.
__attribute__((optimize("Os"))) int sdmmc_check_eye14(sdmmc_t *h)
{
    wake14_record *rec=&deep.active14;
    const u32 old=deep.tap;
    eye24_snapshot sample;
    if ((rec->path==4 && (old<4 || old>123)) || old>=128 || deep.fast || deep.drive || deep.trace.active ||
        !deep.deadline166 || deep.resume_reason!=3 || h->powersave_enabled ||
        (h->regs->hostctl2 & SDHCI_CTRL_EXEC_TUNING)) { eye15_trace(h,0,1);return 20; }
    h->regs->clkcon |= SDHCI_CLOCK_CARD_EN;
    _sdmmc_commit_changes(h);
    usleep(2);
    // Never move the operating point on a retained profile. Check
    // each of its nine taps twice, then confirm the original center.
    const bool local=rec->path==4;
    const unsigned start=local?old-4:0, count=local?9:128;
    u32 bits[8]={0};
    u32 why=0, best=0, tap=old;
    START30(eye30);
    for (unsigned pass=0;pass<3;pass++) {
        if (pass) usleep(fast_eye25()?500:2000);

        // Do not rely on EXEC remaining asserted after 128 commands.
        // Keep both full 128-tap maps and carry runs across the split.
        const unsigned total=pass==2?1:count;
        for (unsigned base=0;base<total;base+=64) {
            if (!eye14_host(h,&sample) || (sample.ctl&SDHCI_CTRL_EXEC_TUNING)) {
                eye15_trace(h,pass,2);return 20;
            }
            h->regs->ventunctl1=0;
            h->regs->ventunctl0=(h->regs->ventunctl0&0xffff003fu) |
                (2u<<13) | (1u<<6) | TEGRA_MMC_VNDR_TUN_CTRL0_TAP_VAL_UPDATED_BY_HW;
            h->regs->hostctl2|=SDHCI_CTRL_EXEC_TUNING;
            _sdmmc_commit_changes(h);
            unsigned step=9;
            for (unsigned i=base;i<total && i<base+64;i++) {
                const u32 t=pass==2?tap:start+i;
                rec->tap=t;
                if (get_tmr_us()>=deep.deadline166) {step=10;why=21; break;}
                if (!eye14_host(h,&sample)) {step=3;why=20;break;}
                if (!(sample.ctl&SDHCI_CTRL_EXEC_TUNING)) {step=4;why=20;break;}
                rec->samples++;
                if (!_sdmmc_tuning_execute_once(h,MMC_SEND_TUNING_BLOCK,t)) {
                    rec->irq=deep.train_irq;
                    rec_push(EV_TUNE_FAIL,(deep.train_reason<<24)|rec->irq);
                    step=8;why=22; break;
                }
                if (!eye14_host(h,&sample)) {step=5;why=20;break;}
                if (((sample.ven>>16)&255)!=t) {step=6;why=20;break;}
                if (!(sample.ctl&SDHCI_CTRL_EXEC_TUNING)) {step=7;why=20;break;}
                if (h->regs->errintsts || (h->regs->norintsts&SDHCI_INT_ERROR)) {
                    rec->irq=h->regs->errintsts;
                    if (h->regs->norintsts&SDHCI_INT_ERROR) rec->irq|=0x10000u;
                    rec_push(EV_TUNE_FAIL,(5u<<24)|rec->irq);
                    step=8;why=22;break;
                }
                const bool hit=(sample.ctl&SDHCI_CTRL_TUNED_CLK)!=0;
                if(local && !hit){step=11;why=24;break;}
                if(pass<2) {
                    if(hit) bits[4*pass+t/32]|=BIT(t%32);
                } else if (!hit) {step=11;why=24;}
            }
            eye15_trace(h,pass,step);
            if (!clock_sdmmc_is_not_reset_and_enabled(SDMMC_1)) return 20;
            h->regs->hostctl2&=~SDHCI_CTRL_EXEC_TUNING;
            _sdmmc_commit_changes(h);
            if (why) return why;
            if (get_tmr_us()>=deep.deadline166) return 21;
        }
        END30(eye30,31+pass);
        if(pass==1 && local){
            rec->width=best=count; // validated span, not a full eye estimate
        } else if (pass==1) {
            for(unsigned j=0;j<8;j++)rec_push(EV_MAP0+j,bits[j]);
            for(unsigned j=0;j<4;j++)bits[j]&=bits[j+4];
            best=eye16_select(bits,old,&tap);
            if(!best)return 23;
        }
    }
    if (!eye14_host(h,&sample) || (sample.ctl&SDHCI_CTRL_EXEC_TUNING) ||
        ((sample.ven>>16)&255)!=tap) return 24;
    deep.tap=tap;
    deep.confirmed=deep.window=best;
    return 0;
}
