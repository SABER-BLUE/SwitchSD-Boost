"""Host regression tests. Run with python3 tools/test_ddr200.py and a C compiler."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / 'emummc/source'
driver = (src/'emmc/sdmmc_driver.c').read_text()
header = (src/'emmc/sdmmc_driver.h').read_text()
clock = (src/'soc/clock.c').read_text()
sd = (src/'emmc/nx_sd.c').read_text()
modes = (src/'emmc/nx_sd.h').read_text()

def section(text, first, last):
    start = text.index(first)
    return text[start:text.index(last, start)]

code = r'''
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
typedef uint32_t u32;
typedef uint64_t u64;
#define BIT(i) (1u << (i))
typedef struct {u32 clkcon,ventunctl0,ventunctl1,venclkctl,hostctl2;} regs_t;
typedef struct {regs_t *regs;} sdmmc_t;
#define TEGRA_MMC_VNDR_TUN_CTRL0_TAP_VAL_UPDATED_BY_HW 1
#define MMC_SEND_TUNING_BLOCK 19
''' + '\n'.join(line for line in header.splitlines() if line.startswith((
    '#define SDHCI_TIMING_', '#define SDMMC_BUS_WIDTH_', '#define SDMMC_SAMPLE_WIN',
    '#define SDHCI_CTRL_EXEC_TUNING ', '#define SDHCI_CTRL_TUNED_CLK ',
    '#define SDHCI_CLOCK_CARD_EN '))) + r'''
static int failed_tap;
static int _sdmmc_tuning_execute_once(sdmmc_t *s, int cmd, int i) {
    s->regs->hostctl2 = SDHCI_CTRL_EXEC_TUNING | (i >= 120 ? SDHCI_CTRL_TUNED_CLK : 0);
    return i != failed_tap;
}
''' + section(driver, 'typedef struct _sdmmc_manual', 'int sdmmc_tuning_execute(') + r'''
enum { SDMMC_1, SDMMC_2, SDMMC_3, SDMMC_4 };
enum { CLK_RST_CONTROLLER_PLLC4_BASE, CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1,
 CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC2, CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC3,
 CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC4 };
#define PLLCX_BASE_ENABLE BIT(30)
#define PLLCX_BASE_REF_DIS BIT(29)
#define PLLCX_BASE_LOCK BIT(27)
#define PLLC4_BASE_IDDQ BIT(18)
static u32 hw[5], ticks, lock_at;
#define CLOCK(i) hw[i]
static u64 get_tmr_us(void) {
    ticks++;
    if (ticks == lock_at) hw[0] |= PLLCX_BASE_LOCK;
    return ticks;
}
static void usleep(int n) {}
static void msleep(int n) {}
static int enabled = 1;
static int _clock_sdmmc_is_enabled(int id) {return enabled;}
static void _clock_sdmmc_clear_enable(int id) {enabled=0;}
static void _clock_sdmmc_set_enable(int id) {enabled=1;}
static int _clock_sdmmc_is_reset(int id) {return 0;}
''' + section(clock,'static int _clock_enable_pllc4', '#define L_SWR') + section(
    clock,'typedef struct _clock_sdmmc_t','void clock_sdmmc_get_card_clock_div') + r'''
typedef int sdmmc_storage_t;
sdmmc_storage_t sd_storage;
sdmmc_t sd_sdmmc;
static int calls, powered_off, target, last;
static int sdmmc_storage_end(int *s) {return 0;}
static void sdmmc_end(sdmmc_t *s) {powered_off++;}
static int sdmmc_storage_init_sd(int *s, sdmmc_t *d, int width, int type) {
    calls++; last=type; return type==target;
}
''' + section(modes,'enum','u32  nx_sd_get_mode') + sd[sd.index('static u32  sd_mode'):] + r'''
int main(void) {
    regs_t regs={0};
    sdmmc_t s={&regs};
    for (int a=0;a<128;a++) for (int b=a;b<128;b++) {
        sdmmc_manual_tuning_t t={.num_iter=128};
        for (int i=a;i<=b;i++) t.result[i/32]|=BIT(i%32);
        int ok=_sdmmc_manual_tuning_set_tap(&s,&t);
        assert(ok==(b-a+1>=8));
        if (ok) assert((regs.venclkctl>>16)==(a+b)/2);
    }
    sdmmc_manual_tuning_t multi={.num_iter=128,.result={255,0,0,0xff800000u}};
    assert(_sdmmc_manual_tuning_set_tap(&s,&multi) && (regs.venclkctl>>16)==123);
    failed_tap=124; assert(!_sdmmc_tuning_execute_ddr200(&s));
    failed_tap=-1; assert(_sdmmc_tuning_execute_ddr200(&s));
    u32 freq=0;
    assert(!clock_sdmmc_config_clock_source(&freq,0,400000));
    assert(ticks==10001 && enabled && !hw[1] && !_clock_sdmmc_table[0].clock);
    assert(!clock_sdmmc_config_clock_source(&freq,0,200000));
    assert(clock_sdmmc_config_clock_source(&freq,0,164000) && freq==163200);
#ifdef EMUMMC_DDR200_V2
    hw[0]=0x58003402;
    assert(_clock_enable_pllc4() && hw[0]==0x58003402);
    hw[0]=0x48006804;
    assert(_clock_enable_pllc4() && hw[0]==0x48006804);
    hw[0]=0x48006803;
    assert(!_clock_enable_pllc4() && hw[0]==0x48006803);
    hw[0]=0x50003402;
    assert(!_clock_enable_pllc4() && hw[0]==0x50003402);
    hw[0]=0;
#endif
    lock_at=ticks+5;
    assert(clock_sdmmc_config_clock_source(&freq,0,400000) && freq==399360);
    assert(enabled && hw[1]==((7u<<29)|3));
    hw[0] &= ~PLLCX_BASE_LOCK;
    assert(!clock_sdmmc_config_clock_source(&freq,0,400000));
    target=SDHCI_TIMING_UHS_DDR200;
    assert(nx_sd_initialize(false) && calls==1);
    assert(nx_sd_initialize(true) && calls==2);
    target=SDHCI_TIMING_UHS_SDR104;
#ifdef EMUMMC_DDR200_FORCE_ONLY
    assert(!nx_sd_init_retry(true) && calls==2 && sd_mode==SD_UHS_DDR200);
    assert(!nx_sd_initialize(false) && last==SDHCI_TIMING_UHS_DDR200);
#else
    assert(nx_sd_init_retry(true) && last==target && powered_off==2);
    sd_mode=SD_UHS_DDR200; target=SDHCI_TIMING_UHS_SDR82;
    assert(nx_sd_initialize(false) && last==target);
    target=-1;
    assert(!nx_sd_initialize(false) && sd_mode==SD_INIT_FAIL);
    assert(!nx_sd_init_retry(true) && sd_mode==SD_INIT_FAIL);
#endif
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/'test'
    for variant in ('main', 'force', 'v2'):
        flags = ['-DEMUMMC_DDR200_FORCE_ONLY'] if variant=='force' else []
        if variant=='v2':
            flags.append('-DEMUMMC_DDR200_V2')
        subprocess.run(['cc','-std=c11','-O2','-Wall','-Werror',*flags,'-x','c','-','-o',exe],
                       input=code, text=True, check=True)
        subprocess.run([exe], timeout=5, check=True)
        print(variant, 'PASS: 8256 windows, multiple windows, stale tap, PLL, retries')

