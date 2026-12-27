// SPDX-License-Identifier: GPL-2.0-only
#include "deep.h"
#include "emummc.h"
#include "../nx/svc.h"
#include "../soc/clock.h"
#include "../soc/t210.h"
#include "ring.h"
extern sdmmc_t sd_sdmmc;
extern sdmmc_storage_t sd_storage;
extern Result rec_connect(Handle *,const char *);
extern void rec_sleep(u64);
static unsigned char worker_stack[4096] __attribute__((aligned(64)));
static u64 boot;

// Raw events from the existing SD lock. Never call FS, IPC or USB here.
void rec_push(unsigned kind,unsigned arg){
    u64 us=get_tmr_us();
    Row r={.lo=(u32)us,.hi=(u32)(us>>32),.kind=kind,.arg=arg};
    // Tuning runs under the SD lock. Capture the negotiated protocol only.
    // The error path must not issue any additional MMIO reads.
    if(kind==EV_TUNE_FAIL) r.mode=sd_storage.csd.busspeed;
    // Lifecycle callbacks may run outside the SD lock.
    if((kind==EV_INIT && arg>=19) || (kind>=EV_FS_READ && kind<=EV_STATUS && kind!=EV_ABORT) ||
        kind==EV_EYE || kind==EV_CHECK || kind==EV_END || kind==EV_TUNE_RC || kind==EV_RESTORE || kind==EV_SKIP) {
        sdmmc_t *h=&sd_sdmmc;
        r.mode=sd_storage.csd.busspeed;
        r.flags=(deep.parked!=0)|((deep.check_pending166!=0)<<1)|((deep.resume_reason&15)<<4)|
            ((deep.phase166&15)<<8)|((deep.io_stage&15)<<12)|((deep.first_fault166&65535u)<<16);
        if(h->regs && !h->clock_stopped && clock_sdmmc_is_not_reset_and_enabled(SDMMC_1)) {
            r.flags|=4|((h->regs->hostctl & 0x18u)?8u:0u);
            r.src=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
            r.hc_clk=((u32)h->regs->hostctl2<<16)|h->regs->clkcon;
            r.ven=h->regs->venclkctl;r.lines=h->regs->prnsts;
            r.power_irq=((u32)h->regs->errintsts<<16)|((u32)h->regs->swrst<<8)|h->regs->pwrcon;
        }
    }
    put_record(&r);
    // Extra context only on rejection, never on the ordinary transfer path.
    if(kind==EV_GUARD || kind==EV_DATA_FAIL || kind==EV_SKIP || (kind==EV_PARK && arg)){
        sdmmc_t *h=&sd_sdmmc;
        Row ctx={.lo=r.lo,.hi=r.hi,.mode=r.mode,.kind=EV_CLOCK,
            .arg=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE)};
        put_record(&ctx);
        ctx.kind=EV_EXPECT;
        ctx.arg=(deep.tap&255)|((deep.trim&31)<<8)|((deep.drive&3)<<13)|
            ((deep.confirmed&255)<<16)|((!!h->clock_stopped)<<24)|((!!h->card_clock_enabled)<<25)|
            ((!!sd_storage.initialized)<<26)|((!!sd_storage.is_low_voltage)<<27)|
            ((!!sd_storage.rca)<<28)|((h->divisor==166400u)<<29);
        put_record(&ctx);
    }
}
#include "../nx/counter.h"
#include "sched30.inc"
#include "worker.inc"
