/*
 * Copyright (c) 2019 CTCaer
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
#include "nx_sd.h"
#ifdef EMUMMC_DDR200_V6
#include "../utils/util.h"
#endif
#include "sdmmc.h"
#include "sdmmc_driver.h"
#include "../soc/gpio.h"
#include "../libs/fatfs/ff.h"

extern sdmmc_t sd_sdmmc;
extern sdmmc_storage_t sd_storage;

static u32  sd_mode =
#ifdef EMUMMC_DDR200_V4
	SD_UHS_SDR104; // Let the stock controller open finish before DDR.
#else
	SD_UHS_DDR200;
#endif

u32 nx_sd_mode_get()
{
	return sd_mode;
}

static void _nx_sd_power_off(void)
{
	// A failed mode switch can leave the card unable to answer CMD0.
	if (!sdmmc_storage_end(&sd_storage))
		sdmmc_end(&sd_sdmmc);
}

int nx_sd_init_retry(bool power_cycle)
{
	u32 bus_width = SDMMC_BUS_WIDTH_4;
	u32 type = SDHCI_TIMING_UHS_DDR200;

	// Power cycle SD card.
	if (power_cycle)
	{
#ifdef EMUMMC_DDR200_FORCE_ONLY
		// The I/O loop already retried DDR200 once. Stop instead of downgrading.
		return 0;
#else
		if (sd_mode == SD_INIT_FAIL)
			return 0;
		sd_mode--;
		_nx_sd_power_off();
#endif
	}

	// Get init parameters.
	switch (sd_mode)
	{
	case SD_INIT_FAIL: // Reset to max.
		return 0;
	case SD_1BIT_HS25:
		bus_width = SDMMC_BUS_WIDTH_1;
		type = SDHCI_TIMING_SD_HS25;
		break;
	case SD_4BIT_HS25:
		type = SDHCI_TIMING_SD_HS25;
		break;
	case SD_UHS_SDR82:
		type = SDHCI_TIMING_UHS_SDR82;
		break;
	case SD_UHS_SDR104:
		type = SDHCI_TIMING_UHS_SDR104;
		break;
	case SD_UHS_DDR200:
		type = SDHCI_TIMING_UHS_DDR200;
		break;
	default:
		sd_mode = SD_UHS_DDR200;
	}

#ifdef EMUMMC_DDR200_DEEP
	g_emummc_ddr200_diag = 0;
	deep.window = deep.tap = deep.scans = deep.missed = deep.passes = 0;
	int result = sdmmc_storage_init_sd(&sd_storage, &sd_sdmmc, bus_width, type);
	deep_attempt(sd_mode, result);
	return result;
#else
	return sdmmc_storage_init_sd(&sd_storage, &sd_sdmmc, bus_width, type);
#endif
}

#ifdef EMUMMC_DDR200_V4
bool nx_sd_promote(void)
{
	if (sd_mode != SD_UHS_SDR104)
		return false;
#ifndef EMUMMC_WAKE166
	_nx_sd_power_off();
#endif
	sd_mode = SD_UHS_DDR200;
#ifdef EMUMMC_DDR200_V6
#ifdef EMUMMC_DDR200_V7
	deep.stages=0;
#endif
	deep.search_start = get_tmr_us();
	deep.requested = deep.retrain = deep.confirmed = deep.budget_hit = deep.scanned = 0;
	deep.tune_stop = deep.initial_win = deep.win_fast = deep.rounds = 0;
	for (unsigned d=0;d<4;d++)
		for (unsigned i=0;i<3;i++) deep.widths[d][i]=0;
#endif
#ifdef EMUMMC_WAKE166
	deep.window=deep.tap=deep.scans=deep.missed=deep.passes=0;
	int promoted=wake166_promote(&sd_storage);
	#ifdef EMUMMC_CONTROL
    if(LAB_ACTIVE) {
        if(LAB_DIRECT)suite.diag2=g_emummc_ddr200_diag;
        else deep.trace.diag=g_emummc_ddr200_diag;
    }
#endif
    deep_attempt(sd_mode,promoted>0);
	if (promoted>0) return true;
	sd_mode=SD_UHS_SDR104;
	// If CMD6 was never committed, retain the original SDR session.
	if (!promoted) return true;
	return nx_sd_initialize(true);
#else
	return nx_sd_initialize(false);
#endif
}
#endif

bool nx_sd_initialize(bool power_cycle)
{
#ifdef EMUMMC_DDR200_V4
	// I/O recovery must not retry the experimental transition.
	if (power_cycle && sd_mode == SD_UHS_DDR200)
		sd_mode = SD_UHS_SDR104;
#endif
	if (power_cycle)
		_nx_sd_power_off();

#ifdef EMUMMC_DDR200_FORCE_ONLY
	// Diagnostic build: only DDR200 is allowed; never fall back.
	return nx_sd_init_retry(false) != 0;
#endif

	int res = !nx_sd_init_retry(false);
#ifdef EMUMMC_DDR200_V5
#ifdef EMUMMC_DDR200_V6
#ifdef EMUMMC_DDR200_V7
	// Keep drive B for all comparison scans. Never retry at another strength.
#else
	// Test only mutually supported alternatives after clean, narrow scans.
	const unsigned order[] = {2,3,1};
	for (unsigned i=0;i<3 && res && sd_mode==SD_UHS_DDR200 && deep.tune_stop==4;i++) {
		const unsigned type = order[i];
		if (!(deep.card_drv & deep.host_drv & (1u<<type))) continue;
		if (get_tmr_us()-deep.search_start >= 3000000) {
			deep.budget_hit=1;
			break;
		}
		deep.requested=type;
		deep.retrain++;
		deep.tune_stop=deep.win_fast=deep.rounds=0;
		_nx_sd_power_off();
		res=!nx_sd_init_retry(false);
	}
#endif
#else
	// Only a completed but narrow sweep may receive one fresh attempt.
	if (res && sd_mode == SD_UHS_DDR200 && deep.tune_stop == 4 && !deep.retrain) {
		deep.initial_win = deep.win_fast;
		deep.retrain = 1;
		deep.tune_stop = deep.win_fast = deep.rounds = 0;
		_nx_sd_power_off();
		res = !nx_sd_init_retry(false);
	}
#endif
#endif

	while (true)
	{
		if (!res)
			return true;
		else
		{
			if (sd_mode == SD_INIT_FAIL)
				break;

			res = !nx_sd_init_retry(true);
		}
	}

	return false;
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */

#ifdef SDREC
extern int wake166_lower28(sdmmc_storage_t *,void *,void *);
int nx_sd_lower28(void *base,void *verify){
    if(sd_mode!=SD_UHS_DDR200)return 11;
    int stage=wake166_lower28(&sd_storage,base,verify);
    if(!stage){sd_mode=SD_UHS_SDR104;deep_attempt(sd_mode,1);}
    return stage;
}
#endif
