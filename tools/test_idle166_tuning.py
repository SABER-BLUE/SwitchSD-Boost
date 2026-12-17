"""Exercise the DDR166 production clock selector, training and promotion using fake registers."""
from pathlib import Path
import subprocess as sp, tempfile

s=Path(__file__).resolve().parents[1]/'emummc/source'
def part(path,a,b):
    text=(s/path).read_text()
    return text[text.index(a):text.index(b,text.index(a))]
base=(Path(__file__).parent/'test_ddr200.py').read_text()
g={'__file__':str(Path(__file__).parent/'test_ddr200.py')}
exec(base.split('with tempfile.TemporaryDirectory()')[0],g)
code=g['code']
decl=code[:code.index('static int failed_tap;')].replace('regs_t *regs;', 'regs_t *regs; u32 clock_stopped,card_clock_enabled,id,divisor,t210b01;')
decl=decl.replace('u32 clkcon,','u32 pwrcon,prnsts,autocalcfg,autocalsts,sdmemcmppadctl,veniotrimctl,vendllcalcfg,vendllcalcfgsts,capareg_1,clkcon,')
clk=code[code.index('enum { SDMMC_1'):code.index('typedef int sdmmc_storage_t')]
nx=code[code.index('typedef int sdmmc_storage_t'):code.index('int main(void)')]
nx=nx.replace("calls++; last=type;", """calls++; last=type;
    if(type==SDHCI_TIMING_UHS_DDR200 && test==16) {
        unsigned order[]={0,2,3,1};
        assert(deep.retrain<4 && deep.requested==order[deep.retrain]);
        deep.tune_stop=4;deep.card_drv=deep.host_drv=15;
        return 0;
    }""")
train=part('emmc/sdmmc_driver.c','typedef struct _sdmmc_manual','int sdmmc_tuning_execute(')
code='#define EMUMMC_IDLE166\n#define SDHCI_DATA_0_LVL_MASK 0x100000\n#define EMUMMC_WAKE166\n#define EMUMMC_FIXED_DDR166\n#define EMUMMC_DDR200_V8\n#define EMUMMC_DDR200_V7\n#define EMUMMC_DDR200_V6\n#define EMUMMC_DDR200_V5\n#define EMUMMC_DDR200_V4\n#define EMUMMC_DDR200_V2\n#include <string.h>\n'+decl+clk+r'''
typedef uint16_t u16;
''' + part('soc/clock.c','void clock_sdmmc_get_card_clock_div','int clock_sdmmc_is_not_reset_and_enabled') + r'''
static struct {u32 parked,parks,returns,skips,idle_error,resume_reason,resume_ok,resume_source,resume_tap,resume_seen,inplace,compare_ok,compare_err,maps[4][4],rounds,win_fast,win_slow,tune_stop,scans,missed,passes,window,tap,retrain,initial_win,trim,chip,card_drv,host_drv,drive,drift,checked,requested,widths[4][3],scanned,confirmed,budget_hit;u64 search_start;u32 stages,widths7[3],bands[3][4],phy[3][12],samples[3],pre_bad[3],post_bad[3],phy_count,train_cal[4],cal_runs,cal_timeouts,cal_status,cal_failed;} deep;
#define APB_MISC(x) 0x808000
static unsigned test;
static int _sdmmc_wait_cmd_data_inhibit(sdmmc_t *h,bool data){return test!=14;}
#define SDMMC_POWER_1_8 1
static int sdmmc_setup_clock(sdmmc_t *h,unsigned mode) {
    u32 freq;
    u16 div;
    clock_sdmmc_get_card_clock_div(&freq,&div,mode);
    if (!clock_sdmmc_config_clock_source(&freq,h->id,freq))return 0;
    h->divisor=freq/div; if(h->card_clock_enabled){h->regs->hostctl2=12;h->regs->clkcon=0x107;}
    return 1;
}
static void _sdmmc_commit_changes(sdmmc_t *h) {}
static int _sdmmc_tuning_execute_once(sdmmc_t *h, int cmd, u32 tap) {
    assert(cmd==19 && h->divisor==166400 && hw[1]==0xe0000004);
    sdmmc_t *sdmmc=h;
    h->regs->venclkctl=(h->regs->venclkctl&0xff00ffff)|((u32)tap<<16);
    if (test==17 && tap==19) h->regs->venclkctl^=1u<<16;
'''+part('emmc/sdmmc_driver.c','if (sdmmc->id==SDMMC_1 && cmd==MMC_SEND_TUNING_BLOCK','\n#endif')+r'''
    if(test==18 && tap==37) h->regs->venclkctl^=1u<<16;
    u32 min=37, width=9;
    if (test==1 && deep.rounds<2) width=6;
    if(test==8)width=4;
    if (test==11) width=deep.stages==1?3:12;
    if (test==12 && deep.scans>=1024) min+=4;
    if (test==13) {min=33;width=20;}
    if (test==2) width=7;
    if (test==3 && deep.rounds==1) min=39;
    if (test==4) ticks+=5000;
    if (test==5 && tap==5) h->regs->hostctl2 &= ~SDHCI_CTRL_EXEC_TUNING;
    if (tap>=min && tap<min+width) h->regs->hostctl2|=SDHCI_CTRL_TUNED_CLK;
    else h->regs->hostctl2&=~SDHCI_CTRL_TUNED_CLK;
    return !(test==6 && tap==41);
}
#define EMUMMC_DDR200_DEEP
'''+train+r'''
#undef EMUMMC_DDR200_DEEP
typedef unsigned char u8;
typedef struct {sdmmc_t *sdmmc; struct {u32 busspeed;} csd;u32 initialized,rca,is_low_voltage;} card_t;
#define sdmmc_storage_t card_t
enum {SD_SWITCH_CHECK,SD_SWITCH_SET};
static int switches, reject;
static int _sd_storage_switch(card_t *s,u8 *b,int mode,int group,int type){
    assert(group==2 && mode==switches++);
    b[15]=type;
    return !reject;
}
static int clock_sdmmc_is_not_reset_and_enabled(int id){return 1;}
'''+part('emmc/sdmmc.c','static int v5_setup_drive','\n#endif\n\nstatic int _sd_storage_enable_ddr200')+r'''

#define SDHCI_POWER_ON 1
#define SDHCI_POWER_180 10
#define SDHCI_CMD_INHIBIT 1
#define SDHCI_DATA_INHIBIT 2
#define SDHCI_DOING_READ 512
#define SDHCI_DOING_WRITE 256
#define SDMMC_POWER_SAVE_DISABLE 0
#define SDMMC_POWER_SAVE_ENABLE 1
#define EMUMMC_DDR200_DIAG_TRIED 1
static int status,answer,g_emummc_ddr200_diag;
#define sdmmc_get_sd_inserted() 1
#define sdmmc_get_bus_width(h) SDMMC_BUS_WIDTH_4
#define _sdmmc_storage_check_status(s) (status-->0)
#define sdmmc_tuning_execute(h,m,c) _sdmmc_tuning_execute_ddr200(h)
static void sdmmc_card_clock_powersave(sdmmc_t*h,int mode){if(!mode)h->regs->clkcon|=4;}
static int _sd_storage_enable_ddr200(card_t*s,u8*b){return answer;}
#include "wake166.inc"
'''+part('emmc/sdmmc.c','int wake166_promote(', '\n#endif')+r'''
static int guard(card_t *storage) {
'''+part('emmc/sdmmc.c','// Refuse a data command','\n#endif\n\tu32 tmp')+r'''
    return 1;
}
#undef sdmmc_storage_t
typedef struct {u32 device_addr_buffer_size;void *device_addr_buffer,*device_addr_buffer_masked;} sdmmc_dma_buffer_t;
static struct parent {sdmmc_dma_buffer_t dmaBuffers[3];} parent;
static struct accessor {struct parent *parent;} accessor={&parent}, *_current_accessor=&accessor;
typedef struct {u32 initialized,sec_cnt;struct {u32 busspeed;} csd;} disk;
#define sdmmc_storage_t disk
static unsigned transfers,short_read;
static int _sdmmc_storage_readwrite_ex(disk *d,u32 *got,u32 lba,u32 n,void *buf,u32 wr) {
    assert(!wr && lba+n<=d->sec_cnt);
    transfers++;
    *got=n-short_read;
    for(unsigned k=0;k<n;k++)memset((char*)buf+512*k,(lba+k)&255,512);
    return 1;
}
'''+part('emmc/sdmmc.c','bool v4_probe','\n#endif\n\nint sdmmc_storage_end')+r'''
#undef sdmmc_storage_t
#undef EMUMMC_WAKE166
bool nx_sd_initialize(bool);
'''+nx+r'''
int main(void){
    disk card8={1,4096,{104}};
    u8 before[8192],after[8192];
    parent.dmaBuffers[0]=(sdmmc_dma_buffer_t){512,before,before};
    assert(v4_probe(&card8,before)&&transfers==16);
    card8.csd.busspeed=166;
    assert(!v4_probe(&card8,after)&&transfers==16);
    parent.dmaBuffers[1]=(sdmmc_dma_buffer_t){4096,after,after};
    assert(v4_probe(&card8,after)&&transfers==25&&!memcmp(before,after,8192));
    short_read=1;
    assert(!v4_probe(&card8,after));
    hw[0]=0x58003402;
    for(test=0;test<=20;test++){
        memset(&deep,0,sizeof(deep));
        regs_t r={.venclkctl=((test==9||test>=11)?14u:2u)<<24,.clkcon=0x107,.hostctl2=0x300c};
        sdmmc_t h={.regs=&r};
        assert(sdmmc_setup_clock(&h,SDHCI_TIMING_UHS_DDR166));
        assert(h.divisor==166400 && hw[1]==0xe0000004);
        if(test==7) hw[1]=0;
        if(test==9){h.t210b01=1;}
        if(test>=11)h.t210b01=1;
        deep.cal_runs=test==19?0:1;
        deep.cal_failed=test==20;
        if(test==15)ticks=3000001;
        deep.search_start=test==15?0:ticks;
        if(test==10)r.venclkctl=0;
        int success=_sdmmc_tuning_execute_ddr200(&h);
        switch(test){
        case 0: assert(success && deep.win_slow==9 && deep.rounds==4 && deep.tap==41);break;
        case 1: case 2: case 3: case 8:
            assert(!success && deep.tune_stop==4 && deep.win_slow==(test==1?6:test==8?4:7));
            assert(deep.rounds==4 && hw[1]==0xe0000004 && h.divisor==166400);break;
        case 6: assert(!success && deep.tune_stop==6);break;
        case 9: assert(success && deep.confirmed==9 && deep.trim==14);break;
        case 11:assert(!success && deep.tune_stop==4 && deep.stages==3 && !deep.confirmed && deep.trim==14 && deep.scans==1536 && deep.win_slow==3);break;
        case 12:assert(!success && deep.tune_stop==9 && !deep.confirmed);break;
        case 13:assert(success && deep.confirmed==20 && deep.tap==42 && deep.initial_win==20 && deep.win_fast==0 && deep.win_slow==20 && deep.stages==3 && h.divisor==166400);break;
        case 14:assert(!success && deep.tune_stop==1);break;
        case 15:assert(!success && deep.tune_stop==8);break;
        case 16: assert(success && deep.phy_count==3 && deep.phy[1][0]==0xe0000004 && deep.phy[2][6]==0x808000);break;
        case 17: assert(!success && deep.tune_stop==10 && deep.pre_bad[0]==4);break;
        case 18: assert(!success && deep.tune_stop==10 && !deep.pre_bad[2] && deep.post_bad[2]==4);break;
        case 19: case 20: assert(!success && deep.tune_stop==11);break;
        case 10: assert(!success && deep.tune_stop==5);break;
        case 4: case 5: assert(!success && deep.tune_stop==2);break;
        case 7: assert(!success && deep.tune_stop==1);break;
        }
        hw[1]=0xe0000004;
        assert(!(r.hostctl2 & SDHCI_CTRL_EXEC_TUNING));
    }
    regs_t reg={.capareg_1=32,.hostctl2=12,.clkcon=0x107,.venclkctl=0x02290000};
    sdmmc_t host={.regs=&reg,.divisor=166400};
    card_t card={.sdmmc=&host,.csd.busspeed=166};
    u8 buf[64]={[9]=3};
    deep.retrain=1;
    assert(v5_setup_drive(&card,buf)&&!switches&&!deep.drive);
    deep.requested=2;
    assert(!v5_setup_drive(&card,buf)&&!switches);
    buf[9]=7;reject=1;
    assert(!v5_setup_drive(&card,buf));
    reject=switches=0;
    assert(v5_setup_drive(&card,buf)&&switches==2&&deep.drive==2);
    deep.tap=41;deep.trim=2;
    assert(guard(&card)&&deep.checked==1);
    reg.venclkctl^=1<<16;assert(!guard(&card));reg.venclkctl^=1<<16;
    hw[0]=0x58006804;assert(guard(&card));
    hw[0]++;assert(!guard(&card));hw[0]--;
    hw[1]++;assert(!guard(&card));hw[1]--;
    reg.hostctl2=12;assert(!guard(&card)&&deep.drift==4);
    reg.hostctl2=44;hw[1]=0xe0000003;assert(!guard(&card));
    hw[1]=0xe0000004;card.csd.busspeed=200;assert(!guard(&card));
    memset(&deep,0,sizeof(deep));
    deep.confirmed=20;deep.compare_ok=4;deep.trim=2;deep.cal_runs=1;
    host.card_clock_enabled=1;reg.venclkctl=0x02290000;reg.clkcon=3;reg.hostctl2=11;reg.pwrcon=11;
    card.csd.busspeed=104;card.initialized=card.rca=card.is_low_voltage=1;
    test=13; hw[0]=0x58003402;hw[1]=0x60000000;
    assert(!wake166_promote(&card)&&deep.inplace==1);
    status=10;assert(!wake166_promote(&card)&&deep.inplace==3);
    answer=-1;assert(wake166_promote(&card)==-1 && deep.inplace==4);
    answer=1;assert(wake166_promote(&card)==1 && deep.inplace==2);
    card.csd.busspeed=166;
    reg.prnsts=1;assert(!wake166_ready(&card)&&!deep.resume_seen);reg.prnsts=0;
    hw[1]=0;assert(!wake166_ready(&card));
    for(int i=1;i<=2;i++){
        hw[1]=0x60000000;reg.clkcon=3;reg.hostctl2=11;
        assert(wake166_ready(&card)&&deep.resume_ok==i&&deep.scans==1536);
        reg.clkcon=0x103;assert(guard(&card));
        reg.prnsts=0;idle166_park(&card);assert(!deep.parked);
        reg.prnsts=0x100001;idle166_park(&card);assert(!deep.parked);
        reg.prnsts=0x100000;
        for(int j=0;j<1000;j++) {
            reg.clkcon=0x107;
            idle166_park(&card);
            assert(deep.parked&&hw[1]==0x60000000&&reg.clkcon==0x103);
            idle166_park(&card);
            assert(!guard(&card));
            assert(wake166_ready(&card)&&guard(&card)&&!deep.parked&&hw[1]==0xe0000004);
        }
        assert(deep.returns==i*1000&&deep.resume_seen==i);
        idle166_park(&card);assert(deep.parked);
        hw[1]=0;assert(!wake166_ready(&card));hw[1]=0x60000000;
        if(i==2){
            reg.venclkctl^=1<<16;assert(!wake166_ready(&card)&&deep.idle_error==2);
            reg.venclkctl^=1<<16;deep.idle_error=0;
        }
    }
    hw[1]=0x60000000;reg.clkcon=3;reg.hostctl2=11;
    status=0;assert(!wake166_ready(&card)&&deep.resume_reason==1);
    status=10;assert(!wake166_ready(&card));
    deep.resume_reason=0;test=8;
    assert(!wake166_ready(&card)&&deep.resume_reason==3);
    test=0;deep.tune_stop=1;
    target=SDHCI_TIMING_UHS_SDR104;
    assert(nx_sd_initialize(false)&&calls==1&&last==target);
    target=SDHCI_TIMING_UHS_DDR200;
    assert(nx_sd_promote() && calls==2 && last==target);
    target=SDHCI_TIMING_UHS_SDR104;
    assert(nx_sd_initialize(true)&&calls==3&&last==target);
    assert(nx_sd_promote() && calls==5 && last==target);
    test=16;
    assert(nx_sd_promote() && calls==7 && last==target && deep.retrain==0);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'train'
    sp.run(['cc','-I',s/'emmc','-Wall','-Werror','-std=c11','-fsanitize=undefined','-x','c','-','-o',exe],input=code,text=True,check=True)
    sp.run([exe],check=True,timeout=5)
print('2000 idle clock roundtrips, Wake166 restore and refusal, DDR166 clock, 21 scan scenarios, delayed DDR and SDR fallback PASS')
