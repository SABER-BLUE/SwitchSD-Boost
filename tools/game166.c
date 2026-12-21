// SPDX-License-Identifier: GPL-2.0-only
#define TEST_WAKE
#include "repeat.c"
#ifndef MIN
#define MIN(a,b) ((a)<(b)?(a):(b))
#endif
typedef struct {u32 sector;} sdmmc_cmd_t;
typedef struct {void *buf;u32 num_sectors,blksize,is_write,is_multi_block,is_auto_cmd12;} sdmmc_req_t;
#define sdmmc_init_cmd(cmd,op,s,r,b) ((cmd)->sector=(s))
static int cmd_attempts,failures,irq_mask,fail_tail;
static u8 payload[1536];
static void msleep(unsigned n){assert(n==50);ticks+=n*1000;}
static int sdmmc_execute_cmd(void *h,sdmmc_cmd_t *cmd,sdmmc_req_t *req,u32 *n){
    assert(++cmd_attempts<20);
    assert(cmd->sector>=44 && req->buf==payload+512*(cmd->sector-44));
    if(cmd_attempts<=failures || (fail_tail && cmd->sector==45)){
        deep.io_stage=irq_mask?5:2;
        if(irq_mask){deep.irq++;deep.irq_last=irq_mask;}
        return 0;
    }
    *n=1;
    memset(req->buf,cmd->sector,512);
    return 1;
}
static void sdmmc_stop_transmission(void *h,u32 *p){deep.io_stage=6;deep.irq++;deep.irq_last=0x80;}
static void _sdmmc_storage_get_status(void *s,u32 *p,int x){}
#include "build/command.inc"
static int run_game(int failures_wanted,int irq,int tail,int reinit_fail){
    init_fault=0;boot104();up(1);
    cmd_attempts=0;failures=failures_wanted;irq_mask=irq;fail_tail=tail;init_fault=reinit_fail;
    deep.irq_last=0x40;memset(payload,0,sizeof(payload));
    return _sdmmc_storage_readwrite(&sd_storage,44,3,payload,0);
}
int main(void){
    opened();
    static const char head[] =
#include "panel_marker.inc"
    ;
    static const char tag[] =
#include "diag_marker.inc"
    ;
    memset(files[1],' ',511);memcpy(files[1],head,sizeof(head)-1);files[1][511]='\n';
    memset(files[2],' ',511);memcpy(files[2],tag,sizeof(tag)-1);files[2][511]='\n';
    deep_register(true);assert(diag_sector==110 && panel_sector==60);
    assert(run_game(0,0,0,0)&&!fault166()&&!deep.read_outcome);
    assert(run_game(1,0x20,0,0)&&cmd_attempts==4&&fault166()==16301);
    for(int i=0;i<1536;i++)assert(payload[i]==44+i/512);
    assert(deep.read_outcome==READ_RETRIED && deep.read_stage==5 && deep.read_irq==0x20);
    assert(sd_storage.csd.busspeed==166 && !lower && deep.read_errors==1);
    char buf[1024];memset(buf,0,512);memcpy(buf+512,files[2],512);
    panel_read(page);assert(fwrite(page,1,512,stdout)==512);
    buf[900]^=1;deep_report(buf,1024,109,2);assert(!memcmp(buf+512,tag,sizeof(tag)-1));
    buf[900]^=1;deep_report(buf,1024,109,2);assert(!memcmp(buf+512,"S166D/1 ",8));
    assert(fwrite(buf+512,1,512,stdout)==512);
    assert(run_game(1,0,0,0)&&deep.read_stage==2&&!deep.read_irq);
    assert(run_game(5,0x10,0,0)&&deep.read_outcome==READ_REINIT && lower);
    assert(!run_game(1,0x20,1,1)&&deep.read_outcome==READ_FAILED);
    fail_tail=0;assert(_sdmmc_storage_readwrite(&sd_storage,44,3,payload,0));
    assert(deep.read_outcome==READ_FAILED && deep.read_irq==0x20 && deep.read_errors==6);
    assert(!run_game(5,1,0,1)&&deep.read_outcome==READ_FAILED && fault166()==16301);
    fprintf(stderr,"PASS CMD18 retry, tail failure, unrelated success, reinit, IRQ isolation, DIA marker\n");
}
