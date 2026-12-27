/*
 * Copyright (c) 2018 naehrwert
 * Copyright (c) 2018-2020 CTCaer
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "../emuMMC/deep.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "sdmmc.h"
#ifdef EMUMMC_DDR200_V5
#include "../soc/clock.h"
#include "../soc/pinmux.h"
#include "../soc/t210.h"
#endif
#include "mmc.h"
#include "nx_sd.h"
#include "sd.h"
#include "../utils/types.h"
#include "../utils/util.h"
#include "../utils/fatal.h"
#include "../emuMMC/emummc.h"

#define DPRINTF(...) //fprintf(stdout, __VA_ARGS__)

sdmmc_accessor_t *_current_accessor = NULL;
bool sdmmc_memcpy_buf = false;
u32 g_emummc_ddr200_diag = 0;
extern bool custom_driver;

static inline u32 unstuff_bits(u32 *resp, u32 start, u32 size)
{
	const u32 mask = (size < 32 ? 1 << size : 0) - 1;
	const u32 off = 3 - ((start) / 32);
	const u32 shft = (start) & 31;
	u32 res = resp[off] >> shft;
	if (size + shft > 32)
		res |= resp[off - 1] << ((32 - shft) % 32);
	return res & mask;
}

/*
* Common functions for SD and MMC.
*/

// FS DMA calculations.
intptr_t sdmmc_calculate_dma_addr(sdmmc_accessor_t *_this, void *buf, unsigned int num_sectors)
{
    int dma_buf_idx = 0;
    char *_buf = (char *)buf;
    char *actual_buf_start = _buf;
    char *actual_buf_end = &_buf[512 * num_sectors];
    char *dma_buffer_start = _this->parent->dmaBuffers[0].device_addr_buffer;

    if (dma_buffer_start <= _buf && actual_buf_end <= &dma_buffer_start[_this->parent->dmaBuffers[0].device_addr_buffer_size])
    {
        dma_buf_idx = 0;
    }
    else
    {
        dma_buffer_start = _this->parent->dmaBuffers[1].device_addr_buffer;
        if (dma_buffer_start <= actual_buf_start && actual_buf_end <= &dma_buffer_start[_this->parent->dmaBuffers[1].device_addr_buffer_size])
        {
            dma_buf_idx = 1;
        }
        else
        {
            dma_buffer_start = _this->parent->dmaBuffers[2].device_addr_buffer;
            if (dma_buffer_start <= actual_buf_start && actual_buf_end <= &dma_buffer_start[_this->parent->dmaBuffers[2].device_addr_buffer_size])
            {
                dma_buf_idx = 2;
            }
            else
            {
                // If buffer is on a random heap
                return 0;
            }
        }
    }

	sdmmc_memcpy_buf = false;

    intptr_t admaaddr = (intptr_t)&_this->parent->dmaBuffers[dma_buf_idx].device_addr_buffer_masked[actual_buf_start - dma_buffer_start];
    return admaaddr;
}

int sdmmc_calculate_dma_index(sdmmc_accessor_t *_this, void *buf, unsigned int num_sectors)
{
    int dma_buf_idx = 0;
    char *_buf = (char *)buf;
    char *actual_buf_start = _buf;
    char *actual_buf_end = &_buf[512 * num_sectors];
    char *dma_buffer_start = _this->parent->dmaBuffers[0].device_addr_buffer;

    if (dma_buffer_start <= _buf && actual_buf_end <= &dma_buffer_start[_this->parent->dmaBuffers[0].device_addr_buffer_size])
    {
        dma_buf_idx = 0;
    }
    else
    {
        dma_buffer_start = _this->parent->dmaBuffers[1].device_addr_buffer;
        if (dma_buffer_start <= actual_buf_start && actual_buf_end <= &dma_buffer_start[_this->parent->dmaBuffers[1].device_addr_buffer_size])
        {
            dma_buf_idx = 1;
        }
        else
        {
            dma_buffer_start = _this->parent->dmaBuffers[2].device_addr_buffer;
            if (dma_buffer_start <= actual_buf_start && actual_buf_end <= &dma_buffer_start[_this->parent->dmaBuffers[2].device_addr_buffer_size])
            {
                dma_buf_idx = 2;
            }
            else
            {
                // If buffer is on a random heap
                return -1;
            }
        }
    }

	sdmmc_memcpy_buf = false;

    return dma_buf_idx;
}

int sdmmc_calculate_fitting_dma_index(sdmmc_accessor_t *_this, unsigned int num_sectors)
{
    int dma_buf_idx = 0;
	int blkSize = num_sectors * 512;

    if (_this->parent->dmaBuffers[0].device_addr_buffer_size >= blkSize)
    {
        dma_buf_idx = 0;
    }
    else
    {
        if (_this->parent->dmaBuffers[1].device_addr_buffer_size >= blkSize)
        {
            dma_buf_idx = 1;
        }
        else
        {
            if (_this->parent->dmaBuffers[2].device_addr_buffer_size >= blkSize)
            {
                dma_buf_idx = 2;
            }
            else
            {
                // Can't find a fitting buffer
                return 0;
            }
        }
    }

	sdmmc_memcpy_buf = true;
    return dma_buf_idx;
}

static int _sdmmc_storage_check_result(u32 res)
{
	//Error mask:
	//TODO: R1_SWITCH_ERROR can be skipped for certain card types.
	if (res &
		(R1_OUT_OF_RANGE       | R1_ADDRESS_ERROR | R1_BLOCK_LEN_ERROR |
		 R1_ERASE_SEQ_ERROR    | R1_ERASE_PARAM   | R1_WP_VIOLATION    |
		 R1_LOCK_UNLOCK_FAILED | R1_COM_CRC_ERROR | R1_ILLEGAL_COMMAND |
		 R1_CARD_ECC_FAILED    | R1_CC_ERROR      | R1_ERROR           |
		 R1_CID_CSD_OVERWRITE  | R1_WP_ERASE_SKIP | R1_ERASE_RESET     |
		 R1_SWITCH_ERROR))
		return 0;

	// No errors.
	return 1;
}

static int _sdmmc_storage_execute_cmd_type1_ex(sdmmc_storage_t *storage, u32 *resp, u32 cmd, u32 arg, u32 check_busy, u32 expected_state, u32 mask)
{
	sdmmc_cmd_t cmdbuf;
	sdmmc_init_cmd(&cmdbuf, cmd, arg, SDMMC_RSP_TYPE_1, check_busy);
	if (!sdmmc_execute_cmd(storage->sdmmc, &cmdbuf, 0, 0))
		return 0;

	sdmmc_get_rsp(storage->sdmmc, resp, 4, SDMMC_RSP_TYPE_1);
	if (mask)
		*resp &= ~mask;

	if (_sdmmc_storage_check_result(*resp))
		if (expected_state == 0x10 || R1_CURRENT_STATE(*resp) == expected_state)
			return 1;

	return 0;
}

static int _sdmmc_storage_execute_cmd_type1(sdmmc_storage_t *storage, u32 cmd, u32 arg, u32 check_busy, u32 expected_state)
{
	u32 tmp;
	return _sdmmc_storage_execute_cmd_type1_ex(storage, &tmp, cmd, arg, check_busy, expected_state, 0);
}

static int _sdmmc_storage_go_idle_state(sdmmc_storage_t *storage)
{
	sdmmc_cmd_t cmd;
	sdmmc_init_cmd(&cmd, MMC_GO_IDLE_STATE, 0, SDMMC_RSP_TYPE_0, 0);

	return sdmmc_execute_cmd(storage->sdmmc, &cmd, 0, 0);
}

static int _sdmmc_storage_get_cid(sdmmc_storage_t *storage, void *buf)
{
	sdmmc_cmd_t cmd;
	sdmmc_init_cmd(&cmd, MMC_ALL_SEND_CID, 0, SDMMC_RSP_TYPE_2, 0);
	if (!sdmmc_execute_cmd(storage->sdmmc, &cmd, 0, 0))
		return 0;

	return sdmmc_get_rsp(storage->sdmmc, buf, 0x10, SDMMC_RSP_TYPE_2);
}

static int _sdmmc_storage_select_card(sdmmc_storage_t *storage)
{
	return _sdmmc_storage_execute_cmd_type1(storage, MMC_SELECT_CARD, storage->rca << 16, 1, 0x10);
}

static int _sdmmc_storage_get_csd(sdmmc_storage_t *storage, void *buf)
{
	sdmmc_cmd_t cmdbuf;
	sdmmc_init_cmd(&cmdbuf, MMC_SEND_CSD, storage->rca << 16, SDMMC_RSP_TYPE_2, 0);
	if (!sdmmc_execute_cmd(storage->sdmmc, &cmdbuf, 0, 0))
		return 0;

	return sdmmc_get_rsp(storage->sdmmc, buf, 0x10, SDMMC_RSP_TYPE_2);
}

static int _sdmmc_storage_set_blocklen(sdmmc_storage_t *storage, u32 blocklen)
{
	return _sdmmc_storage_execute_cmd_type1(storage, MMC_SET_BLOCKLEN, blocklen, 0, R1_STATE_TRAN);
}

static int _sdmmc_storage_get_status(sdmmc_storage_t *storage, u32 *resp, u32 mask)
{
	return _sdmmc_storage_execute_cmd_type1_ex(storage, resp, MMC_SEND_STATUS, storage->rca << 16, 0, R1_STATE_TRAN, mask);
}

static int _sdmmc_storage_check_status(sdmmc_storage_t *storage)
{
	u32 tmp;
	return _sdmmc_storage_get_status(storage, &tmp, 0);
}

#ifdef EMUMMC_WAKE166
// Preserve the distinction between no response and a valid zero R1 (IDLE).
// 1 = TRAN+ready, 0 = inconclusive, -1 = explicit card error/wrong state.
static int status166_query(sdmmc_storage_t *s, u32 *r1)
{
    sdmmc_cmd_t cmd;
    sdmmc_init_cmd(&cmd, MMC_SEND_STATUS, s->rca << 16, SDMMC_RSP_TYPE_1, 0);
    *r1=0;
    if (!sdmmc_execute_cmd(s->sdmmc,&cmd,0,0)) return 0;
    if (!sdmmc_get_rsp(s->sdmmc,r1,4,SDMMC_RSP_TYPE_1) ||
        !_sdmmc_storage_check_result(*r1) || (*r1 & R1_CARD_IS_LOCKED) ||
        R1_CURRENT_STATE(*r1)!=R1_STATE_TRAN) return -1;
    return !!(*r1 & R1_READY_FOR_DATA);
}
#pragma GCC push_options
#pragma GCC optimize ("Os")
#include "wake166.inc"
#pragma GCC pop_options
#endif

static int _sdmmc_storage_readwrite_ex(sdmmc_storage_t *storage, u32 *blkcnt_out, u32 sector, u32 num_sectors, void *buf, u32 is_write)
{
#ifdef EMUMMC_DDR200_V5
#ifdef EMUMMC_WAKE166
	if (storage->sdmmc->id==SDMMC_1 && storage->csd.busspeed==LAB_SPEED &&
	    !before14(storage,is_write)) {
        deep.drift++;
#ifdef EMUMMC_DDR_PANEL
        deep.reject166=1;
        rec_push(EV_GUARD,deep.active14.stage);
        if(!deep.idle_error && !deep.resume_reason)latch166(3);
        else (void)fault166();
#endif
        return 0;
	}
#endif
	// Refuse a data command if the controller no longer matches the trained profile.
#ifdef EMUMMC_FIXED_DDR166
	if (storage->sdmmc->id == SDMMC_1 && (storage->csd.busspeed == 166 || storage->csd.busspeed == 200)) {
#else
	if (storage->sdmmc->id == SDMMC_1 && storage->csd.busspeed == 200) {
#endif
		sdmmc_t *h = storage->sdmmc;
		u32 pll = CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
		if (!clock_sdmmc_is_not_reset_and_enabled(SDMMC_1) ||
#ifdef EMUMMC_DDR200_V9
		    deep.pad_restore!=1 || deep.cal_failed ||
		    (h->regs->autocalcfg & 0xa0007f7fu)!=0x20000606u ||
		    (h->regs->autocalsts & 0x80000000u) ||
#endif
#ifdef EMUMMC_FIXED_DDR166
		    storage->csd.busspeed != LAB_SPEED || h->divisor != LAB_DIV ||
            (LAB_FAST && ((deep.trim!=4 && deep.trim!=7 && deep.trim!=6) ||
                (deep.locked_trim && (deep.trim!=deep.locked_trim || deep.tap!=deep.locked_tap)) ||
                deep.confirmed<8 ||
                (h->regs->autocalcfg&0xa0007f7fu)!=0x20000606u || (h->regs->autocalsts&0x80000000u))) ||
		    CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1) != LAB_SRC ||
#else
		    CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1) != 0xe0000003u ||
#endif
		    (pll & (PLLCX_BASE_LOCK | PLLCX_BASE_ENABLE)) != (PLLCX_BASE_LOCK | PLLCX_BASE_ENABLE) ||
		    ((pll & 0xffffffu) != 0x3402u && (pll & 0xffffffu) != 0x6804u) ||
		    (h->regs->hostctl2 & 0x7f) != (12u | (deep.drive << 4)) ||
#ifdef EMUMMC_WAKE166
		    // sdmmc_execute_cmd temporarily ungates the card clock.
		    (h->regs->clkcon & 0xffc3) != 0x103 ||
#else
		    (h->regs->clkcon & 0xffc7) != 0x107 ||
#endif
		    ((h->regs->venclkctl >> 16) & 0x1fff) != (deep.tap | (deep.trim << 8))) {
            deep.drift++;
#ifdef EMUMMC_DDR_PANEL
            deep.reject166=1;
            rec_push(EV_GUARD,0x104);
            latch166(4);
#endif
            return 0;
		}
		deep.checked++;
        if (deep.active14.seq) deep.active14.stage=7;
	}
#endif
	u32 tmp = 0;
	sdmmc_cmd_t cmdbuf;
	sdmmc_req_t reqbuf;

	sdmmc_init_cmd(&cmdbuf, is_write ? MMC_WRITE_MULTIPLE_BLOCK : MMC_READ_MULTIPLE_BLOCK, sector, SDMMC_RSP_TYPE_1, 0);

	reqbuf.buf = buf;
	reqbuf.num_sectors = num_sectors;
	reqbuf.blksize = 512;
	reqbuf.is_write = is_write;
	reqbuf.is_multi_block = 1;
	reqbuf.is_auto_cmd12 = 1;

#ifdef EMUMMC_DDR_PANEL
    const bool observe = !is_write && storage->sdmmc->id==SDMMC_1 &&
        deep.phase166==PH_DDR166 && !deep.first_fault166;
    const u32 before_irq=deep.irq;
    deep.io_stage=0;
    if(storage->sdmmc->id==SDMMC_1)rec_push(EV_DATA,is_write?25:18);
#endif
	if (!sdmmc_execute_cmd(storage->sdmmc, &cmdbuf, &reqbuf, blkcnt_out))
	{
#ifdef EMUMMC_DDR_PANEL
        // Snapshot before STOP/STATUS can replace the command's interrupt.
        if (observe) {
            deep.read_stage=deep.io_stage;
            deep.read_irq=deep.irq==before_irq ? 0 : deep.irq_last;
            deep.read_blocks=num_sectors;
        }
        if (storage->sdmmc->id==SDMMC_1 && storage->csd.busspeed==166) {
            // STOP/STATUS overwrite io_stage. Capture it before either.
            const u32 stage=deep.io_stage;
            rec_push(EV_DATA_FAIL,stage);
            rec_push(EV_IRQ,deep.irq==before_irq ? 0 : deep.irq_last);
            deep.failed_stage166=stage;
            deep.failed_irq166=deep.irq==before_irq ? 0 : deep.irq_last;
            deep.reject166=1;
            deep.check_pending166=1;
            deep.stop166=deep.status166=deep.r1_166=0;
            sdmmc_t *h=storage->sdmmc;
            if (!wake166_host(h) || !h->card_clock_enabled || !sdmmc_get_sd_inserted() ||
                (h->regs->pwrcon&15)!=(SDHCI_POWER_ON|SDHCI_POWER_180) ||
                CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=LAB_SRC) return 0;
            // Stages 1 and 2 have not touched CMDREG. A later failure
            // may have committed some or all of the write. Never replay it.
            const bool issued=stage!=1 && stage!=2;
            bool stopped=true;
            if (issued) {
                stopped=sdmmc_stop_transmission(h,&tmp) && _sdmmc_storage_check_result(tmp) &&
                    !(tmp & R1_CARD_IS_LOCKED);
                deep.stop166=stopped ? 2 : 1;
            }
            if (!wake166_restore_profile(storage,true)) return 0;
            const int ready=wake166_query(storage,get_tmr_us()+20000);
            if (stopped && ready==1 && !(is_write && issued) &&
                wake166_restore_profile(storage,true)) {
                deep.check_pending166=0;
                deep.reject166=0;
            }
            return 0;
        }
#endif
		sdmmc_stop_transmission(storage->sdmmc, &tmp);
		_sdmmc_storage_get_status(storage, &tmp, 0);

		return 0;
	}

#ifdef EMUMMC_DDR_PANEL
    // The response belongs to the completed read, before another CMD13.
    // Invalid completion is never returned as data or replayed as a write.
    if (!is_write && storage->sdmmc->id==SDMMC_1 && deep.active14.seq &&
        deep.active14.path==5) {
        bool got=sdmmc_get_rsp(storage->sdmmc,&tmp,4,SDMMC_RSP_TYPE_1);
        rec_push(EV_READ_R1,got?tmp:0);
        if (!got || !_sdmmc_storage_check_result(tmp) || (tmp&R1_CARD_IS_LOCKED) ||
            (R1_CURRENT_STATE(tmp)!=R1_STATE_TRAN && R1_CURRENT_STATE(tmp)!=R1_STATE_DATA) ||
            !blkcnt_out || !*blkcnt_out || *blkcnt_out>num_sectors ||
            deep.irq!=before_irq) {
            deep.reject166=deep.check_pending166=1;
            deep.confirmed=0;
            deep.failed_stage166=7;
            deep.failed_irq166=deep.irq!=before_irq ? deep.irq_last : 0;
            latch166(26);
            rec_push(EV_DATA_FAIL,7);
            return 0;
        }
    }
#endif
    return 1;
}

#ifdef EMUMMC_DDR200_V4
#ifdef EMUMMC_CONTROL
#include "boost_read.inc"
#endif
// Single non-recursive read for the transition check. Never write the card.
bool v4_probe(sdmmc_storage_t *storage, void *buf)
{
#ifdef EMUMMC_DDR200_V5
#ifdef EMUMMC_DDR200_V8
	// Read the same additional extent as two 4-sector reads in SDR and as a burst in DDR.
	// Never issue writes or touch the card in a rejected tuning mode.
	if (!storage->initialized || storage->sec_cnt<256) return false;
	if (!_current_accessor || !_current_accessor->parent) return false;
	const u32 base=storage->sec_cnt/2+8;
#ifdef EMUMMC_FIXED_DDR166
	const u32 step=storage->csd.busspeed==LAB_SPEED ? 8 : 4;
#else
	const u32 step=storage->csd.busspeed==200 ? 8 : 1;
#endif
	// The legacy selector also returns index 0 on failure. Check capacity first.
	for (u32 count=1;count<=step;count+=(step==4?3:7)) {
		bool fits=false;
		for (unsigned k=0;k<3;k++) {
			sdmmc_dma_buffer_t *b=&_current_accessor->parent->dmaBuffers[k];
			if (b->device_addr_buffer_size<count*512u) continue;
			if (!b->device_addr_buffer || !b->device_addr_buffer_masked) return false;
			fits=true;
			break;
		}
		if (!fits) return false;
	}
#if defined(SDREC) && !defined(DEEP_TEST)
#define BEGIN32(k) begin32(k)
#define FINISH32() finish32()
#else
#define BEGIN32(k) ((void)0)
#define FINISH32() ((void)0)
#endif
    for (u32 i=0;i<8;i+=step) {
		u32 got=0;
        BEGIN32(64+i/step);
        int ok32=_sdmmc_storage_readwrite_ex(storage,&got,base+i,step,(u8*)buf+4096+512*i,0);
        FINISH32();
        if(!ok32 || got!=step)return false;
	}
#else
	if (!storage->initialized || storage->sec_cnt < 8) return false;
#endif
	for (u32 i=0; i<8; i++) {
		u32 n = 0;
		u32 sector = i * (storage->sec_cnt / 8);
#ifdef EMUMMC_DDR200_V8
        BEGIN32(72+i);
#endif
        int ok32=_sdmmc_storage_readwrite_ex(storage, &n, sector, 1, (u8*)buf + 512*i, 0);
#ifdef EMUMMC_DDR200_V8
        FINISH32();
#endif
        if(!ok32 || n!=1)return false;
#undef BEGIN32
#undef FINISH32
	}
	return true;
#else
	u32 count = 0;
	return storage->initialized && storage->sec_cnt &&
	       _sdmmc_storage_readwrite_ex(storage, &count, 0, 1, buf, 0) && count == 1;
#endif
}
#endif

int sdmmc_storage_end(sdmmc_storage_t *storage)
{
	if (!_sdmmc_storage_go_idle_state(storage))
		return 0;

	sdmmc_end(storage->sdmmc);

	storage->initialized = 0;

	return 1;
}

static int _sdmmc_storage_readwrite(sdmmc_storage_t *storage, u32 sector, u32 num_sectors, void *buf, u32 is_write)
{
	u8 *bbuf = (u8 *)buf;
	u32 sct_off = sector;
	u32 sct_total = num_sectors;
	bool first_reinit = true;
#ifdef EMUMMC_DDR_PANEL
    bool first_read_fault=false;
#endif

	// Exit if not initialized.
	if (!storage->initialized)
		return 0;

	while (sct_total)
	{
		u32 blkcnt = 0;
		// Retry 5 times if failed.
		u32 retries = 5;
		do
		{
reinit_try:
#ifdef EMUMMC_DDR200_DEEP
			{
				u32 requested = MIN(sct_total, 0xFFFF);
				u64 start = get_tmr_us();
#ifdef EMUMMC_DDR_PANEL
                deep.reject166=0;
#endif
                if(storage->sdmmc->id==SDMMC_1)rec_push(is_write?EV_IO_WRITE:EV_IO_READ,requested);
#if defined(SDREC) && !defined(DEEP_TEST)
                unsigned watch40=storage->sdmmc->id==SDMMC_1 ?
                    begin40(80+(storage->csd.busspeed==166?2:0)+(is_write?1:0)):0;
#endif
                int ok = _sdmmc_storage_readwrite_ex(storage, &blkcnt, sct_off, requested, bbuf, is_write);
#if defined(SDREC) && !defined(DEEP_TEST)
                if(watch40)finish40(watch40);
#endif
#ifdef EMUMMC_DDR_PANEL
                if(storage->sdmmc->id==SDMMC_1)rec_push(ok?EV_OK:EV_FAIL,ok?blkcnt:deep.first_fault166);
                if (storage->sdmmc->id==SDMMC_1 && deep.active14.seq) finish14(ok);
#endif
                if (storage->sdmmc->id == SDMMC_1)
                    deep_command(is_write, ok ? blkcnt : requested, start, ok);
				if (ok)
					goto out;
			}
#else
			if (_sdmmc_storage_readwrite_ex(storage, &blkcnt, sct_off, MIN(sct_total, 0xFFFF), bbuf, is_write))
				goto out;
#endif
			retries--;
#ifdef EMUMMC_DDR200_DEEP
			if (storage->sdmmc->id == SDMMC_1) {
				if (is_write) deep.write_errors++;
				else deep.read_errors++;
#ifdef EMUMMC_DDR_PANEL
                if (!deep.first_fault166 && fault166()==16301) {
                    first_read_fault=true;
                    // The whole request, including remaining blocks, must succeed.
                    deep.read_outcome=READ_FAILED;
                }
                if (deep.reject166) return 0;
#endif
			}
#endif
			msleep(50);
		} while (retries);

		// Disk IO failure! Reinit SD Card to a lower speed.
		if (storage->sdmmc->id == SDMMC_1)
		{
#ifdef EMUMMC_WAKE166
			// Reinitialization can overwrite the caller's pending DMA buffer.
			#ifdef EMUMMC_IDLE166
			if (storage->csd.busspeed==LAB_SPEED && (deep.parked || deep.idle_error || deep.check_pending166)) return 0;
#endif
			if (storage->csd.busspeed==LAB_SPEED && (is_write || deep.resume_reason ||
		    !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1) || !sdmmc_get_sd_inserted())) return 0;
#endif
			int res;

#ifdef EMUMMC_DDR200_DEEP
			deep.recovery++;
#endif
			if (first_reinit)
				res = nx_sd_initialize(true);
			else
				res = nx_sd_init_retry(true);

			// Reset values for a retry.
			blkcnt = 0;
			retries = 3;
			first_reinit = false;

			// If succesful reinit, restart xfer.
			if (res)
			{
				bbuf = (u8 *)buf;
				sct_off = sector;
				sct_total = num_sectors;

				goto reinit_try;
			}
		}

		// Failed.
		return 0;

out:
		sct_off += blkcnt;
		sct_total -= blkcnt;
		bbuf += 512 * blkcnt;
	}
#ifdef EMUMMC_DDR_PANEL
    if (first_read_fault)
        deep.read_outcome=first_reinit ? READ_RETRIED : READ_REINIT;
#endif
	return 1;
}

extern _sdmmc_accessor_sd sdmmc_accessor_sd;
extern _sdmmc_accessor_nand sdmmc_accessor_nand;
int sdmmc_storage_read(sdmmc_storage_t *storage, u32 sector, u32 num_sectors, void *buf)
{
	if (!custom_driver)
	{
		sdmmc_accessor_t *accessor_sd = sdmmc_accessor_sd();
		sdmmc_accessor_t *accessor_nand = sdmmc_accessor_nand();

		if (sdmmc_calculate_dma_addr(accessor_sd, buf, num_sectors))
		{
			return !accessor_sd->vtab->read_write(accessor_sd, sector, num_sectors, buf, num_sectors * 512, 1);
		}
		else
		{
			if (sdmmc_calculate_dma_addr(accessor_nand, buf, num_sectors))
			{
				// buf is on the nand dma buffer
				int original_dma_idx = sdmmc_calculate_dma_index(accessor_nand, buf, num_sectors);
				sdmmc_dma_buffer_t *original_dma_buffer = &accessor_nand->parent->dmaBuffers[original_dma_idx];

				// Next entry
				int dma_idx = sdmmc_calculate_fitting_dma_index(accessor_sd, num_sectors) + 1;
				
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer = original_dma_buffer->device_addr_buffer;
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer_masked = original_dma_buffer->device_addr_buffer_masked;
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer_size = original_dma_buffer->device_addr_buffer_size;

				u64 res = accessor_sd->vtab->read_write(accessor_sd, sector, num_sectors, buf, num_sectors * 512, 1);

				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer = 0;
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer_masked = 0;
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer_size = 0;

				return !res;
			}
			else
			{
				// buf is on a heap
				int dma_idx = sdmmc_calculate_fitting_dma_index(accessor_sd, num_sectors);
				void *dma_buf = &accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer[0];

				u64 res = accessor_sd->vtab->read_write(accessor_sd, sector, num_sectors, dma_buf, num_sectors * 512, 1);
				memcpy(buf, dma_buf, num_sectors * 512);

				return !res;
			}
		}
	}
	else
	{
		return _sdmmc_storage_readwrite(storage, sector, num_sectors, buf, 0);
	}
}

int sdmmc_storage_write(sdmmc_storage_t *storage, u32 sector, u32 num_sectors, void *buf)
{
	if (!custom_driver)
	{
		sdmmc_accessor_t *accessor_sd = sdmmc_accessor_sd();
		sdmmc_accessor_t *accessor_nand = sdmmc_accessor_nand();

		if (sdmmc_calculate_dma_addr(accessor_sd, buf, num_sectors))
		{
			return !accessor_sd->vtab->read_write(accessor_sd, sector, num_sectors, buf, num_sectors * 512, 0);
		}
		else
		{
			if (sdmmc_calculate_dma_addr(accessor_nand, buf, num_sectors))
			{
				// buf is on the nand dma buffer
				int original_dma_idx = sdmmc_calculate_dma_index(accessor_nand, buf, num_sectors);
				sdmmc_dma_buffer_t *original_dma_buffer = &accessor_nand->parent->dmaBuffers[original_dma_idx];

				// Next entry
				int dma_idx = sdmmc_calculate_fitting_dma_index(accessor_sd, num_sectors) + 1;

				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer = original_dma_buffer->device_addr_buffer;
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer_masked = original_dma_buffer->device_addr_buffer_masked;
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer_size = original_dma_buffer->device_addr_buffer_size;

				u64 res = accessor_sd->vtab->read_write(accessor_sd, sector, num_sectors, buf, num_sectors * 512, 0);
				
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer = 0;
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer_masked = 0;
				accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer_size = 0;

				return !res;
			}
			else
			{
				// buf is on a heap
				int dma_idx = sdmmc_calculate_fitting_dma_index(accessor_sd, num_sectors);
				void *dma_buf = &accessor_sd->parent->dmaBuffers[dma_idx].device_addr_buffer[0];

				memcpy(dma_buf, buf, num_sectors * 512);
				u64 res = accessor_sd->vtab->read_write(accessor_sd, sector, num_sectors, dma_buf, num_sectors * 512, 0);

				return !res;
			}
		}
	}
	else
	{
		return _sdmmc_storage_readwrite(storage, sector, num_sectors, buf, 1);
	}
}

/*
* MMC specific functions.
*/

static int _mmc_storage_get_op_cond_inner(sdmmc_storage_t *storage, u32 *pout, u32 power)
{
	sdmmc_cmd_t cmd;

	u32 arg = 0;
	switch (power)
	{
	case SDMMC_POWER_1_8:
		arg = SD_OCR_CCS | SD_OCR_VDD_18;
		break;

	case SDMMC_POWER_3_3:
		arg = SD_OCR_CCS | SD_OCR_VDD_27_34;
		break;

	default:
		return 0;
	}

	sdmmc_init_cmd(&cmd, MMC_SEND_OP_COND, arg, SDMMC_RSP_TYPE_3, 0);
	if (!sdmmc_execute_cmd(storage->sdmmc, &cmd, 0, 0))
		return 0;

	return sdmmc_get_rsp(storage->sdmmc, pout, 4, SDMMC_RSP_TYPE_3);
}

static int _mmc_storage_get_op_cond(sdmmc_storage_t *storage, u32 power)
{
	u64 timeout = get_tmr_ms() + 1500;

	while (1)
	{
		u32 cond = 0;
		if (!_mmc_storage_get_op_cond_inner(storage, &cond, power))
			break;

		if (cond & MMC_CARD_BUSY)
		{
			if (cond & SD_OCR_CCS)
				storage->has_sector_access = 1;

			return 1;
		}
		if (get_tmr_ms() > timeout)
			break;

		usleep(1000);
	}

	return 0;
}

static int _mmc_storage_set_relative_addr(sdmmc_storage_t *storage)
{
	return _sdmmc_storage_execute_cmd_type1(storage, MMC_SET_RELATIVE_ADDR, storage->rca << 16, 0, 0x10);
}

static void _mmc_storage_parse_cid(sdmmc_storage_t *storage)
{
	u32 *raw_cid = (u32 *)&(storage->raw_cid);

	switch (storage->csd.mmca_vsn)
	{
	case 0: /* MMC v1.0 - v1.2 */
	case 1: /* MMC v1.4 */
		storage->cid.prod_name[6] = unstuff_bits(raw_cid, 48, 8);
		storage->cid.manfid = unstuff_bits(raw_cid, 104, 24);
		storage->cid.hwrev  = unstuff_bits(raw_cid, 44, 4);
		storage->cid.fwrev  = unstuff_bits(raw_cid, 40, 4);
		storage->cid.serial = unstuff_bits(raw_cid, 16, 24);
		break;

	case 2: /* MMC v2.0 - v2.2 */
	case 3: /* MMC v3.1 - v3.3 */
	case 4: /* MMC v4 */
		storage->cid.manfid   = unstuff_bits(raw_cid, 120, 8);
		storage->cid.card_bga = unstuff_bits(raw_cid, 112, 2);
		storage->cid.oemid    = unstuff_bits(raw_cid, 104, 8);
		storage->cid.prv      = unstuff_bits(raw_cid, 48, 8);
		storage->cid.serial   = unstuff_bits(raw_cid, 16, 32);
		break;

	default:
		break;
	}

	storage->cid.prod_name[0] = unstuff_bits(raw_cid, 96, 8);
	storage->cid.prod_name[1] = unstuff_bits(raw_cid, 88, 8);
	storage->cid.prod_name[2] = unstuff_bits(raw_cid, 80, 8);
	storage->cid.prod_name[3] = unstuff_bits(raw_cid, 72, 8);
	storage->cid.prod_name[4] = unstuff_bits(raw_cid, 64, 8);
	storage->cid.prod_name[5] = unstuff_bits(raw_cid, 56, 8);

	storage->cid.month = unstuff_bits(raw_cid, 12, 4);
	storage->cid.year  = unstuff_bits(raw_cid, 8, 4) + 1997;
	if (storage->ext_csd.rev >= 5)
	{
		if (storage->cid.year < 2010)
			storage->cid.year += 16;
	}
}

static void _mmc_storage_parse_csd(sdmmc_storage_t *storage)
{
	u32 *raw_csd = (u32 *)&(storage->raw_csd);

	storage->csd.mmca_vsn = unstuff_bits(raw_csd, 122, 4);
	storage->csd.structure = unstuff_bits(raw_csd, 126, 2);
	storage->csd.cmdclass = unstuff_bits(raw_csd, 84, 12);
	storage->csd.read_blkbits = unstuff_bits(raw_csd, 80, 4);
	storage->csd.capacity = (1 + unstuff_bits(raw_csd, 62, 12)) << (unstuff_bits(raw_csd, 47, 3) + 2);
}

static void _mmc_storage_parse_ext_csd(sdmmc_storage_t *storage, u8 *buf)
{
	storage->ext_csd.rev = buf[EXT_CSD_REV];
	storage->ext_csd.ext_struct = buf[EXT_CSD_STRUCTURE];
	storage->ext_csd.card_type = buf[EXT_CSD_CARD_TYPE];
	storage->ext_csd.dev_version = *(u16 *)&buf[EXT_CSD_DEVICE_VERSION];
	storage->ext_csd.boot_mult = buf[EXT_CSD_BOOT_MULT];
	storage->ext_csd.rpmb_mult = buf[EXT_CSD_RPMB_MULT];
	storage->ext_csd.sectors = *(u32 *)&buf[EXT_CSD_SEC_CNT];
	storage->ext_csd.bkops = buf[EXT_CSD_BKOPS_SUPPORT];
	storage->ext_csd.bkops_en = buf[EXT_CSD_BKOPS_EN];
	storage->ext_csd.bkops_status = buf[EXT_CSD_BKOPS_STATUS];

	storage->ext_csd.pre_eol_info = buf[EXT_CSD_PRE_EOL_INFO];
	storage->ext_csd.dev_life_est_a = buf[EXT_CSD_DEVICE_LIFE_TIME_EST_TYP_A];
	storage->ext_csd.dev_life_est_b = buf[EXT_CSD_DEVICE_LIFE_TIME_EST_TYP_B];

	storage->sec_cnt  = *(u32 *)&buf[EXT_CSD_SEC_CNT];
}

static int _mmc_storage_get_ext_csd(sdmmc_storage_t *storage, void *buf)
{
	sdmmc_cmd_t cmdbuf;
	sdmmc_init_cmd(&cmdbuf, MMC_SEND_EXT_CSD, 0, SDMMC_RSP_TYPE_1, 0);

	sdmmc_req_t reqbuf;
	reqbuf.buf = buf;
	reqbuf.blksize = 512;
	reqbuf.num_sectors = 1;
	reqbuf.is_write = 0;
	reqbuf.is_multi_block = 0;
	reqbuf.is_auto_cmd12 = 0;

	if (!sdmmc_execute_cmd(storage->sdmmc, &cmdbuf, &reqbuf, 0))
		return 0;

	u32 tmp = 0;
	sdmmc_get_rsp(storage->sdmmc, &tmp, 4, SDMMC_RSP_TYPE_1);
	_mmc_storage_parse_ext_csd(storage, buf);

	return _sdmmc_storage_check_result(tmp);
}

static int _mmc_storage_switch(sdmmc_storage_t *storage, u32 arg)
{
	return _sdmmc_storage_execute_cmd_type1(storage, MMC_SWITCH, arg, 1, 0x10);
}

static int _mmc_storage_switch_buswidth(sdmmc_storage_t *storage, u32 bus_width)
{
	if (bus_width == SDMMC_BUS_WIDTH_1)
		return 1;

	u32 arg = 0;
	switch (bus_width)
	{
	case SDMMC_BUS_WIDTH_4:
		arg = SDMMC_SWITCH(MMC_SWITCH_MODE_WRITE_BYTE, EXT_CSD_BUS_WIDTH, EXT_CSD_BUS_WIDTH_4);
		break;

	case SDMMC_BUS_WIDTH_8:
		arg = SDMMC_SWITCH(MMC_SWITCH_MODE_WRITE_BYTE, EXT_CSD_BUS_WIDTH, EXT_CSD_BUS_WIDTH_8);
		break;
	}

	if (_mmc_storage_switch(storage, arg))
		if (_sdmmc_storage_check_status(storage))
		{
			sdmmc_set_bus_width(storage->sdmmc, bus_width);

			return 1;
		}

	return 0;
}

static int _mmc_storage_enable_HS(sdmmc_storage_t *storage, int check)
{
	if (!_mmc_storage_switch(storage, SDMMC_SWITCH(MMC_SWITCH_MODE_WRITE_BYTE, EXT_CSD_HS_TIMING, EXT_CSD_TIMING_HS)))
		return 0;

	if (check && !_sdmmc_storage_check_status(storage))
		return 0;

	if (!sdmmc_setup_clock(storage->sdmmc, SDHCI_TIMING_MMC_HS52))
		return 0;

DPRINTF("[MMC] switched to HS\n");
	storage->csd.busspeed = 52;

	if (check || _sdmmc_storage_check_status(storage))
		return 1;

	return 0;
}

static int _mmc_storage_enable_HS200(sdmmc_storage_t *storage)
{
	if (!_mmc_storage_switch(storage, SDMMC_SWITCH(MMC_SWITCH_MODE_WRITE_BYTE, EXT_CSD_HS_TIMING, EXT_CSD_TIMING_HS200)))
		return 0;

	if (!sdmmc_setup_clock(storage->sdmmc, SDHCI_TIMING_MMC_HS200))
		return 0;

	if (!sdmmc_tuning_execute(storage->sdmmc, SDHCI_TIMING_MMC_HS200, MMC_SEND_TUNING_BLOCK_HS200))
		return 0;

DPRINTF("[MMC] switched to HS200\n");
	storage->csd.busspeed = 200;

	return _sdmmc_storage_check_status(storage);
}

static int _mmc_storage_enable_HS400(sdmmc_storage_t *storage)
{
	if (!_mmc_storage_enable_HS200(storage))
		return 0;

	sdmmc_save_tap_value(storage->sdmmc);

	if (!_mmc_storage_enable_HS(storage, 0))
		return 0;

	if (!_mmc_storage_switch(storage, SDMMC_SWITCH(MMC_SWITCH_MODE_WRITE_BYTE, EXT_CSD_BUS_WIDTH, EXT_CSD_DDR_BUS_WIDTH_8)))
		return 0;

	if (!_mmc_storage_switch(storage, SDMMC_SWITCH(MMC_SWITCH_MODE_WRITE_BYTE, EXT_CSD_HS_TIMING, EXT_CSD_TIMING_HS400)))
		return 0;

	if (!sdmmc_setup_clock(storage->sdmmc, SDHCI_TIMING_MMC_HS400))
		return 0;

DPRINTF("[MMC] switched to HS400\n");
	storage->csd.busspeed = 400;

	return _sdmmc_storage_check_status(storage);
}

static int _mmc_storage_enable_highspeed(sdmmc_storage_t *storage, u32 card_type, u32 type)
{
	if (sdmmc_get_io_power(storage->sdmmc) != SDMMC_POWER_1_8)
		goto out;

	if (sdmmc_get_bus_width(storage->sdmmc) == SDMMC_BUS_WIDTH_8 &&
		card_type & EXT_CSD_CARD_TYPE_HS400_1_8V && type == SDHCI_TIMING_MMC_HS400)
		return _mmc_storage_enable_HS400(storage);

	if (sdmmc_get_bus_width(storage->sdmmc) == SDMMC_BUS_WIDTH_8 ||
		(sdmmc_get_bus_width(storage->sdmmc) == SDMMC_BUS_WIDTH_4
		&& card_type & EXT_CSD_CARD_TYPE_HS200_1_8V
		&& (type == SDHCI_TIMING_MMC_HS400 || type == SDHCI_TIMING_MMC_HS200)))
		return _mmc_storage_enable_HS200(storage);

out:
	if (card_type & EXT_CSD_CARD_TYPE_HS_52)
		return _mmc_storage_enable_HS(storage, 1);

	return 1;
}

static int _mmc_storage_enable_bkops(sdmmc_storage_t *storage)
{
	if (!_mmc_storage_switch(storage, SDMMC_SWITCH(MMC_SWITCH_MODE_SET_BITS, EXT_CSD_BKOPS_EN, EXT_CSD_BKOPS_LEVEL_2)))
		return 0;

	return _sdmmc_storage_check_status(storage);
}

int sdmmc_storage_init_mmc(sdmmc_storage_t *storage, sdmmc_t *sdmmc, u32 bus_width, u32 type)
{
	memset(storage, 0, sizeof(sdmmc_storage_t));
	storage->sdmmc = sdmmc;
	storage->rca = 2; //TODO: this could be a config item.

	if (!sdmmc_init(sdmmc, SDMMC_4, SDMMC_POWER_1_8, SDMMC_BUS_WIDTH_1, SDHCI_TIMING_MMC_ID, SDMMC_POWER_SAVE_DISABLE))
		return 0;
DPRINTF("[MMC] after init\n");

	usleep(1000 + (74000 + sdmmc->divisor - 1) / sdmmc->divisor);

	if (!_sdmmc_storage_go_idle_state(storage))
		return 0;
DPRINTF("[MMC] went to idle state\n");

	if (!_mmc_storage_get_op_cond(storage, SDMMC_POWER_1_8))
		return 0;
DPRINTF("[MMC] got op cond\n");

	if (!_sdmmc_storage_get_cid(storage, storage->raw_cid))
		return 0;
DPRINTF("[MMC] got cid\n");

	if (!_mmc_storage_set_relative_addr(storage))
		return 0;
DPRINTF("[MMC] set relative addr\n");

	if (!_sdmmc_storage_get_csd(storage, storage->raw_csd))
		return 0;
DPRINTF("[MMC] got csd\n");
	_mmc_storage_parse_csd(storage);

	if (!sdmmc_setup_clock(storage->sdmmc, SDHCI_TIMING_MMC_LS26))
		return 0;
DPRINTF("[MMC] after setup clock\n");

	if (!_sdmmc_storage_select_card(storage))
		return 0;
DPRINTF("[MMC] card selected\n");

	if (!_sdmmc_storage_set_blocklen(storage, 512))
		return 0;
DPRINTF("[MMC] set blocklen to 512\n");

	u32 *csd = (u32 *)storage->raw_csd;
	//Check system specification version, only version 4.0 and later support below features.
	if (unstuff_bits(csd, 122, 4) < CSD_SPEC_VER_4)
	{
		storage->sec_cnt = (1 + unstuff_bits(csd, 62, 12)) << (unstuff_bits(csd, 47, 3) + 2);
		return 1;
	}

	if (!_mmc_storage_switch_buswidth(storage, bus_width))
		return 0;
DPRINTF("[MMC] switched buswidth\n");
	u8 buf[512];
	memset(buf, 0, sizeof(buf));
	if (!_mmc_storage_get_ext_csd(storage, buf))
		return 0;
DPRINTF("[MMC] got ext_csd\n");

	_mmc_storage_parse_cid(storage); //This needs to be after csd and ext_csd

	/* When auto BKOPS is enabled the mmc device should be powered all the time until we disable this and check status.
	   Disable it for now until BKOPS disable added to power down sequence at sdmmc_storage_end().
	   Additionally this works only when we put the device in idle mode which we don't after enabling it. */
	if (0 && storage->ext_csd.bkops & 0x1 && !(storage->ext_csd.bkops_en & EXT_CSD_BKOPS_LEVEL_2))
	{
		_mmc_storage_enable_bkops(storage);
DPRINTF("[MMC] BKOPS enabled\n");
	}

	if (!_mmc_storage_enable_highspeed(storage, storage->ext_csd.card_type, type))
		return 0;
DPRINTF("[MMC] succesfully switched to HS mode\n");

	sdmmc_card_clock_powersave(storage->sdmmc, SDMMC_POWER_SAVE_ENABLE);

	storage->initialized = 1;

	return 1;
}

int sdmmc_storage_set_mmc_partition(sdmmc_storage_t *storage, u32 partition)
{
	if (!_mmc_storage_switch(storage, SDMMC_SWITCH(MMC_SWITCH_MODE_WRITE_BYTE, EXT_CSD_PART_CONFIG, partition)))
		return 0;

	if (!_sdmmc_storage_check_status(storage))
		return 0;

	storage->partition = partition;

	return 1;
}

/*
* SD specific functions.
*/

static int _sd_storage_execute_app_cmd(sdmmc_storage_t *storage, u32 expected_state, u32 mask, sdmmc_cmd_t *cmd, sdmmc_req_t *req, u32 *blkcnt_out)
{
	u32 tmp;
	if (!_sdmmc_storage_execute_cmd_type1_ex(storage, &tmp, MMC_APP_CMD, storage->rca << 16, 0, expected_state, mask))
		return 0;

	return sdmmc_execute_cmd(storage->sdmmc, cmd, req, blkcnt_out);
}

static int _sd_storage_execute_app_cmd_type1(sdmmc_storage_t *storage, u32 *resp, u32 cmd, u32 arg, u32 check_busy, u32 expected_state)
{
	if (!_sdmmc_storage_execute_cmd_type1(storage, MMC_APP_CMD, storage->rca << 16, 0, R1_STATE_TRAN))
		return 0;

	return _sdmmc_storage_execute_cmd_type1_ex(storage, resp, cmd, arg, check_busy, expected_state, 0);
}

static int _sd_storage_send_if_cond(sdmmc_storage_t *storage)
{
	sdmmc_cmd_t cmdbuf;
	sdmmc_init_cmd(&cmdbuf, SD_SEND_IF_COND, 0x1AA, SDMMC_RSP_TYPE_5, 0);
	if (!sdmmc_execute_cmd(storage->sdmmc, &cmdbuf, 0, 0))
		return 1; // The SD Card is version 1.X

	u32 resp = 0;
	if (!sdmmc_get_rsp(storage->sdmmc, &resp, 4, SDMMC_RSP_TYPE_5))
		return 2;

	return (resp & 0xFF) == 0xAA ? 0 : 2;
}

static int _sd_storage_get_op_cond_once(sdmmc_storage_t *storage, u32 *cond, int is_version_1, int bus_low_voltage_support)
{
	sdmmc_cmd_t cmdbuf;
	// Support for Current > 150mA
	u32 arg = (~is_version_1 & 1) ? SD_OCR_XPC : 0;
	// Support for handling block-addressed SDHC cards
	arg	|= (~is_version_1 & 1) ? SD_OCR_CCS : 0;
	// Support for 1.8V
	arg |= (bus_low_voltage_support & ~is_version_1 & 1) ? SD_OCR_S18R : 0;
	// This is needed for most cards. Do not set bit7 even if 1.8V is supported.
	arg |= SD_OCR_VDD_32_33;
	sdmmc_init_cmd(&cmdbuf, SD_APP_OP_COND, arg, SDMMC_RSP_TYPE_3, 0);
	if (!_sd_storage_execute_app_cmd(storage, 0x10, is_version_1 ? 0x400000 : 0, &cmdbuf, 0, 0))
		return 0;

	return sdmmc_get_rsp(storage->sdmmc, cond, 4, SDMMC_RSP_TYPE_3);
}

static int _sd_storage_get_op_cond(sdmmc_storage_t *storage, int is_version_1, int bus_low_voltage_support)
{
	u64 timeout = get_tmr_ms() + 1500;

	while (1)
	{
		u32 cond = 0;
		if (!_sd_storage_get_op_cond_once(storage, &cond, is_version_1, bus_low_voltage_support))
			break;
		if (cond & MMC_CARD_BUSY)
		{
#ifdef EMUMMC_CONTROL
            if(LAB_ACTIVE && suite.job59 && (suite.stage63==1 || suite.stage63==3))
                suite.ocr63[suite.stage63/2]=cond;
#endif
DPRINTF("[SD] cond: %08X, lv: %d\n", cond, bus_low_voltage_support);

			if (cond & SD_OCR_CCS)
				storage->has_sector_access = 1;

			// Check if card supports 1.8V signaling.
			if (cond & SD_ROCR_S18A && bus_low_voltage_support)
			{
				//The low voltage regulator configuration is valid for SDMMC1 only.
				if (storage->sdmmc->id == SDMMC_1 &&
					_sdmmc_storage_execute_cmd_type1(storage, SD_SWITCH_VOLTAGE, 0, 0, R1_STATE_READY))
				{
					if (!sdmmc_enable_low_voltage(storage->sdmmc))
						return 0;
					storage->is_low_voltage = 1;

DPRINTF("-> switched to low voltage\n");
				}
			}
			else
			{
DPRINTF("[SD] no low voltage support\n");
			}

			return 1;
		}
		if (get_tmr_ms() > timeout)
			break;
		msleep(10); // Needs to be at least 10ms for some SD Cards
	}

	return 0;
}

static int _sd_storage_get_rca_limit(sdmmc_storage_t *storage,u32 limit35)
{
	sdmmc_cmd_t cmdbuf;
	sdmmc_init_cmd(&cmdbuf, SD_SEND_RELATIVE_ADDR, 0, SDMMC_RSP_TYPE_4, 0);

	u64 timeout = get_tmr_ms() + limit35;

	while (1)
	{
		if (!sdmmc_execute_cmd(storage->sdmmc, &cmdbuf, 0, 0))
			break;

		u32 resp = 0;
		if (!sdmmc_get_rsp(storage->sdmmc, &resp, 4, SDMMC_RSP_TYPE_4))
			break;

		if (resp >> 16)
		{
			storage->rca = resp >> 16;
			return 1;
		}

		if (!limit35 || get_tmr_ms() > timeout)
			break;
		usleep(1000);
	}

	return 0;
}

static void _sd_storage_parse_scr(sdmmc_storage_t *storage)
{
	// unstuff_bits can parse only 4 u32
	u32 resp[4];

	resp[3] = *(u32 *)&storage->raw_scr[4];
	resp[2] = *(u32 *)&storage->raw_scr[0];

	storage->scr.sda_vsn = unstuff_bits(resp, 56, 4);
	storage->scr.bus_widths = unstuff_bits(resp, 48, 4);
	if (storage->scr.sda_vsn == SCR_SPEC_VER_2)
		/* Check if Physical Layer Spec v3.0 is supported */
		storage->scr.sda_spec3 = unstuff_bits(resp, 47, 1);
	if (storage->scr.sda_spec3)
		storage->scr.cmds = unstuff_bits(resp, 32, 2);
}

int _sd_storage_get_scr(sdmmc_storage_t *storage, u8 *buf)
{
	sdmmc_cmd_t cmdbuf;
	sdmmc_init_cmd(&cmdbuf, SD_APP_SEND_SCR, 0, SDMMC_RSP_TYPE_1, 0);

	sdmmc_req_t reqbuf;
	reqbuf.buf = buf;
	reqbuf.blksize = 8;
	reqbuf.num_sectors = 1;
	reqbuf.is_write = 0;
	reqbuf.is_multi_block = 0;
	reqbuf.is_auto_cmd12 = 0;

	if (!_sd_storage_execute_app_cmd(storage, R1_STATE_TRAN, 0, &cmdbuf, &reqbuf, 0))
		return 0;

	u32 tmp = 0;
	sdmmc_get_rsp(storage->sdmmc, &tmp, 4, SDMMC_RSP_TYPE_1);
	//Prepare buffer for unstuff_bits
	for (int i = 0; i < 8; i+=4)
	{
		storage->raw_scr[i + 3] = buf[i];
		storage->raw_scr[i + 2] = buf[i + 1];
		storage->raw_scr[i + 1] = buf[i + 2];
		storage->raw_scr[i]     = buf[i + 3];
	}
	_sd_storage_parse_scr(storage);

	return _sdmmc_storage_check_result(tmp);
}

#ifdef EMUMMC_CONTROL
static void record63(sdmmc_storage_t *s,u32 arg,const u8 *b,u32 r1,u32 start,int ok){
    if(!LAB_ACTIVE || !suite.job59 || s->sdmmc->id!=SDMMC_1 || suite.stage63>=4)return;
    unsigned stage=suite.stage63,n=suite.counts63[stage]++;
    if(n>=6)return; // overflow recorded, never permit automatic continuation
    u32 *p=suite.cmd63[stage][n];
    p[0]=arg;p[1]=r1;p[2]=(u32)get_tmr_us()-start;
    p[3]=((u32)s->sdmmc->regs->hostctl2<<16)|s->sdmmc->regs->clkcon;
    if(!ok){p[0]|=0x40000000u;return;}
    p[4]=((u32)b[0]<<24)|((u32)b[1]<<16)|((u32)b[15]<<8)|b[16];
    p[5]=((u32)b[9]<<24)|((u32)b[10]<<16)|((u32)b[11]<<8)|b[13];
    p[6]=((u32)b[26]<<24)|((u32)b[27]<<16)|((u32)b[28]<<8)|b[29];
    u32 hash=2166136261u;
    for(unsigned i=0;i<64;i++)hash=(hash^b[i])*16777619u;
    p[7]=hash;
    if(stage==2 && (arg==0xffffff || (arg&0x7fffffff)==0xffffef))
        memcpy(suite.reply63[arg==0xffffff?0:1+(arg>>31)],b,64);
}
#endif

static int cmd6_raw33(sdmmc_storage_t *storage,void *buf,u32 switchcmd,u32 *diag)
{
    sdmmc_cmd_t cmdbuf;
	sdmmc_init_cmd(&cmdbuf, SD_SWITCH, switchcmd, SDMMC_RSP_TYPE_1, 0);

	sdmmc_req_t reqbuf;
	reqbuf.buf = buf;
	reqbuf.blksize = 64;
	reqbuf.num_sectors = 1;
	reqbuf.is_write = 0;
	reqbuf.is_multi_block = 0;
	reqbuf.is_auto_cmd12 = 0;

#ifdef EMUMMC_CONTROL
    u32 t63=LAB_ACTIVE?(u32)get_tmr_us():0;
#endif
    u32 tmp=0;
    int sent=sdmmc_execute_cmd(storage->sdmmc,&cmdbuf,&reqbuf,0);
    int rsp=sent && sdmmc_get_rsp(storage->sdmmc,&tmp,4,SDMMC_RSP_TYPE_1);
    int ok=rsp && _sdmmc_storage_check_result(tmp);
    if(diag){diag[0]=!sent?1:!rsp?2:!ok?3:0;diag[1]=tmp;}
#ifdef EMUMMC_CONTROL
    record63(storage,switchcmd,buf,tmp,t63,ok);
#endif
    return ok;
}

int _sd_storage_switch_get(sdmmc_storage_t *storage, void *buf)
{
    return cmd6_raw33(storage,buf,0xffffffu,0);
}
int _sd_storage_switch(sdmmc_storage_t *storage, void *buf, int mode, int group, u32 arg)
{
    u32 word=((u32)mode<<31) | (0x00ffffffu & ~(15u<<(group*4))) | (arg<<(group*4));
    return cmd6_raw33(storage,buf,word,0);
}

void _sd_storage_set_current_limit(sdmmc_storage_t *storage, u16 current_limit, u8 *buf)
{
	u32 pwr = SD_SET_CURRENT_LIMIT_200;

	if (current_limit & SD_MAX_CURRENT_800)
		pwr = SD_SET_CURRENT_LIMIT_800;
	else if (current_limit & SD_MAX_CURRENT_600)
		pwr = SD_SET_CURRENT_LIMIT_600;
	else if (current_limit & SD_MAX_CURRENT_400)
		pwr = SD_SET_CURRENT_LIMIT_400;

	_sd_storage_switch(storage, buf, SD_SWITCH_SET, 3, pwr);

	if (((buf[15] >> 4) & 0x0F) == pwr)
	{
		switch (pwr)
		{
		case SD_SET_CURRENT_LIMIT_800:
DPRINTF("[SD] power limit raised to 800mA\n");
			break;

		case SD_SET_CURRENT_LIMIT_600:
DPRINTF("[SD] power limit raised to 600mA\n");
			break;

		case SD_SET_CURRENT_LIMIT_400:
DPRINTF("[SD] power limit raised to 400mA\n");
			break;

		default:
		case SD_SET_CURRENT_LIMIT_200:
DPRINTF("[SD] power limit defaulted to 200mA\n");
			break;
		}
	}
}

int _sd_storage_enable_highspeed(sdmmc_storage_t *storage, u32 hs_type, u8 *buf)
{
	if (!_sd_storage_switch(storage, buf, SD_SWITCH_CHECK, 0, hs_type))
		return 0;
DPRINTF("[SD] supports (U)HS mode: %d\n", buf[16] & 0xF);

	u32 type_out = buf[16] & 0xF;
	if (type_out != hs_type)
		return 0;
DPRINTF("[SD] supports selected (U)HS mode\n");

	u16 total_pwr_consumption = ((u16)buf[0] << 8) | buf[1];
DPRINTF("[SD] total max current: %d\n", total_pwr_consumption);

	if (total_pwr_consumption <= 800)
	{
		if (!_sd_storage_switch(storage, buf, SD_SWITCH_SET, 0, hs_type))
			return 0;

		if (type_out != (buf[16] & 0xF))
			return 0;

		return 1;
	}
DPRINTF("[SD] card max current over limit\n");

	return 0;
}

#ifdef EMUMMC_DDR200_V5
// CMD6 group 3. Restrict the alternative to capabilities on both sides.
static int v5_setup_drive(sdmmc_storage_t *storage, u8 *buf)
{
	sdmmc_t *h = storage->sdmmc;
	deep.card_drv = buf[9] & 15;
	deep.host_drv = 1 | ((h->regs->capareg_1 >> 3) & 14);
	deep.drive = 0;
#ifdef EMUMMC_DDR200_V6
	if (!deep.requested) return 1;
	if (deep.requested > 3 || !(deep.card_drv & deep.host_drv & BIT(deep.requested))) return 0;
#else
	if (!deep.retrain) return 1;
#endif
	for (unsigned type=1; type<=3; type++) {
#ifdef EMUMMC_DDR200_V6
		if (type != deep.requested) continue;
#endif
		if (!(deep.card_drv & deep.host_drv & BIT(type))) continue;
		if (!_sd_storage_switch(storage,buf,SD_SWITCH_CHECK,2,type) ||
		    (buf[15]&15) != type || (((u32)buf[0]<<8)|buf[1]) > 800) return 0;
		if (!_sd_storage_switch(storage,buf,SD_SWITCH_SET,2,type) ||
		    (buf[15]&15) != type) return 0;
		h->regs->hostctl2 = (h->regs->hostctl2 & ~0x30u) | (type<<4);
		if ((h->regs->hostctl2 & 0x30) != (type<<4)) return 0;
		deep.drive = type;
		break;
	}
	return 1;
}
#endif

#ifdef EMUMMC_CONTROL
#include "drive54.inc"
// Called synchronously from a quiesced diagnostic with the storage lock held.
// Keep the original wake, drift and DMA guards on every single transfer.
extern sdmmc_storage_t sd_storage;
int lab56_read(sdmmc_t *h,u32 *p){
    sdmmc_storage_t *s=&sd_storage;
    if(!LAB_ACTIVE || !suite.window53 || !suite.base56 || !suite.scratch56 ||
       s->sdmmc!=h || !s->initialized || !s->is_low_voltage || !s->rca ||
       s->csd.busspeed!=104 || !wake166_idle(h) || deep.confirmed<8 ||
       deep.confirmed<deep.minimum || deep.locked_trim || deep.parked || deep.resume_reason ||
       deep.idle_error || deep.read_errors || deep.write_errors || deep.drift || deep.trip ||
       deep.trace.why || !deep.cal_runs || deep.cal_failed || deep.missed ||
       !_sdmmc_storage_check_status(s))return 16;
    u32 start=get_tmr_us(),err=0;
    s->csd.busspeed=LAB_SPEED;
    for(unsigned i=0;i<4;i++){
        if((u32)get_tmr_us()-deep.trace.start>=2400000 || get_tmr_us()-deep.search_start>=1200000 ||
           (u32)get_tmr_us()-start>=80000){err=2;break;}
        if(!wake166_idle(h) || h->regs->errintsts || PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)!=p[1] ||
           CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE)!=p[15] ||
           !(APB_MISC(APB_MISC_GP_SDMMC1_CLK_LPBK_CONTROL)&1) ||
           (h->regs->autocalcfg&0xa0007f7fu)!=0x20000606u || (h->regs->autocalsts&0x80000000u)){
            err=16;break;
        }
        for(u32 k=0;k<8192;k++)suite.scratch56[k]=(u8)~suite.base56[k];
        if(!v4_probe(s,suite.scratch56) || h->regs->errintsts){err=17;break;}
        u32 hash=2166136261u;
        for(u32 k=0;k<8192;k++)hash=(hash^suite.scratch56[k])*16777619u;
        p[8+i]=hash;
        if(memcmp(suite.base56,suite.scratch56,8192)){err=18;break;}
        p[6]++;
    }
    if(!err && (!wake166_idle(h) || !_sdmmc_storage_check_status(s)))err=16;
    s->csd.busspeed=104; // bookkeeping only. Caller must recover SDR before returning to FS.
    p[7]=(u32)get_tmr_us()-start;
    return err;
}
#include "entry57.inc"
static void phase56(sdmmc_t *h,unsigned k){
    if(!LAB_ACTIVE || !suite.window53)return;
    u32 *v=suite.transition[!!LAB_DIRECT][k];
    v[0]=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
    v[1]=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
    v[2]=h->regs->venclkctl;v[3]=((u32)h->regs->hostctl2<<16)|h->regs->clkcon;
    v[4]=PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK)|((APB_MISC(APB_MISC_GP_SDMMC1_CLK_LPBK_CONTROL)&1)<<16);
    v[5]=h->regs->autocalsts;
}
#endif
#ifdef SDREC
#include "cache29.inc"
#endif
static int _sd_storage_enable_ddr200(sdmmc_storage_t *storage, u8 *buf)
{
	u32 cmd_system = UHS_DDR200_BUS_SPEED;

	#ifdef EMUMMC_CONTROL
    unsigned init63=(LAB_ACTIVE && LAB_DIRECT && suite.job59)?suite.cfg62>>17:0;
    if(init63){
        if(init63==3)usleep(1000);
        if(!_sd_storage_switch_get(storage,buf) || !(buf[10]&0x40) ||
           (buf[15]&15) || buf[16]!=UHS_SDR104_BUS_SPEED || !(buf[9]&1) ||
           (((u32)buf[0]<<8)|buf[1])>800){suite.reason=21;return -1;}
    }
    if(!edge57(storage->sdmmc,1))return -1;
#endif
    START30(check30);
    // Check whether the card advertises the DDR200 vendor command system.
	// Return 0 for "not supported" so the caller can fall back to SDR104.
#ifdef EMUMMC_CONTROL
    if(init63<2)
#endif
    if (!_sd_storage_switch(storage, buf, SD_SWITCH_CHECK, SD_SWITCH_GRP_CMDSYS, cmd_system))
        return 0;
#ifdef EMUMMC_CONTROL
    if(!drive54_select(storage,buf))return -1;
    if(LAB_ACTIVE){
        u32 *out=suite.cmd6[LAB_DIRECT?1:0][0];
        for(unsigned k=0;k<5;k++){
            const u8 *v=buf+k*4;
            out[k]=((u32)v[0]<<24)|((u32)v[1]<<16)|((u32)v[2]<<8)|v[3];
        }
    }
#endif
	g_emummc_ddr200_diag |= EMUMMC_DDR200_DIAG_CHECK_OK;
	DPRINTF("[SD] DDR200 function: %d\n", (buf[16] >> 4) & 0xF);
	if (((buf[16] >> 4) & 0xF) != cmd_system)
		return 0;
	g_emummc_ddr200_diag |= EMUMMC_DDR200_DIAG_SUPPORTED;

	u16 total_pwr_consumption = ((u16)buf[0] << 8) | buf[1];
	DPRINTF("[SD] DDR200 total max power: %d\n", total_pwr_consumption);
	if (total_pwr_consumption > 800)
	{
		DPRINTF("[SD] DDR200 card max power over limit\n");
		return 0;
	}
	g_emummc_ddr200_diag |= EMUMMC_DDR200_DIAG_POWER_OK;

	#ifdef EMUMMC_CONTROL
    if(!edge57(storage->sdmmc,2))return -1;
#endif
    // From here on the card is being switched: any failure is fatal for this
	// init attempt and the outer retry logic will power-cycle and fall back.
    END30(check30,15);
    START30(set30);
    if (!_sd_storage_switch(storage, buf, SD_SWITCH_SET, SD_SWITCH_GRP_CMDSYS, cmd_system))
		return -1;
#ifdef EMUMMC_CONTROL
    if(LAB_ACTIVE){
        u32 *out=suite.cmd6[LAB_DIRECT?1:0][1];
        for(unsigned k=0;k<5;k++){
            const u8 *v=buf+k*4;
            out[k]=((u32)v[0]<<24)|((u32)v[1]<<16)|((u32)v[2]<<8)|v[3];
        }
    }
    if(!drive54_confirm(buf))return -1;
    if(!edge57(storage->sdmmc,3))return -1;
    phase56(storage->sdmmc,1);
#endif
	if (((buf[16] >> 4) & 0xF) != cmd_system)
		return -1;
    END30(set30,11);
	g_emummc_ddr200_diag |= EMUMMC_DDR200_DIAG_SET_OK;
	DPRINTF("[SD] card accepted DDR200\n");

#ifdef EMUMMC_FIXED_DDR166
	// Select only the validated clock pairs. Never reprogram the shared PLL.
#ifdef EMUMMC_CONTROL
    if (deep.fast && (!storage->sdmmc->t210b01 || deep.cap!=200)) return -1;
#endif
    if (!sdmmc_setup_clock(storage->sdmmc,
#ifdef EMUMMC_CONTROL
        LAB_DIRECT && LAB_ACTIVE && deep.fast ? SDHCI_TIMING_UHS_DDR200 :
#endif
        LAB_TIMING))
#else
	if (!sdmmc_setup_clock(storage->sdmmc, SDHCI_TIMING_UHS_DDR200))
#endif
		return -1;
	g_emummc_ddr200_diag |= EMUMMC_DDR200_DIAG_CLOCK_OK;
	DPRINTF("[SD] after setup clock DDR200\n");

	#ifdef EMUMMC_CONTROL
    if(!edge57(storage->sdmmc,4))return -1;
    phase56(storage->sdmmc,2);
#endif
#ifdef SDREC
    deep.scan_us22=deep.reset_ticks23=deep.avail_ticks23=deep.points23=deep.slow24=deep.peak24=0;
    END30(set30,12);
    const u32 started22=(u32)get_tmr_us();
#endif
#ifdef SDREC
#ifndef DEEP_TEST
    bool waking38=deep.wake29==1 || deep.wake29==2;
    uint64_t idleStart38=waking38?idle38():0;
#endif
    int hit29=lookup29(storage);
#ifndef DEEP_TEST
    if(waking38 && hit29)reportIdle38(idleStart38);
#endif
    int trained=hit29 ? hit29>0 :
#else
    int trained=
#endif
        sdmmc_tuning_execute(storage->sdmmc, SDHCI_TIMING_UHS_DDR200, MMC_SEND_TUNING_BLOCK);
#ifdef SDREC
    const u32 elapsed22=(u32)get_tmr_us()-started22;
    rec_push(EV_TRAIN_US,elapsed22);
    END30(set30,13);
    if (trained) {
        rec_push(EV_SCAN_US,deep.scan_us22);
        if (deep.points23 && deep.points23==deep.rounds26*128) {
            rec_push(EV_RESET_US,(u64)deep.reset_ticks23*5/96);
            rec_push(EV_AVAIL_US,(u64)deep.avail_ticks23*5/96);
            rec_push(EV_WAIT_STATS,(deep.slow24<<16)|((deep.peak24*5/96)&65535));
        }
    }
#endif
#ifdef EMUMMC_CONTROL
    if (LAB_DIRECT && LAB_ACTIVE) return -1;
#endif
    if (!trained) return -1;
	g_emummc_ddr200_diag |= EMUMMC_DDR200_DIAG_TUNING_OK;
	DPRINTF("[SD] after tuning DDR200\n");

	if (!_sdmmc_storage_check_status(storage))
		return -1;
    END30(set30,14);
	g_emummc_ddr200_diag |= EMUMMC_DDR200_DIAG_STATUS_OK;
#ifdef EMUMMC_DDR200_V4
#ifdef EMUMMC_FIXED_DDR166
	if (storage->sdmmc->divisor != LAB_DIV) return -1;
	storage->csd.busspeed = LAB_SPEED;
#else
	storage->csd.busspeed = storage->sdmmc->divisor == 166400 ? 166 : 200;
#endif
#else
	storage->csd.busspeed = 200;
#endif
	return 1;
}

#ifdef EMUMMC_WAKE166
// Called only under the existing lock, on a read after an SDR baseline.
// Preserve the RCA selected by FS. Never issue CMD0 on the success path.
int wake166_promote(sdmmc_storage_t *storage)
{
	static u8 buf[64] __attribute__((aligned(64)));
	sdmmc_t *h=storage->sdmmc;
	deep.inplace=1;
	g_emummc_ddr200_diag=EMUMMC_DDR200_DIAG_TRIED;
	if ((deep.fast && !h->t210b01) || !storage->initialized || !storage->rca || storage->csd.busspeed!=104 ||
	    !storage->is_low_voltage || !wake166_idle(h) ||
	    CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1)!=0x60000000u ||
	    (h->regs->hostctl2 & 0x7f)!=11 || !_sdmmc_storage_check_status(storage)) return 0;
	sdmmc_card_clock_powersave(h,SDMMC_POWER_SAVE_DISABLE);
	usleep(2);
	u32 *entry=suite.entry[LAB_DIRECT?1:0];
    if(LAB_ACTIVE) {
        entry[0]=CLOCK(CLK_RST_CONTROLLER_CLK_SOURCE_SDMMC1);
        entry[1]=CLOCK(CLK_RST_CONTROLLER_PLLC4_BASE);
        entry[2]=h->regs->hostctl2;entry[3]=h->regs->venclkctl;
        entry[4]=h->regs->ventunctl0;entry[5]=h->regs->autocalsts;
        entry[6]=h->regs->venmiscctl;entry[7]=h->regs->hostctl;
        entry[8]=h->regs->prnsts;entry[9]=h->regs->clkcon;
        entry[10]=h->regs->pwrcon;entry[11]=h->regs->veniotrimctl;
    }
    if(LAB_ACTIVE){
        u32 *pins=suite.pins[LAB_DIRECT?1:0];
        pins[0]=PINMUX_AUX(PINMUX_AUX_SDMMC1_CLK);pins[1]=PINMUX_AUX(PINMUX_AUX_SDMMC1_CMD);
        pins[2]=PINMUX_AUX(PINMUX_AUX_SDMMC1_DAT0);pins[3]=PINMUX_AUX(PINMUX_AUX_SDMMC1_DAT1);
        pins[4]=PINMUX_AUX(PINMUX_AUX_SDMMC1_DAT2);pins[5]=PINMUX_AUX(PINMUX_AUX_SDMMC1_DAT3);
    }
    if(LAB_ACTIVE && suite.job59){
        suite.stage63=LAB_DIRECT?2:0;
        suite.when63[suite.stage63]=(u32)get_tmr_us()-deep.trace.start;
    }
    phase56(h,0);
    START30(cmd30);
    int result=_sd_storage_enable_ddr200(storage,buf);
    END30(cmd30,10);
    if(LAB_ACTIVE && suite.job59){
        suite.stage63=LAB_DIRECT?3:1;
        suite.when63[suite.stage63]=(u32)get_tmr_us()-deep.trace.start;
    }
    if(!restore57(h) || (LAB_DIRECT && LAB_ACTIVE))result=-1;
#ifdef SDREC
    if(result<=0)invalidate29();
#endif
	if (result==0) sdmmc_card_clock_powersave(h,SDMMC_POWER_SAVE_ENABLE);
	deep.inplace=result>0 ? 2 : result==0 ? 3 : 4;
	return result;
}
#endif

#ifdef SDREC
#include "warm35.inc"
#include "lower28.inc"
#endif
int _sd_storage_enable_uhs_low_volt(sdmmc_storage_t *storage, u32 type, u8 *buf)
{
	if (sdmmc_get_bus_width(storage->sdmmc) != SDMMC_BUS_WIDTH_4)
		return 0;

	if (!_sd_storage_switch_get(storage, buf))
		return 0;
	//gfx_hexdump(0, (u8 *)buf, 64);

	u8  access_mode = buf[13];
	u16 current_limit = buf[7] | buf[6] << 8;
#ifdef EMUMMC_DDR200_V5
	if (type == SDHCI_TIMING_UHS_DDR200 && !v5_setup_drive(storage,buf)) {
		deep.tune_stop = 7;
		return 0;
	}
#endif
DPRINTF("[SD] access: %02X, current: %02X\n", access_mode, current_limit);

	// Try to raise the current limit to let the card perform better.
	_sd_storage_set_current_limit(storage, current_limit, buf);

	// DDR200 is a vendor mode; try it first and fall back to SDR104.
	if (type == SDHCI_TIMING_UHS_DDR200)
	{
		g_emummc_ddr200_diag = EMUMMC_DDR200_DIAG_TRIED;
		int ddr200_res = _sd_storage_enable_ddr200(storage, buf);
		if (ddr200_res > 0)
			return 1;
#ifdef EMUMMC_DDR200_FORCE_ONLY
		// Diagnostic build: fail the SD init instead of falling back.
		return 0;
#else
#ifdef EMUMMC_DDR200_V5
		if (deep.drive) return 0; // Reset card before returning to default SDR drive.
#endif
		if (ddr200_res < 0)
			return 0;
		type = SDHCI_TIMING_UHS_SDR104;
#endif
	}

	u32 hs_type = 0;
	switch (type)
	{
	case SDHCI_TIMING_UHS_SDR104:
	case SDHCI_TIMING_UHS_SDR82:
		// Fall through if not supported.
		if (access_mode & SD_MODE_UHS_SDR104)
		{
			hs_type = UHS_SDR104_BUS_SPEED;
DPRINTF("[SD] bus speed set to SDR104\n");
			switch (type)
			{
			case SDHCI_TIMING_UHS_SDR104:
				storage->csd.busspeed = 104;
				break;
			case SDHCI_TIMING_UHS_SDR82:
				storage->csd.busspeed = 82;
				break;
			}
			break;
		}
	case SDHCI_TIMING_UHS_SDR50:
		if (access_mode & SD_MODE_UHS_SDR50)
		{
			type = SDHCI_TIMING_UHS_SDR50;
			hs_type = UHS_SDR50_BUS_SPEED;
DPRINTF("[SD] bus speed set to SDR50\n");
			storage->csd.busspeed = 50;
			break;
		}
	case SDHCI_TIMING_UHS_SDR25:
		if (access_mode & SD_MODE_UHS_SDR25)
		{
			type = SDHCI_TIMING_UHS_SDR25;
			hs_type = UHS_SDR25_BUS_SPEED;
DPRINTF("[SD] bus speed set to SDR25\n");
			storage->csd.busspeed = 25;
			break;
		}
	case SDHCI_TIMING_UHS_SDR12:
		if (!(access_mode & SD_MODE_UHS_SDR12))
			return 0;
		type = SDHCI_TIMING_UHS_SDR12;
		hs_type = UHS_SDR12_BUS_SPEED;
DPRINTF("[SD] bus speed set to SDR12\n");
		storage->csd.busspeed = 12;
		break;

	default:
		return 0;
		break;
	}

	if (!_sd_storage_enable_highspeed(storage, hs_type, buf))
		return 0;
DPRINTF("[SD] card accepted UHS\n");
	if (!sdmmc_setup_clock(storage->sdmmc, type))
		return 0;
DPRINTF("[SD] after setup clock\n");
	if (!sdmmc_tuning_execute(storage->sdmmc, type, MMC_SEND_TUNING_BLOCK))
		return 0;
DPRINTF("[SD] after tuning\n");
	return _sdmmc_storage_check_status(storage);
}

int _sd_storage_enable_hs_high_volt(sdmmc_storage_t *storage, u8 *buf)
{
	if (!_sd_storage_switch_get(storage, buf))
		return 0;
	//gfx_hexdump(0, (u8 *)buf, 64);

	u8  access_mode = buf[13];
	u16 current_limit = buf[7] | buf[6] << 8;

	// Try to raise the current limit to let the card perform better.
	_sd_storage_set_current_limit(storage, current_limit, buf);

	if (!(access_mode & SD_MODE_HIGH_SPEED))
		return 1;

	if (!_sd_storage_enable_highspeed(storage, HIGH_SPEED_BUS_SPEED, buf))
		return 0;

	if (!_sdmmc_storage_check_status(storage))
		return 0;

	return sdmmc_setup_clock(storage->sdmmc, SDHCI_TIMING_SD_HS25);
}

static void _sd_storage_parse_cid(sdmmc_storage_t *storage)
{
	u32 *raw_cid = (u32 *)&(storage->raw_cid);

	storage->cid.manfid = unstuff_bits(raw_cid, 120, 8);
	storage->cid.oemid  = unstuff_bits(raw_cid, 104, 16);
	storage->cid.prod_name[0] = unstuff_bits(raw_cid, 96, 8);
	storage->cid.prod_name[1] = unstuff_bits(raw_cid, 88, 8);
	storage->cid.prod_name[2] = unstuff_bits(raw_cid, 80, 8);
	storage->cid.prod_name[3] = unstuff_bits(raw_cid, 72, 8);
	storage->cid.prod_name[4] = unstuff_bits(raw_cid, 64, 8);
	storage->cid.hwrev  = unstuff_bits(raw_cid, 60, 4);
	storage->cid.fwrev  = unstuff_bits(raw_cid, 56, 4);
	storage->cid.serial = unstuff_bits(raw_cid, 24, 32);
	storage->cid.month  = unstuff_bits(raw_cid, 8, 4);
	storage->cid.year   = unstuff_bits(raw_cid, 12, 8) + 2000;
}

static void _sd_storage_parse_csd(sdmmc_storage_t *storage)
{
	u32 *raw_csd = (u32 *)&(storage->raw_csd);

	storage->csd.structure = unstuff_bits(raw_csd, 126, 2);
	storage->csd.cmdclass  = unstuff_bits(raw_csd, 84, 12);
	storage->csd.read_blkbits  = unstuff_bits(raw_csd, 80, 4);
	storage->csd.write_protect = unstuff_bits(raw_csd, 12, 2);
	switch(storage->csd.structure)
	{
	case 0:
		storage->csd.capacity = (1 + unstuff_bits(raw_csd, 62, 12)) << (unstuff_bits(raw_csd, 47, 3) + 2);
		break;

	case 1:
		storage->csd.c_size = (1 + unstuff_bits(raw_csd, 48, 22));
		storage->csd.capacity = storage->csd.c_size << 10;
		storage->csd.read_blkbits = 9;
		break;
	}
}

static bool _sdmmc_storage_get_low_voltage_support(u32 bus_width, u32 type)
{
	switch (type)
	{
	case SDHCI_TIMING_UHS_SDR12:
	case SDHCI_TIMING_UHS_SDR25:
	case SDHCI_TIMING_UHS_SDR50:
	case SDHCI_TIMING_UHS_SDR104:
	case SDHCI_TIMING_UHS_SDR82:
	case SDHCI_TIMING_UHS_DDR50:
	case SDHCI_TIMING_UHS_DDR200:
		if (bus_width == SDMMC_BUS_WIDTH_4)
			return true;
	default:
		return false;
	}
}

__attribute__((optimize("Os"))) int sdmmc_storage_init_sd(sdmmc_storage_t *storage, sdmmc_t *sdmmc, u32 bus_width, u32 type)
{
	u8 buf[512];
	int is_version_1 = 0;

	memset(buf, 0, sizeof(buf));
	memset(storage, 0, sizeof(sdmmc_storage_t));
	storage->sdmmc = sdmmc;

	if (!sdmmc_init(sdmmc, SDMMC_1, SDMMC_POWER_3_3, SDMMC_BUS_WIDTH_1, SDHCI_TIMING_SD_ID, SDMMC_POWER_SAVE_DISABLE))
		return 0;
DPRINTF("[SD] after init\n");

	usleep(1000 + (74000 + sdmmc->divisor - 1) / sdmmc->divisor);

	if (!_sdmmc_storage_go_idle_state(storage))
		return 0;
DPRINTF("[SD] went to idle state\n");

	is_version_1 = _sd_storage_send_if_cond(storage);
	if (is_version_1 == 2)
		return 0;
DPRINTF("[SD] after send if cond\n");

	bool bus_low_voltage_support = _sdmmc_storage_get_low_voltage_support(bus_width, type);

	if (!_sd_storage_get_op_cond(storage, is_version_1, bus_low_voltage_support))
		return 0;
DPRINTF("[SD] got op cond\n");

	if (!_sdmmc_storage_get_cid(storage, storage->raw_cid))
		return 0;
DPRINTF("[SD] got cid\n");
	_sd_storage_parse_cid(storage);

	if (!_sd_storage_get_rca_limit(storage,1500))
		return 0;
DPRINTF("[SD] got rca (= %04X)\n", storage->rca);

	if (!_sdmmc_storage_get_csd(storage, storage->raw_csd))
		return 0;
DPRINTF("[SD] got csd\n");

	//Parse CSD.
	_sd_storage_parse_csd(storage);
	switch (storage->csd.structure)
	{
	case 0:
		storage->sec_cnt = storage->csd.capacity;
		break;
	case 1:
		storage->sec_cnt = storage->csd.c_size << 10;
		break;
	default:
DPRINTF("[SD] unknown CSD structure %d\n", storage->csd.structure);
		break;
	}

	if (!storage->is_low_voltage)
	{
		if (!sdmmc_setup_clock(storage->sdmmc, SDHCI_TIMING_SD_DS12))
			return 0;
DPRINTF("[SD] after setup clock\n");
	}

	if (!_sdmmc_storage_select_card(storage))
		return 0;
DPRINTF("[SD] card selected\n");

	if (!_sdmmc_storage_set_blocklen(storage, 512))
		return 0;
DPRINTF("[SD] set blocklen to 512\n");

	u32 tmp = 0;
	if (!_sd_storage_execute_app_cmd_type1(storage, &tmp, SD_APP_SET_CLR_CARD_DETECT, 0, 0, R1_STATE_TRAN))
		return 0;
DPRINTF("[SD] cleared card detect\n");

	if (!_sd_storage_get_scr(storage, buf))
		return 0;

	//gfx_hexdump(0, storage->raw_scr, 8);
DPRINTF("[SD] got scr\n");

	// Check if card supports a wider bus and if it's not SD Version 1.X
	if (bus_width == SDMMC_BUS_WIDTH_4 && (storage->scr.bus_widths & 4) && (storage->scr.sda_vsn & 0xF))
	{
		if (!_sd_storage_execute_app_cmd_type1(storage, &tmp, SD_APP_SET_BUS_WIDTH, SD_BUS_WIDTH_4, 0, R1_STATE_TRAN))
			return 0;

		sdmmc_set_bus_width(storage->sdmmc, SDMMC_BUS_WIDTH_4);
DPRINTF("[SD] switched to wide bus width\n");
	}
	else
	{
DPRINTF("[SD] SD does not support wide bus width\n");
	}

#ifdef EMUMMC_DDR200_FORCE_ONLY
	// Diagnostic build: a card that cannot enter 1.8V UHS mode must not boot
	// through the high-voltage HS fallback path.
	if (type == SDHCI_TIMING_UHS_DDR200 && !storage->is_low_voltage)
		return 0;
#endif

	if (storage->is_low_voltage)
	{
		if (!_sd_storage_enable_uhs_low_volt(storage, type, buf))
			return 0;
DPRINTF("[SD] enabled UHS\n");

		// Manual-tuned DDR200 keeps the card clock running; disabling clock
		// gating here also matches hekate's SD driver behavior.
		if (storage->csd.busspeed != 200
#ifdef EMUMMC_DDR200_V4
		    && storage->csd.busspeed != 166
#endif
		   )
			sdmmc_card_clock_powersave(sdmmc, SDMMC_POWER_SAVE_ENABLE);
	}
	else if (type != SDHCI_TIMING_SD_DS12 && (storage->scr.sda_vsn & 0xF) != 0)
	{
		if (!_sd_storage_enable_hs_high_volt(storage, buf))
			return 0;

DPRINTF("[SD] enabled HS\n");
		switch (bus_width)
		{
		case SDMMC_BUS_WIDTH_4:
			storage->csd.busspeed = 25;
			break;

		case SDMMC_BUS_WIDTH_1:
			storage->csd.busspeed = 6;
			break;
		}
	}

	storage->initialized = 1;

	return 1;
}

/*
* Gamecard specific functions.
*/

int _gc_storage_custom_cmd(sdmmc_storage_t *storage, void *buf)
{
	u32 resp;
	sdmmc_cmd_t cmdbuf;
	sdmmc_init_cmd(&cmdbuf, 60, 0, SDMMC_RSP_TYPE_1, 1);

	sdmmc_req_t reqbuf;
	reqbuf.buf = buf;
	reqbuf.blksize = 64;
	reqbuf.num_sectors = 1;
	reqbuf.is_write = 1;
	reqbuf.is_multi_block = 0;
	reqbuf.is_auto_cmd12 = 0;

	if (!sdmmc_execute_cmd(storage->sdmmc, &cmdbuf, &reqbuf, 0))
	{
		sdmmc_stop_transmission(storage->sdmmc, &resp);
		return 0;
	}

	if (!sdmmc_get_rsp(storage->sdmmc, &resp, 4, SDMMC_RSP_TYPE_1))
		return 0;
	if (!_sdmmc_storage_check_result(resp))
		return 0;
	return _sdmmc_storage_check_status(storage);
}

int sdmmc_storage_init_gc(sdmmc_storage_t *storage, sdmmc_t *sdmmc)
{
	memset(storage, 0, sizeof(sdmmc_storage_t));
	storage->sdmmc = sdmmc;

	if (!sdmmc_init(sdmmc, SDMMC_2, SDMMC_POWER_1_8, SDMMC_BUS_WIDTH_8, SDHCI_TIMING_MMC_HS102, SDMMC_POWER_SAVE_DISABLE))
		return 0;
DPRINTF("[gc] after init\n");

	usleep(1000 + (10000 + sdmmc->divisor - 1) / sdmmc->divisor);

	if (!sdmmc_tuning_execute(storage->sdmmc, SDHCI_TIMING_MMC_HS102, MMC_SEND_TUNING_BLOCK_HS200))
		return 0;
DPRINTF("[gc] after tuning\n");

	sdmmc_card_clock_powersave(sdmmc, SDMMC_POWER_SAVE_ENABLE);

	storage->initialized = 1;

	return 1;
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
