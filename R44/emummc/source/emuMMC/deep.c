// SPDX-License-Identifier: GPL-2.0-or-later
#ifdef EMUMMC_DDR200_DEEP
#ifndef DEEP_TEST
#include "emummc.h"
#include "../soc/clock.h"
#ifdef EMUMMC_DDR200_V3
#include "../soc/pinmux.h"
#include "../soc/gpio.h"
#endif
#include "../soc/t210.h"
#include "../nx/cache.h"
#include "deep.h"
extern sdmmc_t sd_sdmmc;
extern sdmmc_storage_t sd_storage;
extern bool custom_driver;
#endif
#include <stdarg.h>

// All callbacks run under the existing NAND mutex. Never write to the SD
// from diagnostics. Present a snapshot only for registered marker sectors.
deep_state deep;
typedef struct {
    u64 sectors, us, calls, failures;
} metric;
static metric totals[12];
static u32 attempts, downshifts, last_speed, first_speed;
static u64 session;
typedef struct {
    u32 n, ms, mode, speed, diag, width, tap, scans, missed, passes, src, ctl, clk, ok;
} event;
static event history[8];

void deep_attempt(u32 mode, int success)
{
    u64 now = get_tmr_us();
    if (!attempts) session = now;
    u32 i = attempts < 2 ? attempts : 2 + (attempts - 2) % 6;
    u32 speed = success ? sd_storage.csd.busspeed : 0;
    if (success) {
        if (!first_speed) first_speed = speed;
        if (last_speed > speed) downshifts++;
        last_speed = speed;
    }
    event e = { ++attempts, (u32)((now-session)/1000), mode, speed,
        g_emummc_ddr200_diag, deep.window, deep.tap, deep.scans, deep.missed,
        deep.passes, 0, 0, 0, success != 0 };
    if (success && !sd_sdmmc.clock_stopped) {
        e.src = CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
        e.ctl = sd_sdmmc.regs->hostctl2;
        e.clk = sd_sdmmc.regs->clkcon;
    }
    history[i] = e;
}

static void add(metric *m, u32 sectors, u64 us, int ok)
{
    m->calls++;
    if (ok) m->sectors += sectors;
    else m->failures++;
    m->us += us;
}

// Successful commands count physical work including retries and emuMMC.
void deep_command(bool write, u32 sectors, u64 start, int ok)
{
    u64 elapsed = get_tmr_us() - start;
#ifdef EMUMMC_CONTROL
    if (ok) deep.streak=0;
    else if (deep.limit && ++deep.streak>=deep.limit) deep.trip=1;
#endif
    add(&totals[8 + write], sectors, elapsed, ok);
    if (sectors >= 256) add(&totals[10 + write], sectors, elapsed, ok);
}

void deep_io(bool sd, bool write, u32 sectors, u64 start, int ok)
{
    u64 elapsed = get_tmr_us() - start;
    unsigned i = sd ? (custom_driver ? 0 : 2) : 4;
    add(&totals[i + write], sectors, elapsed, ok);
    if (sd && sectors >= 256)
        add(&totals[6 + write], sectors, elapsed, ok);
}

#ifdef EMUMMC_CONTROL
suite50 suite;
#define PAGES 24
#else
#define PAGES 8
#endif
#define SIZE (512 * PAGES)
static u32 locations[2][PAGES];
static char image[2][SIZE];
static bool valid[2], ready[2];
#ifdef EMUMMC_CONTROL
#ifdef SDREC
extern void invalidate29(void);
#endif
#include "boost.inc"
#endif
static char marker[512];

static void make_marker(unsigned f, unsigned p)
{
    int n = snprintf(marker, sizeof(marker),
        "DDR200 PLACEHOLDER v1 %c%u 746edf64f0954db7ba410635307721b1 - export from running emuMMC only",
        'A'+f, p);
    memset(marker+n, ' ', 511-n);
    marker[511] = '\n';
}

#ifdef EMUMMC_DDR_PANEL
static u32 panel_sector, diag_sector;
#ifdef EMUMMC_CONTROL
#define PHY62_MARK "SSB62-REGS-fbc52e1b"
static u32 phy_sector62,phy_seq62;
static bool phy_marker62(const char *b){
    if(memcmp(b,PHY62_MARK,sizeof(PHY62_MARK)-1) || b[511]!='\n')return false;
    for(unsigned i=sizeof(PHY62_MARK)-1;i<511;i++)if(b[i]!=' ')return false;
    return true;
}
#endif
static char panel_marker[512], diag_marker[512];
static bool panel_match(FIL *fp, char *block, char *marker, const char *head, unsigned len)
{
    memcpy(marker,head,len);
    memset(marker+len,' ',511-len);
    marker[511]='\n';
    UINT got=0;
    return f_size(fp)==512 &&
        f_read(fp,block,1,&got)==FR_OK && got==1 &&
        f_read(fp,block+1,511,&got)==FR_OK && got==511 &&
        fp->sect && !memcmp(block,marker,512);
}
#endif

// FatFS reports FIL.sect for partial reads. Record every sector independently,
// including across fragmented clusters. No file creation or raw sector writes.
#ifdef SDREC
static bool fast28_enabled, fast28_failed;
static char opt32='C';
extern int nx_sd_lower28(void *,void *);
#endif
void deep_register(bool mounted)
{
    static FATFS volume;
    static FIL file;
    static char block[512];
#ifdef EMUMMC_DDR_PANEL
    if (panel_sector) return;
#endif
    if (valid[0] || valid[1]) return;
    if (!mounted && f_mount(&volume, "", 1) != FR_OK) {
        f_mount(NULL, "", 0);
        return;
    }
#ifdef EMUMMC_DDR_PANEL
#ifdef EMUMMC_CONTROL
    boost_load(&file,block);
#endif
    if (f_open(&file,"/S166.INI",FA_READ)==FR_OK) {
        static const char head[] =
#include "panel_marker.inc"
        ;
        _Static_assert(sizeof(head)<512,"marker too large");
        bool matched=panel_match(&file,block,panel_marker,head,sizeof(head)-1);
        u32 sector=file.sect;
        if (f_close(&file)==FR_OK && matched) panel_sector=sector;
    }
    if (panel_sector && f_open(&file,"/S166.DIA",FA_READ)==FR_OK) {
        static const char head[] =
#include "diag_marker.inc"
        ;
        _Static_assert(sizeof(head)<512,"marker too large");
        bool matched=panel_match(&file,block,diag_marker,head,sizeof(head)-1);
        u32 sector=file.sect;
        if (f_close(&file)==FR_OK && matched && sector!=panel_sector && sector!=config_sector)
            diag_sector=sector;
    }
#endif
    if(panel_sector && config_sector && f_open(&file,"/S166.CFG",FA_READ)==FR_OK){
        UINT n=0;
        unsigned level=f_size(&file)==512 && f_read(&file,block,1,&n)==FR_OK && n==1 &&
            f_read(&file,block+1,511,&n)==FR_OK && n==511 ? cfg26(block):0;
        u32 sector=file.sect;
        if(f_close(&file)==FR_OK && level && sector && sector!=panel_sector &&
           sector!=diag_sector && sector!=config_sector){
            cfg_sector26=sector;
            deep.level26=level;
        }
    }
#ifdef SDREC
    fast28_enabled=false;
    opt32='C';
    if(!fast28_failed && cfg_sector26){
        FRESULT fr=f_open(&file,"/FAST28.ON",FA_READ);
        if(fr==FR_OK){
            UINT n=0;
            if(f_size(&file)!=10)opt32='S';
            else if(f_read(&file,block,10,&n)!=FR_OK || n!=10)opt32='I';
            else opt32=memcmp(block,"R44-SDR104",10)?'B':'Y';
            if(f_close(&file)!=FR_OK)opt32='I';
            fast28_enabled=opt32=='Y';
        }else opt32=fr==FR_NO_FILE?'N':'I';
    }
#endif
    if (!mounted) f_mount(NULL, "", 0);
}

static unsigned used;
static void line(char *out, const char *fmt, ...)
{
    if (used >= SIZE) return;
    va_list ap;
    va_start(ap,fmt);
    int n = vsnprintf(out+used,SIZE-used,fmt,ap);
    va_end(ap);
    if (n < 0 || (unsigned)n >= SIZE-used) used = SIZE;
    else used += n;
}

#ifdef EMUMMC_DDR200_V2
#include "v2.inc"
#ifdef EMUMMC_DDR200_V3
#ifdef EMUMMC_DDR200_V4
#ifdef EMUMMC_DDR200_V5
#ifdef EMUMMC_DDR200_V6
#ifdef EMUMMC_DDR200_V7
#ifdef EMUMMC_DDR200_V8
#ifdef EMUMMC_DDR200_V9
#define DEEP_VERSION "v9"
#else
#ifdef EMUMMC_FIXED_DDR166
#define DEEP_VERSION "ddr166"
#else
#define DEEP_VERSION "v8"
#endif
#endif
#else
#define DEEP_VERSION "v7"
#endif
#else
#define DEEP_VERSION "v6"
#endif
#else
#define DEEP_VERSION "v5"
#endif
#else
#define DEEP_VERSION "v4"
#endif
#else
#define DEEP_VERSION "v3"
#endif
#else
#define DEEP_VERSION "v2"
#endif
#else
#define DEEP_VERSION "v1"
#endif

static void __attribute__((unused)) snapshot(unsigned f)
{
    static const char *names[] = {"custom_read","custom_write","native_read","native_write",
        "emummc_read","emummc_write","sd_large_read","sd_large_write",
        "cmd_read","cmd_write","cmd_large_read","cmd_large_write"};
    char *out = image[f];
    used=0;
#ifdef EMUMMC_CONTROL
    line(out,"SSB LAB1 %c\nsession_us=%llu\nsample_us=%llu\n",'A'+f,
#elif defined(EMUMMC_FIXED_DDR166)
    line(out,"DDR166 FIXED v1 %c\nsession_us=%llu\nsample_us=%llu\n",'A'+f,
#else
    line(out,"DDR200 DEEP " DEEP_VERSION " %c\nsession_us=%llu\nsample_us=%llu\n",'A'+f,
#endif
        (unsigned long long)session,(unsigned long long)get_tmr_us());
    line(out,"path=%s\nfirst_mode=%u\nlast_init_mode=%u\nattempts=%u\npower_restarts=%u\n"
             "io_recoveries=%u\ndownshifts=%u\nsd_opens=%u\n",
        custom_driver ? "custom" : "native",first_speed,last_speed,attempts,
        deep.power_restarts,deep.recovery,downshifts,deep.open_count);
    line(out,"read_attempt_errors=%u\nwrite_attempt_errors=%u\nirq_errors=%u\n"
             "last_error_bits=0x%04x\nbounce_commands=%u\n",
        deep.read_errors,deep.write_errors,deep.irq,deep.irq_last,deep.bounce);
    // Avoid touching controller registers after handover to the stock driver.
    if (custom_driver && !sd_sdmmc.clock_stopped && sd_storage.initialized) {
        u32 src=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
        u32 pll=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
        u32 clk=sd_sdmmc.regs->clkcon, ctl=sd_sdmmc.regs->hostctl2;
        u32 div=((clk>>8)&255) | ((clk&0xc0)<<2);
        line(out,"source=0x%08x\npll=0x%08x\npll_lock=%u\nclkcon=0x%04x\n"
                 "hostctl2=0x%04x\nhost_mode=%u\ncard_div=%u\nclock_enabled=%u\n"
                 "configured_khz=%u\nlive_tap=%u\n",
            src,pll,!!(pll&PLLCX_BASE_LOCK),clk,ctl,ctl&7,div?div*2:1,
            !!(clk&SDHCI_CLOCK_CARD_EN),sd_sdmmc.divisor,(sd_sdmmc.regs->venclkctl>>16)&255);
    } else line(out,"live_registers=unavailable\n");
#ifdef EMUMMC_DDR200_V2
    v2_dump(out);
#ifdef EMUMMC_DDR200_V3
    v3_dump(out);
#ifdef EMUMMC_DDR200_V4
    line(out,"probe=%u\ntx_166=%u\nlarge_166=%u\nrounds=%u\nwin200=%u\nwin166=%u\ntune_stop=%u\n",
        deep.probe,deep.tx166,deep.large166,deep.rounds,deep.win_fast,deep.win_slow,deep.tune_stop);
#ifdef EMUMMC_DDR200_V5
    line(out,"retry200=%u\nfirst_win=%u\ncard_drv=%u\nhost_drv=%u\ndrive=%u\ntrim=%u\nmariko=%u\ndrift=%u\nchecked=%u\n",
        deep.retrain,deep.initial_win,deep.card_drv,deep.host_drv,deep.drive,deep.trim,deep.chip,deep.drift,deep.checked);
#endif
#ifdef EMUMMC_DDR200_V6
#ifdef EMUMMC_DDR200_V7
#ifdef EMUMMC_DDR200_V8
#ifdef EMUMMC_DDR200_V9
    line(out,"pad_restore=%u\npad_status=%08x\npad_cfg=%08x\n",
        deep.pad_restore,deep.pad_status,deep.pad_cfg);
#endif
#ifdef EMUMMC_WAKE166
#ifdef EMUMMC_IDLE166
    line(out,"idle_build=3\nparks=%u\nreturns=%u\npark_skip=%u\nidle_error=%u\n",
         deep.parks,deep.returns,deep.skips,deep.idle_error);
#endif
    line(out,"wake_build=1\ninplace=%u\nresume_seen=%u\nresume_ok=%u\nresume_reason=%u\nresume_src=0x%08x\nresume_tap=%u\n",
         deep.inplace,deep.resume_seen,deep.resume_ok,deep.resume_reason,deep.resume_source,deep.resume_tap);
#endif
    line(out,"cal=%u,%u,%08x,%u\ncompare_ok=%u\ncompare_err=%u\nphy_count=%u\n",
        deep.train_cal[0],deep.train_cal[1],deep.train_cal[2],deep.train_cal[3],
        deep.compare_ok,deep.compare_err,deep.phy_count);
    for (unsigned j=0;j<deep.phy_count;j++) {
        line(out,"tap%u=%u,%u,%u\nphy%u=",j,deep.samples[j],deep.pre_bad[j],deep.post_bad[j],j);
        for (unsigned k=0;k<12;k++) line(out,"%08x",deep.phy[j][k]);
        line(out,"\n");
    }
#endif
    const u8 *pn=sd_storage.cid.prod_name;
    line(out,"mid=%02x\noid=%04x\npnm=%02x%02x%02x%02x%02x\nrev=%x.%x\ndate=%u-%02u\n",
         sd_storage.cid.manfid,sd_storage.cid.oemid,pn[0],pn[1],pn[2],pn[3],pn[4],
         sd_storage.cid.hwrev,sd_storage.cid.fwrev,sd_storage.cid.year,sd_storage.cid.month);
    line(out,"stages=%u\nconfirmed=%u\n",deep.stages,deep.confirmed);
    for (unsigned j=0;j<deep.stages;j++) {
        const u32 *b=deep.bands[j];
        line(out,"width%u=%u\nband%u=%08x%08x%08x%08x\n",j,deep.widths7[j],j,b[3],b[2],b[1],b[0]);
    }
#else
    line(out,"scanned=%u\nconfirmed=%u\nbudget_hit=%u\n",deep.scanned,deep.confirmed,deep.budget_hit);
    for (unsigned d=0;d<4;d++)
        line(out,"width%u=%u,%u,%u\n",d,deep.widths[d][0],deep.widths[d][1],deep.widths[d][2]);
#endif
#endif
#ifndef EMUMMC_DDR200_V8
    for (unsigned i=0;i<deep.rounds;i++) {
        const u32 *m=deep.maps[i];
        line(out,"map%u=%08x%08x%08x%08x\n",i,m[3],m[2],m[1],m[0]);
    }
#endif
#endif
#endif
#endif
#ifndef EMUMMC_DDR200_V8
    line(out,"# init: n ms requested_id ok mode diag window candidate_tap scans passed cmd_fail src hostctl2 clkcon\n");
#endif
    for (unsigned n=0;n<8;n++) {
        event *e=&history[n];
        if (e->n) line(out,"init %u %u %u %u %u 0x%02x %u %u %u %u %u 0x%08x 0x%04x 0x%04x\n",
            e->n,e->ms,e->mode,e->ok,e->speed,e->diag,e->width,e->tap,
            e->scans,e->passes,e->missed,e->src,e->ctl,e->clk);
    }
#ifndef EMUMMC_DDR200_V8
    line(out,"# io: name sectors_512 service_us calls failures (large >=128KiB is a subset)\n");
#endif
    for (unsigned i=0;i<12;i++) {
        metric *m=&totals[i];
        line(out,"io %s %llu %llu %llu %llu\n", names[i],
            (unsigned long long)m->sectors,(unsigned long long)m->us,
            (unsigned long long)m->calls,(unsigned long long)m->failures);
    }
#ifdef EMUMMC_CONTROL
    line(out,"END LAB1 %c\n",'A'+f);
#elif defined(EMUMMC_FIXED_DDR166)
    line(out,"END DDR166 %c\n",'A'+f);
#else
    line(out,"END DDR200 %c\n",'A'+f);
#endif
    if (used<SIZE) {
        memset(out+used,' ',SIZE-used);
        out[SIZE-1]='\n';
        ready[f]=true;
    }
}

#ifdef EMUMMC_DDR_PANEL
#ifdef EMUMMC_CONTROL
static void trace_finish(void) {}
#endif
#include "panel166.inc"
#endif

void deep_report(void *buf, u64 length, u32 sector, u32 count)
{
    if (!buf || !count || length < (u64)count*512) return;
#ifdef EMUMMC_DDR_PANEL
    if (panel_sector && panel_sector>=sector && panel_sector-sector<count) {
        char *page=(char*)buf+(u64)(panel_sector-sector)*512;
        if (!memcmp(page,panel_marker,512)) panel_read(page);
    }
    if (diag_sector && diag_sector>=sector && diag_sector-sector<count) {
        char *page=(char*)buf+(u64)(diag_sector-sector)*512;
        if (!memcmp(page,diag_marker,512)) diag_read(page);
    }
#endif
}
#endif
