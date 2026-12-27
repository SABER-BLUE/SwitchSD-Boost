// SPDX-License-Identifier: GPL-2.0-or-later
// Volatile, one-use ticket. Under SD lock only. No replay of register images.
typedef struct {
    u32 sectors, chip, src, pll, divisor, ctl, clk, trim, pad, calibration;
    u8 cid[sizeof(((sdmmc_storage_t*)0)->raw_cid)];
} Profile29;
typedef struct {Profile29 key;u32 tap,width,left,right,uses,extend;} Ticket29;
static Ticket29 ticket29;
static u32 seal29;
static bool armed29;
static Ticket29 spare43;
static u32 check43;
static bool saved43;
void invalidate29(void){armed29=saved43=false;}
static u32 crc29(const Ticket29 *t){
    u32 crc=~0u;
    for(unsigned i=0;i<sizeof(*t);i++){
        crc^=((const u8*)t)[i];
        for(unsigned b=0;b<8;b++)crc=(crc>>1)^(0xedb88320u & (0u-(crc&1)));
    }
    return ~crc;
}
static void note29(u32 code,u32 data){
    rec_push(EV_INIT,0x29000000u|(code<<16)|(data&65535));
}
static __attribute__((noinline,optimize("Os"))) bool profile29(sdmmc_storage_t *s,Profile29 *p){
    sdmmc_t *h=s->sdmmc;
    if(!s->initialized || !s->is_low_voltage || !s->rca || !wake166_idle(h) ||
       h->powersave_enabled || h->regs->swrst || h->regs->errintsts ||
       (h->regs->norintsts&SDHCI_INT_ERROR) || !(h->regs->prnsts&SDHCI_DATA_0_LVL_MASK) ||
       deep.drive || deep.fast || deep.requested || !deep.cal_runs || deep.cal_failed ||
       deep.train_retry || deep.compare_err || deep.trip || deep.drift || deep.read_errors ||
       deep.write_errors || deep.first_fault166 || deep.trace.active || deep.trace.extra ||
       deep.minimum>9 || deep.level26!=6 || deep.phase166!=PH_VERIFY)return false;
    memset(p,0,sizeof(*p));
    memcpy(p->cid,s->raw_cid,sizeof(p->cid));
    p->sectors=s->sec_cnt;p->chip=h->t210b01;
    p->src=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
    p->pll=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
    p->divisor=h->divisor;p->ctl=h->regs->hostctl2&0x307f;
    p->clk=h->regs->clkcon&0xffc3; // Card clock may gate after the last read.
    p->trim=(h->regs->venclkctl>>24)&31;
    p->pad=h->regs->autocalcfg&0xa0007f7fu;
    p->calibration=h->regs->autocalsts&0x80007f7fu;
    return p->src==LAB_SRC && p->divisor==166400 && p->ctl==0x300c &&
           p->clk==0x103 && p->trim==(p->chip?14u:2u) && !(p->calibration>>31);
}
// Preserve a second calibrated profile only for the same card and clock.
// Swapping never refills a budget. Both profiles need a full local eye.
static __attribute__((noinline,optimize("Os"))) bool select43(const Profile29 *p){
    if(!memcmp(p,&ticket29.key,sizeof(*p)))return true;
    Profile29 k=ticket29.key;
    k.pad=p->pad;k.calibration=p->calibration;
    if(memcmp(p,&k,sizeof(k))){saved43=false;return false;}
    bool hit=saved43 && check43==crc29(&spare43) && !memcmp(p,&spare43.key,sizeof(*p));
    Ticket29 old=ticket29;u32 crc=seal29;
    if(hit){ticket29=spare43;seal29=check43;note29(11,ticket29.uses);}
    spare43=old;check43=crc;saved43=true;
    return hit;
}
// Called after the four real data comparisons. Keep original bounds across hits.
__attribute__((noinline,optimize("Os"))) void commit29(sdmmc_storage_t *s,u32 trained,u32 width){
    Profile29 p;
    armed29=false;
    if(s->csd.busspeed!=166 || deep.compare_ok!=4 || deep.tune_stop ||
       !profile29(s,&p) || !idle166_profile(s->sdmmc))return;
    if(deep.cached29){
        if(seal29!=crc29(&ticket29) || !ticket29.uses || deep.tap!=ticket29.tap ||
           memcmp(&p,&ticket29.key,sizeof(p)))return;
        if(deep.read_errors || deep.write_errors || deep.first_fault166 || deep.missed)
            ticket29.extend=0;
        if(!--ticket29.uses && ticket29.extend){
            ticket29.extend=0;ticket29.uses=8;note29(10,8);
        }
        if(!ticket29.uses){saved43=false;note29(5,0);return;}
    }else{
        if(deep.rounds26!=12 || deep.stages!=3 || deep.missed || deep.native26 ||
           width<10 || width>=128 || deep.confirmed<10 || deep.confirmed>=128 ||
           trained>=128 || trained<(width-1)/2 || deep.tap<4 || deep.tap>123)return;
        for(unsigned i=0;i<3;i++)if(deep.samples[i]!=512)return;
        u32 left=trained-(width-1)/2,right=left+width-1;
        if(right>=128 || deep.tap<left+4 || deep.tap+4>right)return;
        bool moved=seal29==crc29(&ticket29) && !memcmp(&ticket29.key,&p,sizeof(p)) &&
            (deep.tap+3<=ticket29.tap || deep.tap>=ticket29.tap+3 || deep.confirmed+3<=ticket29.width);
        if(moved)note29(12,deep.tap|(deep.confirmed<<8));
        ticket29=(Ticket29){p,deep.tap,deep.confirmed,left,right,16,
            !moved && deep.confirmed>=14 && width>=14 && deep.tap>=left+6 && deep.tap+6<=right &&
            !deep.read_errors && !deep.write_errors && !deep.first_fault166};
        note29(1,deep.tap|(deep.confirmed<<8));
    }
    seal29=crc29(&ticket29);
    armed29=true;
}
// A pause can move between reads and CMD19 passes. A single fresh eye
// is allowed only after a clean software deadline at a command boundary.
// Never extend a command timeout, reuse partial hits, or retry user I/O.
static bool pause34(unsigned elapsed,const Stamp30 *a,const Stamp30 *b){
    return elapsed>=100000 && elapsed<=180000 && !a->rc && !b->rc &&
        a->tid==b->tid && a->edge<500 && b->edge<500 && b->cpu>=a->cpu &&
        b->cpu-a->cpu<=192000; // at most 10 ms on CPU at 19.2 MHz
}
// 0: ordinary training, 1: verified local eye, -1: abort to SDR.
static int lookup29(sdmmc_storage_t *s){
    Profile29 p;
    START30(c30);
    bool ready=armed29;
    armed29=false;deep.cached29=0;
    if(!deep.wake29 || !full_speed22())return 0;
    unsigned expected33=deep.wake29==1?G_WAKE:G_READY;
    if(rec_gate27()!=expected33){note29(6,expected33);return -1;}
    END30(c30,1);
    if(!ready){note29(2,1);return 0;}
    if(seal29!=crc29(&ticket29) || ticket29.tap<4 || ticket29.tap>123 ||
       !ticket29.uses || ticket29.uses>16){saved43=false;note29(2,2);return 0;}
    END30(c30,2);
    if(!profile29(s,&p) || !(s->sdmmc->regs->clkcon&SDHCI_CLOCK_CARD_EN)){saved43=false;note29(2,3);return 0;}
    if(!select43(&p)){note29(2,3);return 0;}
    // Keep the first-group settling interval. No user data before local proof.
    END30(c30,3);

#if defined(SDREC) && !defined(DEEP_TEST)
    // Only explicit bench builds vary this delay. Both the controller and card must be idle.
#ifndef SETTLE43_US
#define SETTLE43_US 2000
#endif
_Static_assert(SETTLE43_US==2000 || SETTLE43_US==1500 || SETTLE43_US==1000 ||
               SETTLE43_US==750 || SETTLE43_US==500,"unexpected settling time");
    // Observe the longest gap between consecutive counter reads. Keep
    // the configured interval (default 2000 us) and do not call SVC inside the loop.
    u64 start30=get_tmr_us(),prev30=start30,max30=0;
    do{
        u64 now30=get_tmr_us(),gap30=now30-prev30;
        if(gap30>max30)max30=gap30;
        prev30=now30;
    }while(prev30-start30<SETTLE43_US);
    if(SETTLE43_US!=2000 && (!wake166_idle(s->sdmmc) ||
       !(s->sdmmc->regs->prnsts&SDHCI_DATA_0_LVL_MASK) ||
       rec_gate27()!=expected33)){note29(4,26);return -1;}
    span30(&c30,4,(unsigned)max30);
#else
    usleep(2000);
#endif
    deep.tap=ticket29.tap;deep.trim=p.trim;
    deep.rounds26=deep.native26=deep.stages=deep.rounds=0;
    memset(deep.widths7,0,sizeof(deep.widths7));
    memset(deep.samples,0,sizeof(deep.samples));
    deep.active14=(wake14_record){.stage=4,.path=4};
    deep.resume_reason=3;deep.deadline166=get_tmr_us()+80000;
    END30(c30,5);
    u64 start=get_tmr_us();
    Stamp30 initial34=c30;
    int e=sdmmc_check_eye14(s->sdmmc);
    END30(c30,6);
    u64 elapsed34=get_tmr_us()-start;
    if(e==21 && deep.wake29==1 && elapsed34<=180000 &&
       pause34((unsigned)elapsed34,&initial34,&c30) &&
       !deep.active14.irq && !deep.train_reason && !deep.tune_stop &&
       rec_gate27()==G_WAKE && seal29==crc29(&ticket29) &&
       profile29(s,&p) && !memcmp(&p,&ticket29.key,sizeof(p)) &&
       (s->sdmmc->regs->clkcon&SDHCI_CLOCK_CARD_EN) &&
       get_tmr_us()-start<=180000){
        ticket29.extend=0;seal29=crc29(&ticket29);
        note29(8,deep.active14.samples);
        deep.active14=(wake14_record){.stage=4,.path=4};
        deep.confirmed=0;
        deep.deadline166=get_tmr_us()+20000;
        e=sdmmc_check_eye14(s->sdmmc);
        END30(c30,59);
        if(!e && (get_tmr_us()>=deep.deadline166 || get_tmr_us()-start>200000))e=21;
        note29(9,e);
    }
    rec_push(EV_EYE_US,(u32)(get_tmr_us()-start));
    unsigned n=deep.active14.samples;
    deep.deadline166=0;deep.resume_reason=0;deep.active14=(wake14_record){0};
    if(!e && rec_gate27()!=expected33)e=25;
    if(!e && (n!=19 || deep.tap!=ticket29.tap || deep.confirmed!=9 ||
       !idle166_profile(s->sdmmc) || !profile29(s,&p) ||
       memcmp(&p,&ticket29.key,sizeof(p))))e=24;
    END30(c30,7);
    rec_push(EV_PREFLIGHT,(e&255)|((deep.tap&255)<<8)|((deep.confirmed&255)<<16));
    if(e){deep.confirmed=0;deep.tune_stop=29;note29(4,e);return -1;}
    deep.cached29=1;note29(3,n);note29(7,(expected33<<8)|ticket29.uses);return 1;
}
