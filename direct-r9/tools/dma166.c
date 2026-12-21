// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
typedef uint64_t u64;
typedef uint32_t u32;
#define SDMMC_1 0
#define EMUMMC_DDR_PANEL
#define EMUMMC_DDR200_DEEP
enum {PH_DDR166=3};
static struct {u32 phase166,bounce;} deep={3};
typedef struct {char *device_addr_buffer;u64 device_addr_buffer_size;char *device_addr_buffer_masked;} sdmmc_dma_buffer_t;
typedef struct {sdmmc_dma_buffer_t dmaBuffers[3];} Parent;
typedef struct {Parent *parent;} sdmmc_accessor_t;
static Parent parent;
static sdmmc_accessor_t acc={&parent},*_current_accessor=&acc;
static bool sdmmc_memcpy_buf;
typedef struct {u32 admaaddr,admaaddr_hi,blksize,blkcnt,trnmod;} Regs;
typedef struct {Regs *regs;u32 id,divisor,last_dma_idx;u64 dma_addr_next;} sdmmc_t;
typedef struct {void *buf;u32 num_sectors,blksize,is_write,is_auto_cmd12,is_multi_block;} sdmmc_req_t;
#include "build/dma_helpers.inc"
#include "build/dma.inc"
static _Alignas(512) char area[4096*512], heap[4096*512];
int main(void){
    Regs r={0};
    sdmmc_t host={&r,0,166400};
    sdmmc_req_t req={area,2400,512,0,1,1};
    sdmmc_dma_buffer_t *slot=parent.dmaBuffers;
    for(int k=0;k<3;k++)slot[k]=(sdmmc_dma_buffer_t){area,sizeof(area),area};
    u32 n;
    for(u32 offset=0;offset<1024;offset++){
        req.num_sectors=2400;
        req.buf=area;
        slot->device_addr_buffer_masked=(char*)(uintptr_t)(0x80000+512*offset);
        while(req.num_sectors){
            assert(_sdmmc_config_dma(&host,&n,&req,true));
            assert(!sdmmc_memcpy_buf && n && n<=req.num_sectors && n==r.blkcnt);
            assert(r.admaaddr==0x80000+512*(offset+2400-req.num_sectors));
            assert((r.admaaddr&0x7ffffu)+512*n<=0x80000);
            req.num_sectors-=n;req.buf=(char*)req.buf+512*n;
        }
    }
    req.buf=area;req.num_sectors=2400;
    assert(_sdmmc_config_dma(&host,&n,&req,false)&&n==2400);
    req.is_write=1;assert(_sdmmc_config_dma(&host,&n,&req,true)&&n==2400);
    req.is_write=0;host.divisor=208000;
    assert(_sdmmc_config_dma(&host,&n,&req,true)&&n==2400);
    host.divisor=166400;deep.phase166=2;
    assert(_sdmmc_config_dma(&host,&n,&req,true)&&n==2400);
    deep.phase166=3;req.buf=heap;
    for(int k=0;k<3;k++)slot[k].device_addr_buffer_size=512;
    for(int stale=0;stale<=1;stale++){
        sdmmc_memcpy_buf=stale;n=123;r.blkcnt=456;
        assert(!_sdmmc_config_dma(&host,&n,&req,true)&&n==123&&r.blkcnt==456);
    }
    req.num_sectors=1;assert(_sdmmc_config_dma(&host,&n,&req,true)&&n==1&&sdmmc_memcpy_buf);
    slot->device_addr_buffer_masked=NULL;
    assert(!_sdmmc_config_dma(&host,&n,&req,true));
    puts("PASS SDMA 1024 start offsets, exact coverage, write/SDR/verify excluded, stale/no-fit rejected");
}
