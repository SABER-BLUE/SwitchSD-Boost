// SPDX-License-Identifier: GPL-2.0-only
#define TEST_WAKE
#define TEST_TRAIN
#include "repeat.c"
#define SDHCI_INT_DATA_AVAIL 32
#define SDHCI_INT_ERROR 0x8000
#define SDHCI_CTRL_EXEC_TUNING 64
#define SDHCI_CTRL_TUNED_CLK 128
#define SDMMC_HW_TAP_TUNING 256
#define TEGRA_MMC_VNDR_TUN_CTRL0_TAP_VAL_UPDATED_BY_HW 1
#define SDMMC_SAMPLE_WIN_SIZE_MIN 8
#define APB_MISC(x) 0
static unsigned cmd_count,fail_at,settled,which_try;
static bool in_sample;
static void train_delay(unsigned n){
    ticks+=n;
    if(n==2 && !(r.clkcon&4))settled++;
}
static void _sdmmc_commit_changes(sdmmc_t *h){
    if(in_sample && scenario==74)r.clkcon|=4;
}
static int _sdmmc_wait_cmd_data_inhibit(sdmmc_t *h,bool dat){
    return scenario!=73 || cmd_count<5;
}
static void _sdmmc_setup_read_small_block(sdmmc_t *h){in_sample=true;}
static void _sdmmc_reset(sdmmc_t *h){}
static void _sdmmc_send_tuning_cmd(sdmmc_t *h,u32 cmd){
    in_sample=false;
    assert(!(r.clkcon&4)&&cmd==19&&settled==cmd_count+1);
    unsigned tap=(r.venclkctl>>16)&255;
    assert(tap==cmd_count%128);
    cmd_count++;
    r.norintsts=SDHCI_INT_DATA_AVAIL;
    r.hostctl2&=~SDHCI_CTRL_TUNED_CLK;
    if(tap>=83&&tap<=96)r.hostctl2|=SDHCI_CTRL_TUNED_CLK;
    if(cmd_count==fail_at && (which_try==1 || scenario==71)){
        r.norintsts=0;
        if(scenario==72){r.errintsts=32;r.norintsts=SDHCI_INT_ERROR;}
    }
}
#define usleep train_delay
#include "build/training.inc"
#undef usleep
int mock_train(void){
    assert(deep.phase166==PH_VERIFY && !deep.tune_stop);
    which_try++;
    cmd_count=settled=0;in_sample=false;
    deep.scans=deep.missed=deep.passes=deep.confirmed=0;
    deep.search_start=ticks;deep.cal_runs=1;
    ddr();deep.confirmed=0;r.venclkctl=14u<<24;
    sd_sdmmc.t210b01=1;sd_sdmmc.powersave_enabled=(scenario==78);
    r.errintsts=r.norintsts=0;
    int ok=train_one(&sd_sdmmc,0);
    if(ok)assert(cmd_count==1536 && deep.confirmed==14 && deep.tap==89 && !deep.missed);
    else assert(deep.tune_stop==6 && deep.missed==1 && !(r.hostctl2&64));
    return ok;
}
static bool again(int type,unsigned fail){
    boot104();up(1);ticks+=3600000000ULL;
    req(2,0);assert(step()&&sd_storage.csd.busspeed==104);
    scenario=type;fail_at=fail;which_try=0;probes=0;
    req(3,1);assert(step()&&v2.armed);finish_read();
    return step();
}
static void retry(void){
    assert(v2.armed&&sd_storage.csd.busspeed==104&&deep.train_retry&&which_try==1);
    assert(step()&&which_try==1); // no fresh SDR transfer
    finish_read();assert(step()&&!v2.armed&&which_try==2);
}
static void pages(void){
    char buf[513]={0};panel_read(buf);assert(fwrite(buf,1,512,stdout)==512);
    diag_read(buf);assert(fwrite(buf,1,512,stdout)==512);
}
int main(void){
    for(unsigned n=1;n<=1536;n++){
        assert(again(70,n)&&cmd_count==n && deep.train_tap==(n-1)%128 && deep.train_pass==(n-1)/128+1);
        retry();
        assert(v2.state==4 && probes==7 && deep.compare_ok==4 && deep.confirmed==14 && !fault166());
    }
    assert(again(71,1536));retry();assert(sd_storage.csd.busspeed==104);
    assert(deep.tune_stop==6&&!deep.missed&&!deep.train_irq);pages();
    for(int i=0;i<100;i++){finish_read();assert(step()&&!v2.armed&&which_try==2);}
    for(int k=72;k<=78;k++){
        bool ok=again(k,120);
        assert(!v2.armed&&which_try==1&&sd_storage.csd.busspeed==104);
        if(k==75||k==77){assert(!ok&&v2.blocked);continue;}
        assert(ok&&!deep.train_retry&&deep.train_reason==(k==73?2:k==74?4:k==78?1:3));
        if(k==72){assert(deep.train_irq==0x10020);pages();}
    }
    assert(again(79,512));finish_read();assert(step()&&!v2.armed&&which_try==1);
    assert(deep.probe==1&&!deep.tune_stop);
    assert(again(70,512));deep.read_errors=1;assert(step()&&!v2.armed&&which_try==1);
    assert(again(70,512));v2_open_begin();assert(!v2.armed&&step()&&which_try==1);
    assert(again(70,512));ticks+=15000001;assert(step()&&!v2.armed&&which_try==1);
    fprintf(stderr,"PASS 1536 injected CMD19 timeouts after 166->104->ON, full retrain, IRQ, inhibit, power save, gate, CID, bad fallback, reopen, deadline, read fault, retry cap\n");
}
