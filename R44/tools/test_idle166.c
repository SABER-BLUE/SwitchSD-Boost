// Compile with cc -I emummc/source/emuMMC tools/test_idle166.c -o test
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#define EMUMMC_DDR200_DEEP
#define DEEP_TEST
#define EMUMMC_DDR200_V2
#define EMUMMC_DDR200_V3
#define EMUMMC_FIXED_DDR166
#define EMUMMC_WAKE166
#define EMUMMC_IDLE166
#define EMUMMC_DDR200_V8
#define EMUMMC_DDR200_V7
#define EMUMMC_DDR200_V6
#define EMUMMC_DDR200_V5
#define EMUMMC_DDR200_V4
#include "deep.h"
typedef struct { unsigned f, sect, pos; } FIL;
typedef int FATFS;
#define FA_READ 1
#define FR_OK 0
#define f_size(f) 512
#define PLLCX_BASE_LOCK (1U<<27)
#define SDHCI_CLOCK_CARD_EN 4
#define CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1 0
#define CLK_RST_CONTROLLER_PLLC4_BASE 1
static u32 mmio[]={0xe0000004,0x48006804};
#define CLOCK(x) mmio[x]
static struct regs {unsigned swrst,clkcon,hostctl,hostctl2,venclkctl,prnsts,pwrcon,autocalcfg,autocalsts,ventunctl0,ventunsts0,ventunsts1,
    errintsts,norintsts,venerrintsts,norintstsen,ventunctl1,sdmemcmppadctl,veniotrimctl,vendllcalcfg,vendllcalcfgsts;} r={.clkcon=0x107,.hostctl2=0x308c,.venclkctl=40<<16,.prnsts=0x100000,.pwrcon=11};
typedef struct {struct regs *regs;u32 clock_stopped,divisor,id,card_clock_enabled,powersave_enabled,t210b01;} sdmmc_t;
static sdmmc_t sd_sdmmc={&r,0,199680,0,1};
typedef struct {struct {u32 busspeed;} csd; int initialized;u32 sec_cnt;u8 raw_cid[16];struct {u8 prod_name[5];u32 manfid,oemid,hwrev,fwrev,year,month;} cid;sdmmc_t *sdmmc;u32 rca,is_low_voltage;} sdmmc_storage_t;
static sdmmc_storage_t sd_storage={.csd={200},.initialized=1,.sec_cnt=123456,.raw_cid={42},.sdmmc=&sd_sdmmc,.rca=1,.is_low_voltage=1};
static u32 g_emummc_ddr200_diag=255;
static bool custom_driver=true;
static u64 ticks=1000;
static u64 get_tmr_us(void) { return ++ticks; }
static int f_mount(FATFS *fs,const char *p,int m){return 0;}
static int f_open(FIL *fp,const char *name,int flag){
    assert(flag==FA_READ);
    fp->f=!strcmp(name,"/S166.CFG")?3:!strcmp(name,"/S166.DIA")?2:!strcmp(name,"/S166.INI"); fp->pos=0; return 0;
}
static char files[4][4096];
static int f_read(FIL *fp,char *dst,unsigned n,unsigned *got) {
    fp->sect=10+fp->f*50+2*(fp->pos/512);
    memcpy(dst,files[fp->f]+fp->pos,n); fp->pos+=n; *got=n; return 0;
}
static int f_close(FIL *fp){return 0;}
static void armDCacheClean(void *buf,size_t n){assert(n==512);}

#define PLLCX_BASE_ENABLE (1U<<30)
#define SDMMC_1 0
#define SDHCI_CMD_INHIBIT 1
#define SDHCI_DATA_INHIBIT 2
#define SDHCI_DOING_WRITE 256
#define SDHCI_DOING_READ 512
#define SDHCI_DATA_0_LVL_MASK 0x100000
static int present=1,powered=1,scenario,cycles,lower,input_level=1;
static int clock_sdmmc_is_not_reset_and_enabled(int id){return powered;}
static int sdmmc_get_sd_power_enabled(void){return input_level;}
static int sdmmc_get_sd_inserted(void){return present;}
static bool nx_sd_promote(void);
static int probes;
static bool v4_probe(void *s,void *buf) {
    probes++;
    if(scenario==79 && probes==3)return false;
    if(scenario==5 && probes==1) return false;
    if (probes==1 || (scenario>=70 && probes==3)) {
#ifdef TEST_LEVEL26
        // Keep the current divider when the mock only toggles CARD_EN.
        r.clkcon|=4;
#else
        r.clkcon=7;
#endif
        r.prnsts=0x100000;
        v2_transfer(1);
        v3_complete(true,scenario!=9);
#ifdef TEST_LEVEL26
        r.clkcon&=~4u;
#else
        r.clkcon=3;
#endif
    }
    memset(buf,(scenario==6 || scenario==22 || scenario==54) && probes==2 ? 1 : scenario==7 && probes>=2 ? 2 : 0,8192);
    if(scenario==75 && probes==2)((char*)buf)[0]=1;
    if(scenario==10 && probes==4)((char*)buf)[8191]=1;
    if(scenario==11 && probes==2)return false;
    return true;
}
static int nx_sd_init_retry(bool cycle);

#define SDHCI_POWER_ON 1
#define SDHCI_POWER_180 10
#define PINMUX_INPUT_ENABLE 64
#define PINMUX_AUX(x) sense_pin
#define GPIO_PORT_E 4
#define GPIO_PIN_4 16
static unsigned sense_pin=64, output=1, wake_dat=0;
static int gpio_driving_high(unsigned port,unsigned mask){return output;}
static void usleep(unsigned n){
#ifdef TEST_WAKE
    if(n==100){
        ticks+=n;
        if(wake_dat==3)r.prnsts=SDHCI_DATA_0_LVL_MASK;
        if(wake_dat==4)present=0;
        if(wake_dat==5)r.swrst=0;
        if(wake_dat==6)r.hostctl2|=0x3000;
        return;
    }
    assert(n==2 || n==1000 || n==4000);
#else
    assert(n==2 && (r.clkcon & 4));
#endif
    ticks+=n;
    if(wake_dat==1) r.prnsts|=SDHCI_DATA_0_LVL_MASK;
    if(wake_dat==2) r.prnsts|=SDHCI_DATA_INHIBIT;
}
#ifdef TEST_WAKE
#define SDMMC_BUS_WIDTH_4 1
#define SDHCI_TIMING_UHS_DDR166 17
#define SDHCI_TIMING_UHS_DDR200 18
#include "../emmc/mmc.h"
#define SDMMC_POWER_SAVE_DISABLE 0
static int status_ok=1, status_checks, tuning, init_fault, resume_fault;
static u32 sdmmc_get_bus_width(sdmmc_t *h){return SDMMC_BUS_WIDTH_4;}
static int clock_sdmmc_config_clock_source(u32 *freq,u32 id,u32 rate){
    assert(id==0 && !(r.clkcon&4));
    if(rate==332800){*freq=332800;mmio[0]=0xe0000004;}
    else{assert(rate==200000);*freq=199680;mmio[0]=0x60000000;}
    return 1;
}
static int _sdmmc_storage_check_status(sdmmc_storage_t *s){status_checks++;return status_ok && !(resume_fault==4 && deep.resume_reason==4);}
#define SDHCI_HOST_VERSION_4_EN 0x1000
#define SDHCI_ADDRESSING_64BIT_EN 0x2000
#define SDHCI_CTRL_DMA_MASK 0x18
#define SDHCI_RESET_ALL 1
#define SDHCI_RESET_CMD 2
#define SDHCI_RESET_DATA 4
static unsigned mock_phase, mock_transient, mock_inject;

static int mock_not_ready, mock_bad_after, mock_status_failures;
static int _sdmmc_storage_get_status(sdmmc_storage_t *s,u32 *response,u32 mask){
    assert(mask==0);
    *response=(4u<<9)|(mock_not_ready ? 0 : R1_READY_FOR_DATA);
    int ok=_sdmmc_storage_check_status(s);
    if(mock_bad_after)r.venclkctl^=1u<<16;
    if(!ok)*response=0;
    if(mock_phase && deep.resume_reason==mock_phase && mock_transient){
        mock_transient--;
        *response=0;
        switch(mock_inject){
            case 1:*response=4u<<9;return 1; // TRAN but not ready
            case 2:*response=0x80000000u;break; // R1 error
            case 3:r.venclkctl^=1u<<16;break;
            case 4:present=0;break;
            case 5:r.swrst=2;break;
            case 6:ticks+=30000;break;
            case 7:r.pwrcon=0;break;
            case 8:r.prnsts=0;break;
            case 9:mmio[0]^=1;break;
            case 10:*response=R1_READY_FOR_DATA|R1_CARD_IS_LOCKED;return 1;
            case 11:r.swrst=SDHCI_RESET_DATA;break;
            case 12:r.swrst=SDHCI_RESET_ALL;break;
            case 13:*response=3u<<9;break; // unexpected R1 state
            case 14:r.swrst=SDHCI_RESET_CMD;*response=(4u<<9)|R1_READY_FOR_DATA;return 1;
            case 15:return 1; // valid R1 zero
            case 16:ticks+=30000;*response=(4u<<9)|R1_READY_FOR_DATA;return 1;
            case 17:ticks+=90000;return 0;
        }
        return 0;
    }
    if(mock_status_failures){mock_status_failures--;*response=0;return 0;}
    return ok;
}
// Real CMD13 classifier, fake response register and command transport.
static u32 status_word;
static int mock_query13(void){
    assert(deep.deadline166 && deep.deadline166>ticks);
    int ok=_sdmmc_storage_get_status(&sd_storage,&status_word,0);
    return ok || status_word;
}
#define sdmmc_cmd_t unsigned
#define sdmmc_init_cmd(c,op,arg,flags,busy) assert((op)==13 && (arg)==(sd_storage.rca<<16))
#define sdmmc_execute_cmd(h,c,req,blk) mock_query13()
#define sdmmc_get_rsp(h,word,size,flags) (*(word)=status_word,1)
#include "../build/status13.inc"
#undef sdmmc_get_rsp
#define SDMMC_RSP_TYPE_1 1
static u32 mock_read_r1=0x900;
static int sdmmc_get_rsp(sdmmc_t *h,u32 *p,u32 n,u32 t){assert(h==&sd_sdmmc && n==4 && t==1);*p=mock_read_r1;return mock_read_r1!=~0u;}
#undef sdmmc_execute_cmd
#undef sdmmc_init_cmd
#undef sdmmc_cmd_t
static int sdmmc_setup_clock(sdmmc_t *h,unsigned timing){
    assert(timing==17);if(resume_fault==2)return 0;r.hostctl2=0x300c;r.clkcon=0x103;mmio[0]=0xe0000004;return 1;
}
static void sdmmc_card_clock_powersave(sdmmc_t *h,int mode){r.clkcon|=4;}
static int sdmmc_tuning_execute(sdmmc_t *h,int timing,int cmd){
    tuning++;
#ifdef R13_TRAIN
    extern int audit_train(void);
    return audit_train();
#else
    deep.confirmed=resume_fault==3?7:10;r.venclkctl=(deep.tap+(resume_fault==5))<<16;return 1;
#endif
}
#ifdef R14_TRAIN
int sdmmc_check_eye14(sdmmc_t *);
#else
static int sdmmc_check_eye14(sdmmc_t *h){return 0;}
#endif
#ifdef TEST_R17_BASELINE
#include "../tests/legacy-wake17.inc"
#else
#include "../emmc/wake166.inc"
#endif
static int nx_sd_initialize(bool cycle){
    assert(cycle);
    if(init_fault==1)return 0;
    int ok=nx_sd_init_retry(true);
    if(init_fault==2)sd_storage.raw_cid[0]^=1;
    if(init_fault==3)sd_storage.sec_cnt--;
    if(init_fault==4)r.hostctl2=12;
    return ok;
}
#endif
#include "deep.c"
static void sdr(void) {
    mmio[0]=0x60000000; mmio[1]=0x58003402;
    r.clkcon=3; r.hostctl2=0x300b; r.venclkctl=35<<16;
}
static void ddr(void) {
    mmio[0]=0xe0000004; mmio[1]=0x58003402;
    r.clkcon=0x107; r.hostctl2=0x308c; r.venclkctl=40<<16;
#ifdef TEST_WAKE
    deep.inplace=2;
#endif
    deep.confirmed=8;deep.tap=40; deep.window=8; g_emummc_ddr200_diag=255;
    sd_storage.csd.busspeed=166;sd_sdmmc.divisor=166400;
}
static int nx_sd_init_retry(bool cycle) {
    assert(cycle); lower++;sdr();sd_storage.csd.busspeed=104;
    g_emummc_ddr200_diag=0;deep_attempt(4,1);return 1;
}
static bool nx_sd_promote(void) {
    cycles++;
#ifdef EMUMMC_CONTROL
    if(scenario>=51 && scenario<=56) {
        if(cycles==1){
            assert(!suite.direct);
            deep.tune_stop=4;deep.ref166=14;
            suite.count=LEG51;
            if(scenario==52)suite.reason=8;
            if(scenario==53)sd_storage.raw_cid[1]++;
            if(scenario==55)ticks+=1700000;
        }else{
            assert(cycles==2 && suite.direct && suite.mid_hash && suite.reason==11);
            deep.tune_stop=0;
            suite.count=CASES51;suite.reason=0;
            if(scenario==56)sd_storage.raw_cid[1]++;
        }
        return nx_sd_init_retry(true);
    }
#endif
#ifdef TEST_TRAIN
    if(scenario>=70){
        extern int mock_train(void);
#ifdef TEST_CACHE29
        extern int cached_mock(void);
        if(!cached_mock()) {
#else
        if(!mock_train()) {
#endif
            if(scenario==76) ticks+=10000001;
            if(scenario==77) sd_storage.raw_cid[0]++;
            deep.missed=deep.scans=deep.passes=0; // as in nx_sd_init_retry
            return nx_sd_init_retry(true);
        }
        deep_attempt(5,1);
        return true;
    }
#endif
    if(scenario==1) return false;
    if(scenario==2) return nx_sd_init_retry(true);
    ddr();
    if (scenario==3) sdr();
    if (scenario==8 || scenario==22) {
#ifdef EMUMMC_CONTROL
        deep.trim=4;
        deep.tap=83;r.venclkctl=(4u<<24)|(83u<<16);
#endif
        mmio[0]=0xe0000003;
        sd_sdmmc.divisor=199680;
        sd_storage.csd.busspeed=200;
    }
    if(scenario==4) sd_storage.raw_cid[0]++;
    deep_attempt(5,1);
    return true;
}
static void baseline(void) {
    memset(&v2,0,sizeof(v2)); memset(history,0,sizeof(history));
    memset(&deep,0,sizeof(deep)); cycles=lower=attempts=downshifts=last_speed=first_speed=0;
    scenario=probes=0; r.prnsts=0x100000; sdr();
    sd_storage.csd.busspeed=104;g_emummc_ddr200_diag=0;sd_sdmmc.divisor=199680;
    deep_attempt(4,1);
    ticks+=536000; deep.power_restarts++; deep_attempt(4,1);
}
static void opened(void) {
    baseline();
    input_level=output=present=powered=1;sense_pin=64;wake_dat=0;r.pwrcon=11;
    v2_open_begin();sdr();v2_open_end(true);deep.open_count++;
}
static void finish_read(void) {
    r.clkcon=7;
    v2_transfer(1);
    v3_complete(true,true);
    r.clkcon=3;
}
static bool step(void) {ticks+=21000;return v2_before_read();}
static void exercise(void) {
    baseline();v2_open_begin();v2_open_end(true);assert(step()&&!cycles);
    baseline();v2_open_begin();sdr();v2_open_end(false);assert(step()&&!cycles);
    opened();finish_read();deep_attempt(5,1);assert(step()&&!cycles&&v3.end==2);
    opened();finish_read();ticks+=15000000;assert(step()&&!cycles&&v3.end==1);
    opened();finish_read();assert(v2_before_read()&&!cycles&&!v3.checks);
    v3_complete(false,true);assert(step()&&!cycles);
    v3_complete(true,false);assert(step()&&!cycles);
    opened();r.prnsts=0;finish_read();assert(!v3.good && v3.post_mask==64);
    r.prnsts=0x100000;assert(step()&&!cycles&&v3.waits==1);
    for (int reason=0;reason<10;reason++) {
        opened();finish_read();
        switch(reason) {
        case 0: input_level=0;break;
        case 1: present=0;break;
        case 2: r.prnsts|=1;break;
        case 3: r.prnsts|=2;break;
        case 4: r.prnsts|=256;break;
        case 5: r.prnsts|=512;break;
        case 6: r.prnsts=0;break;
        case 7: r.clkcon=1;break;
        case 8: r.pwrcon=15;break;
        case 9: mmio[0]=0;break;
        }
        assert(step()&&!cycles&&v3.reason[reason]==1);
    }
    opened();finish_read();wake_dat=2;assert(step()&&!cycles&&v3.reason[3]==1&&r.clkcon==3);
    opened();sense_pin=0;output=0;input_level=0;finish_read();assert(step()&&!cycles);
    opened();sense_pin=0;input_level=0;finish_read();assert(step()&&cycles==1);
    for(int i=1;i<=4;i++){
        opened();scenario=i;finish_read();
        if(i==1||i==4) {
            assert(!step()&&v2_blocked()&&!step());
        } else {
            assert(step()&&v2.state==2&&lower==1&&v2_owns_card());
        }
        assert(cycles==1);
    }
    opened();scenario=9;finish_read();assert(step()&&!cycles&&deep.probe==2);
    opened();scenario=5;finish_read();assert(step()&&!cycles&&deep.probe==1);
    opened();scenario=6;finish_read();assert(step()&&cycles==1&&deep.probe==4&&v2.state==2);
    assert(deep.compare_err==2);
    opened();scenario=10;finish_read();assert(step()&&v2.state==2&&deep.compare_err==3&&deep.compare_ok==2);
    opened();scenario=11;finish_read();assert(step()&&v2.state==2&&deep.compare_err==1);
    opened();scenario=7;finish_read();assert(!step()&&cycles==1&&v2_blocked());
    opened();scenario=8;finish_read();assert(step()&&cycles==1&&deep.probe==4&&v2.state==2);
    assert(deep.tx166==0);
    opened();r.prnsts|=2;
    for(int n=0;n<12;n++)assert(step()&&!cycles);
    r.prnsts=0x100000;finish_read();r.prnsts=0;wake_dat=1;
    assert(step()&&cycles==1&&v2.state==4&&v2.changed==0&&v3.gated==2);
    assert(v3.reason[3]==12&&v3.verified==2&&v3.end==3);
    v2_open_begin();v2_open_end(true);assert(step()&&cycles==1);
    v2_transfer(1);
}
int main(int argc,char **argv) {
    assert(argc==3);
    for(int f=0;f<2;f++){
        FILE *fp=fopen(argv[f+1],"rb"); assert(fp);
        assert(fread(files[f],1,4096,fp)==4096); fclose(fp);
    }
    files[0][20]^=1; files[1][1024]^=1;
    deep_register(false); assert(!valid[0]&&!valid[1]);
    files[0][20]^=1; files[1][1024]^=1;
    deep_register(true); assert(valid[0]&&valid[1]);
    char data[4097]={0}; memcpy(data,files[0],4096);
    deep_report(data,512,11,1); assert(!ready[0]);
    deep_report(data,511,10,1); assert(!ready[0]);
    data[25]^=1; deep_report(data,512,10,1); assert(!ready[0]);
    exercise();
    assert(probes==5);memcpy(sd_storage.cid.prod_name,"ABCDE",5);
    assert(deep.compare_ok==4 && !deep.compare_err);
    deep.phy_count=3;deep.train_cal[0]=2;deep.train_cal[2]=12;
    for(int j=0;j<3;j++){
        deep.samples[j]=512;deep.phy[j][0]=0xe0000004;
        deep.phy[j][1]=0x58003402;deep.phy[j][4]=0x606;deep.phy[j][5]=12;deep.phy[j][6]=0x808000;
    }
    deep.parks=deep.returns=423;deep.inplace=2; deep.stages=3;deep.widths7[0]=deep.widths7[2]=deep.confirmed=8;
    deep.widths7[1]=20;deep.win_slow=8;deep.bands[1][1]=0xfffff;
    deep.bands[0][1]=deep.bands[2][1]=0xff0;deep.scanned=7;deep.widths[0][0]=8;deep.rounds=4;deep.trim=14;deep.chip=1;deep.retrain=0;deep.initial_win=8;deep.checked=100;deep.win_fast=0;
    deep.maps[0][1]=0x1ff0;deep.maps[3][1]=deep.maps[2][1]=deep.maps[1][1]=0x0ff0;
    for(int f=0;f<2;f++) {
        memcpy(data,files[f],4096);
        for(int i=7;i>=0;--i) deep_report(data+512*i,512,10+f*50+2*i,1);
        assert(strstr(data,"pnm=4142434445") && strstr(data,"width1=20"));
        assert(ready[f] && strstr(data,"END DDR166") && strstr(data,"skip_data=12") && strstr(data,"verified=2"));
        if (!f) {
            assert(strstr(data,"path=custom") && strstr(data,"init 2 ") && strstr(data,"live_tap=40"));
            deep.parks+=20;deep.returns+=19;deep.resume_seen=deep.resume_ok=1;ticks+=35000000;deep.checked+=64;
            for(int i=0;i<64;i++)v2_transfer(4096);
            deep_command(false,262144,ticks-999999,1);
            deep_io(true,false,262144,ticks-999999,1);
            deep_io(true,true,8,ticks-100,0);
        } else {
            assert(strstr(data,"init 3 ") && strstr(data,"restore_state=4") && strstr(data,"open_changed=0"));
            assert(strstr(data,"reg pre_open 104") && strstr(data,"reg post_open 104"));
            assert(strstr(data,"large_166=64") && strstr(data,"tx_166=65"));
            assert(strstr(data,"io custom_read 262144 1000000 1 0"));
            assert(strstr(data,"io custom_write 0 101 1 1"));

            assert(strstr(data,"io cmd_large_read 262144 1000000 1 0"));
        }
        assert(strstr(data,"wake_build=1") && strstr(data,f?"resume_ok=1":"resume_ok=0"));
        assert(strstr(data,"tap2=512,0,0") && strstr(data,"compare_ok=4") && used<3500);
        fwrite(data,1,4096,stdout);
    }
    char group[1536]; memset(group,'#',1536);
    memcpy(group+512,files[0],512);
    deep_report(group,1536,9,3);
    assert(!memcmp(group+512,image[0],512));
    for(int i=0;i<512;i++) assert(group[i]=='#' && group[i+1024]=='#');
}

