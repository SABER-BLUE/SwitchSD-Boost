/*
 * Copyright (c) 2019 m4xw <m4x@m4xw.net>
 * Copyright (c) 2019 Atmosphere-NX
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
#include <stdlib.h>

#include "emummc.h"
#include "emummc_ctx.h"
#include "../utils/fatal.h"
#include "../libs/fatfs/diskio.h"

static bool sdmmc_first_init = false;
static bool storageSDinitialized = false;

// hekate sdmmmc vars
sdmmc_t sdmmc;
sdmmc_storage_t storage;
sdmmc_t sd_sdmmc;
sdmmc_storage_t sd_storage;

// init vars
bool init_done = false;
bool custom_driver = true;

// FS funcs
_sdmmc_accessor_gc sdmmc_accessor_gc;
_sdmmc_accessor_sd sdmmc_accessor_sd;
_sdmmc_accessor_nand sdmmc_accessor_nand;
_lock_mutex lock_mutex;
_unlock_mutex unlock_mutex;

// FS misc
void *sd_mutex;
void *nand_mutex;
volatile int *active_partition;
volatile Handle *sdmmc_das_handle;

// FatFS
file_based_ctxt f_emu;
static bool fat_mounted = false;

#ifdef EMUMMC_DDR200_STATUS_LOG
static bool ddr200_status_logged = false;

static void _write_ddr200_status_log(void)
{
    if (ddr200_status_logged)
        return;

    static FATFS log_fs;
    bool mounted_here = false;

    if (!fat_mounted)
    {
        if (f_mount(&log_fs, "", 1) != FR_OK)
            return;
        mounted_here = true;
    }

    FIL fp;
    if (f_open(&fp, "/emummc_ddr200_status.txt", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK)
    {
        char msg[192];
        int len = snprintf(msg, sizeof(msg),
            "emummc DDR200 status\n"
            "variant=normal+status-log\n"
            "build_force=0\n"
            "final_bus_speed_mb_s=%u\n"
            "ddr200_diag=0x%02x\n",
            (unsigned)sd_storage.csd.busspeed,
            (unsigned)g_emummc_ddr200_diag);
        if (len > 0)
        {
            UINT written = 0;
            if (len > (int)sizeof(msg) - 1)
                len = sizeof(msg) - 1;
            f_write(&fp, msg, (UINT)len, &written);
        }
        f_close(&fp);
        ddr200_status_logged = true;
    }

    if (mounted_here)
        f_mount(NULL, "", 1);
}
#endif

static void _sdmmc_ensure_device_attached(void)
{
    // This ensures that the sd device address space handle is always attached,
    // even if FS hasn't attached it
    static bool did_attach = false;
    if (!did_attach)
    {
        svcAttachDeviceAddressSpace(DeviceName_SDMMC1A, *sdmmc_das_handle);
        did_attach = true;
    }
}

static void _sdmmc_ensure_initialized(void)
{
    // First Initial init
    if (!sdmmc_first_init)
    {
        sdmmc_initialize();
        sdmmc_first_init = true;
    }
    else
    {
        // The boot sysmodule will eventually kill power to SD.
        // Detect this, and reinitialize when it happens.
        if (!init_done)
        {
            if (sdmmc_get_sd_power_enabled() == 0)
            {
#ifdef EMUMMC_DDR200_DEEP
                deep.power_restarts++;
                rec_push(EV_INIT,1);
#endif
                sdmmc_finalize();
                sdmmc_initialize();
                init_done = true;
                rec_push(EV_INIT,2);
            }
        }
    }
}

static void _file_based_update_filename(char *outFilename, unsigned int sd_path_len, unsigned int part_idx)
{
    snprintf(outFilename + sd_path_len, 3, "%02d", part_idx);
}

static void _file_based_emmc_finalize(void)
{
    if ((emuMMC_ctx.EMMC_Type == emuMMC_SD_File) && fat_mounted)
    {
        // Close all open handles.
        f_close(&f_emu.fp_boot0);
        f_close(&f_emu.fp_boot1);

        for (int i = 0; i < f_emu.parts; i++)
            f_close(&f_emu.fp_gpp[i]);

        // Force unmount FAT volume.
        f_mount(NULL, "", 1);

        fat_mounted = false;
    }
}

static void _nand_patrol_ensure_integrity(void)
{
    fs_nand_patrol_t nand_patrol;
    static bool nand_patrol_checked = false;

    if (!nand_patrol_checked)
    {
        if (emuMMC_ctx.EMMC_Type == emuMMC_SD_Raw)
        {
            unsigned int nand_patrol_sector = emuMMC_ctx.EMMC_StoragePartitionOffset + NAND_PATROL_SECTOR;
            if (!sdmmc_storage_read(&sd_storage, nand_patrol_sector, 1, &nand_patrol))
                goto out;

            // Clear nand patrol if last offset exceeds storage.
            if (nand_patrol.offset > sd_storage.sec_cnt)
            {
                memset(&nand_patrol, 0, sizeof(fs_nand_patrol_t));
                sdmmc_storage_write(&sd_storage, nand_patrol_sector, 1, &nand_patrol);
            }
        }
        else if (emuMMC_ctx.EMMC_Type == emuMMC_SD_File && fat_mounted)
        {
            FIL *fp = &f_emu.fp_boot0;
            if (f_lseek(fp, NAND_PATROL_OFFSET) != FR_OK)
                goto out;

            if (f_read_fast(fp, &nand_patrol, sizeof(fs_nand_patrol_t)) != FR_OK)
                goto out;

            // Clear nand patrol if last offset exceeds total file based size.
            if (nand_patrol.offset > f_emu.total_sect)
            {
                memset(&nand_patrol, 0, sizeof(fs_nand_patrol_t));

                if (f_lseek(fp, NAND_PATROL_OFFSET) != FR_OK)
                    goto out;

                if (f_write_fast(fp, &nand_patrol, sizeof(fs_nand_patrol_t)) != FR_OK)
                    goto out;

                f_sync(fp);
            }
        }

out:
        nand_patrol_checked = true;
    }
}

void sdmmc_finalize(void)
{
    if (!sdmmc_storage_end(&sd_storage))
        fatal_abort(Fatal_InitSD);

    storageSDinitialized = false;
}

static void _file_based_emmc_initialize(void)
{
    char path[sizeof(emuMMC_ctx.storagePath) + 0x20];
    memset(&path, 0, sizeof(path));

    memcpy(path, (void *)emuMMC_ctx.storagePath, sizeof(emuMMC_ctx.storagePath));
    strcat(path, "/eMMC/");
    int path_len = strlen(path);

    // Open BOOT0 physical partition.
    memcpy(path + path_len, "BOOT0", 6);
    if (f_open(&f_emu.fp_boot0, path, FA_READ | FA_WRITE) != FR_OK)
        fatal_abort(Fatal_FatfsFileOpen);
    if (!f_expand_cltbl(&f_emu.fp_boot0, EMUMMC_FP_CLMT_COUNT, f_emu.clmt_boot0, f_size(&f_emu.fp_boot0)))
        fatal_abort(Fatal_FatfsMemExhaustion);

    // Open BOOT1 physical partition.
    memcpy(path + path_len, "BOOT1", 6);
    if (f_open(&f_emu.fp_boot1, path, FA_READ | FA_WRITE) != FR_OK)
        fatal_abort(Fatal_FatfsFileOpen);
    if (!f_expand_cltbl(&f_emu.fp_boot1, EMUMMC_FP_CLMT_COUNT, f_emu.clmt_boot1, f_size(&f_emu.fp_boot1)))
        fatal_abort(Fatal_FatfsMemExhaustion);

    // Open handles for GPP physical partition files.
    _file_based_update_filename(path, path_len, 00);

    if (f_open(&f_emu.fp_gpp[0], path, FA_READ | FA_WRITE) != FR_OK)
        fatal_abort(Fatal_FatfsFileOpen);
    if (!f_expand_cltbl(&f_emu.fp_gpp[0], EMUMMC_FP_CLMT_COUNT, &f_emu.clmt_gpp[0], f_size(&f_emu.fp_gpp[0])))
        fatal_abort(Fatal_FatfsMemExhaustion);

    f_emu.part_size = (uint64_t)f_size(&f_emu.fp_gpp[0]) >> 9;
    f_emu.total_sect = f_emu.part_size;

    // Iterate folder for split parts and stop if next doesn't exist.
    for (f_emu.parts = 1; f_emu.parts < EMUMMC_FILE_MAX_PARTS; f_emu.parts++)
    {
        _file_based_update_filename(path, path_len, f_emu.parts);

        if (f_open(&f_emu.fp_gpp[f_emu.parts], path, FA_READ | FA_WRITE) != FR_OK)
        {
            // Check if single file.
            if (f_emu.parts == 1)
                f_emu.parts = 0;

            return;
        }

        if (!f_expand_cltbl(&f_emu.fp_gpp[f_emu.parts], EMUMMC_FP_CLMT_COUNT,
            &f_emu.clmt_gpp[f_emu.parts * EMUMMC_FP_CLMT_COUNT], f_size(&f_emu.fp_gpp[f_emu.parts])))
        {
            fatal_abort(Fatal_FatfsMemExhaustion);
        }

        f_emu.total_sect += (uint64_t)f_size(&f_emu.fp_gpp[f_emu.parts]) >> 9;
    }
}

bool sdmmc_initialize(void)
{
    if (!storageSDinitialized)
    {
        int retries = 3;
        while (retries)
        {
            if (nx_sd_initialize(false))
            {
                storageSDinitialized = true;

                // Init file based emummc.
                if ((emuMMC_ctx.EMMC_Type == emuMMC_SD_File) && !fat_mounted)
                {
                    if (f_mount(&f_emu.sd_fs, "", 1) != FR_OK)
                        fatal_abort(Fatal_InitSD);
                    else
                        fat_mounted = true;

                    _file_based_emmc_initialize();
                }

                // Check if nand patrol offset is inside limits.
                _nand_patrol_ensure_integrity();
#ifdef EMUMMC_DDR200_DEEP
                deep_register(fat_mounted);
#endif

                break;
            }

            retries--;
        }

        if (!storageSDinitialized)
            fatal_abort(Fatal_InitSD);
    }

#ifdef EMUMMC_DDR200_STATUS_LOG
    _write_ddr200_status_log();
#endif

    return storageSDinitialized;
}

sdmmc_accessor_t *sdmmc_accessor_get(int mmc_id)
{
    sdmmc_accessor_t *_this;
    switch (mmc_id)
    {
    case FS_SDMMC_EMMC:
        _this = sdmmc_accessor_nand();
        break;
    case FS_SDMMC_SD:
        _this = sdmmc_accessor_sd();
        break;
    case FS_SDMMC_GC:
        _this = sdmmc_accessor_gc();
        break;
    default:
        fatal_abort(Fatal_InvalidAccessor);
    }

    return _this;
}

void mutex_lock_handler(int mmc_id)
{
    if (custom_driver)
        lock_mutex(sd_mutex);

    lock_mutex(nand_mutex);
}

void mutex_unlock_handler(int mmc_id)
{
#ifdef EMUMMC_IDLE166
    // Keep the FS locks until the host clock has been returned.
    if (custom_driver && !v2_blocked()) {
        unsigned was=deep.parked;
        idle166_park(&sd_storage);
        if (was!=deep.parked || deep.idle_error)rec_push(EV_PARK,deep.idle_error);
    }
#endif
    unlock_mutex(nand_mutex);

    if (custom_driver)
        unlock_mutex(sd_mutex);
}

int sdmmc_nand_get_active_partition_index()
{
    switch (*active_partition)
    {
    case FS_EMMC_PARTITION_GPP:
        return 2;
    case FS_EMMC_PARTITION_BOOT1:
        return 1;
    case FS_EMMC_PARTITION_BOOT0:
        return 0;
    }

    fatal_abort(Fatal_InvalidAccessor);
}

static uint64_t emummc_read_write_inner(void *buf, unsigned int sector, unsigned int num_sectors, bool is_write)
{
    if (emuMMC_ctx.EMMC_Type == emuMMC_SD_Raw)
    {
        // raw partition sector offset: emuMMC_ctx.EMMC_StoragePartitionOffset.
        sector += emuMMC_ctx.EMMC_StoragePartitionOffset;
        // Set physical partition offset.
        sector += (sdmmc_nand_get_active_partition_index() * BOOT_PARTITION_SIZE);

        if (__builtin_expect(sector + num_sectors > sd_storage.sec_cnt, 0))
            return 0; // Out of bounds. Can only happen with Nand Patrol if resized.

        if (!is_write)
            return sdmmc_storage_read(&sd_storage, sector, num_sectors, buf);
        else
            return sdmmc_storage_write(&sd_storage, sector, num_sectors, buf);
    }

    // File based emummc.
    FIL *fp = NULL;
    switch (*active_partition)
    {
    case FS_EMMC_PARTITION_GPP:
        if (f_emu.parts)
        {
            if (__builtin_expect(sector + num_sectors > f_emu.total_sect, 0))
                return 0; // Out of bounds. Can only happen with Nand Patrol if resized.

            fp = &f_emu.fp_gpp[sector / f_emu.part_size];
            sector = sector % f_emu.part_size;

            // Special handling for reads/writes which cross file-boundaries.
            if (__builtin_expect(sector + num_sectors > f_emu.part_size, 0))
            {
                unsigned int remaining = num_sectors;
                while (remaining > 0) {
                    const unsigned int cur_sectors = MIN(remaining, f_emu.part_size - sector);

                    if (f_lseek(fp, (uint64_t)sector << 9) != FR_OK)
                        return 0; // Out of bounds.

                    if (!is_write)
                    {
                        if (f_read_fast(fp, buf, (uint64_t)cur_sectors << 9) != FR_OK)
                            return 0;
                    }
                    else
                    {
                        if (f_write_fast(fp, buf, (uint64_t)cur_sectors << 9) != FR_OK)
                            return 0;
                    }

                    buf = (char *)buf + ((uint64_t)cur_sectors << 9);
                    remaining -= cur_sectors;
                    sector = 0;
                    ++fp;
                }

                return 1;
            }
        }
        else
            fp = &f_emu.fp_gpp[0];
        break;

    case FS_EMMC_PARTITION_BOOT1:
        fp = &f_emu.fp_boot1;
        break;

    case FS_EMMC_PARTITION_BOOT0:
        fp = &f_emu.fp_boot0;
        break;
    }

    if (f_lseek(fp, (uint64_t)sector << 9) != FR_OK)
        return 0; // Out of bounds. Can only happen with Nand Patrol if resized.

    if (!is_write)
        return !f_read_fast(fp, buf, (uint64_t)num_sectors << 9);
    else
        return !f_write_fast(fp, buf, (uint64_t)num_sectors << 9);
}

// Controller open wrapper
uint64_t sdmmc_wrapper_controller_open(int mmc_id)
{
    uint64_t result;
    sdmmc_accessor_t *_this;
    _this = sdmmc_accessor_get(mmc_id);

    if (_this != NULL)
    {
        // Lock eMMC xfer while SD card is being initialized by FS.
        if (mmc_id == FS_SDMMC_SD)
            mutex_lock_handler(FS_SDMMC_EMMC); // Recursive Mutex, handler will lock SD as well if custom_driver

#ifdef EMUMMC_DDR200_V2
        if (mmc_id == FS_SDMMC_SD) v2_open_begin();
#endif
        if(mmc_id<=1)rec_push(EV_OPEN,mmc_id);
        result = _this->vtab->sdmmc_accessor_controller_open(_this);
        if(mmc_id<=1)rec_push(EV_OPEN_RC,(u32)result);
#ifdef EMUMMC_DDR200_V2
        if (mmc_id == FS_SDMMC_SD) v2_open_end(result == 0);
#endif
#ifdef EMUMMC_DDR200_DEEP
        if (mmc_id == FS_SDMMC_SD && !result) deep.open_count++;
#endif

        // Unlock eMMC.
        if (mmc_id == FS_SDMMC_SD)
            mutex_unlock_handler(FS_SDMMC_EMMC);

        return result;
    }

    fatal_abort(Fatal_OpenAccessor);
}

// Controller close wrapper
uint64_t sdmmc_wrapper_controller_close(int mmc_id)
{
    if(mmc_id<=1)rec_push(EV_CLOSE,mmc_id);
    sdmmc_accessor_t *_this;
    _this = sdmmc_accessor_get(mmc_id);

    if (_this != NULL)
    {
        if (mmc_id == FS_SDMMC_SD)
            return 0;

        if (mmc_id == FS_SDMMC_EMMC)
        {
            // Close file handles and unmount
            _file_based_emmc_finalize();

            // Close SD
            sdmmc_accessor_get(FS_SDMMC_SD)->vtab->sdmmc_accessor_controller_close(sdmmc_accessor_get(FS_SDMMC_SD));

            // Close eMMC
            return _this->vtab->sdmmc_accessor_controller_close(_this);
        }

        return _this->vtab->sdmmc_accessor_controller_close(_this);
    }

    fatal_abort(Fatal_CloseAccessor);
}

// FS read wrapper.
uint64_t sdmmc_wrapper_read(void *buf, uint64_t bufSize, int mmc_id, unsigned int sector, unsigned int num_sectors)
{
    sdmmc_accessor_t *_this;
    uint64_t read_res;

    _this = sdmmc_accessor_get(mmc_id);

    if (_this != NULL)
    {
        if (mmc_id == FS_SDMMC_EMMC || mmc_id == FS_SDMMC_SD)
        {
            rec_push(EV_LOCK_R,mmc_id);
            
#ifdef SDREC
            u64 lock30=get_tmr_us();
#endif
            mutex_lock_handler(mmc_id);
#ifdef SDREC
            u64 lock_end30=get_tmr_us();
            if(lock_end30-lock30>=1500)rec_push(EV_LOCK_US30,((u32)(lock_end30-lock30)&0x7fffffffu)|0u);
#endif
            rec_push(EV_FS_READ,((u32)mmc_id<<31)|(num_sectors&0x7fffffff));
            // Assign FS accessor to the SDMMC driver
            _current_accessor = _this;
            // Make sure we're attached to the device address space.
            _sdmmc_ensure_device_attached();
            // Make sure we're still initialized if boot killed sd card power.
#ifdef EMUMMC_DDR200_V2
            if (v2_blocked()) {
                rec_push(EV_BLOCK,__LINE__);
                mutex_unlock_handler(mmc_id);
                return FS_READ_WRITE_ERROR;
            }
#endif
            _sdmmc_ensure_initialized();
#ifdef EMUMMC_DDR200_V2
            if (!v2_before_read()) {
                rec_push(EV_BLOCK,__LINE__);
                mutex_unlock_handler(mmc_id);
                return FS_READ_WRITE_ERROR;
            }
#endif
        }

        if (mmc_id == FS_SDMMC_EMMC)
        {
            // Call hekates driver.
#ifdef EMUMMC_DDR200_DEEP
            u64 start = get_tmr_us();
            int ok = emummc_read_write_inner(buf, sector, num_sectors, false);
            deep_io(false, false, num_sectors, start, ok);
            if (ok)
#else
            if (emummc_read_write_inner(buf, sector, num_sectors, false))
#endif
            {
                mutex_unlock_handler(mmc_id);
                rec_push(EV_RETURN,mmc_id);
                return 0;
            }

            rec_push(EV_BLOCK,__LINE__);
            mutex_unlock_handler(mmc_id);
            return FS_READ_WRITE_ERROR;
        }

        if (mmc_id == FS_SDMMC_SD)
        {
            static bool first_sd_read = true;
            if (first_sd_read)
            {
                first_sd_read = false;
                if (emuMMC_ctx.EMMC_Type == emuMMC_SD_Raw)
                {
                    // Because some SD cards have issues with emuMMC's driver
                    // we currently swap to FS's driver after first SD read
                    // for raw based emuMMC.
                    // Keep the emummc driver when DDR200 was negotiated, otherwise
                    // the raw emuMMC SD path would silently fall back to the
                    // stock SDR104 driver after this first read.
                    if (sd_storage.csd.busspeed != 200
#ifdef EMUMMC_DDR200_V2
                        && !v2_owns_card() // Native card state predates our power cycle.
#endif
                       )
                    {
                        custom_driver = false;
                        // FS will handle sd mutex w/o custom driver from here on
                        unlock_mutex(sd_mutex);
                    }
                }
            }

            // Call hekate's driver.
#ifdef EMUMMC_DDR200_DEEP
            u64 start = get_tmr_us();
#ifdef EMUMMC_CONTROL
            // Only before the caller's SD read. Never use DMA scratch on writes.
            boost_read_slice();
            start=get_tmr_us();
#endif
            int ok = sdmmc_storage_read(&sd_storage, sector, num_sectors, buf);
            deep_io(true, false, num_sectors, start, ok);
#ifdef EMUMMC_CONTROL
            boost_io(buf,bufSize,sector,num_sectors,false,start,ok);
#endif
            if (ok) deep_report(buf, bufSize, sector, num_sectors);
            if (ok)
#else
            if (sdmmc_storage_read(&sd_storage, sector, num_sectors, buf))
#endif
            {
                mutex_unlock_handler(mmc_id);
                rec_push(EV_RETURN,mmc_id);
                return 0;
            }

            rec_push(EV_BLOCK,__LINE__);
            mutex_unlock_handler(mmc_id);
            return FS_READ_WRITE_ERROR;
        }

        read_res = _this->vtab->read_write(_this, sector, num_sectors, buf, bufSize, 1);
        return read_res;
    }

    fatal_abort(Fatal_ReadNoAccessor);
}

// FS write wrapper.
uint64_t sdmmc_wrapper_write(int mmc_id, unsigned int sector, unsigned int num_sectors, void *buf, uint64_t bufSize)
{
    sdmmc_accessor_t *_this;
    uint64_t write_res;

    _this = sdmmc_accessor_get(mmc_id);

    if (_this != NULL)
    {
        if (mmc_id == FS_SDMMC_EMMC)
        {
            rec_push(EV_LOCK_W,mmc_id);
            
#ifdef SDREC
            u64 lock30=get_tmr_us();
#endif
            mutex_lock_handler(mmc_id);
#ifdef SDREC
            u64 lock_end30=get_tmr_us();
            if(lock_end30-lock30>=1500)rec_push(EV_LOCK_US30,((u32)(lock_end30-lock30)&0x7fffffffu)|0x80000000u);
#endif
            rec_push(EV_FS_WRITE,((u32)mmc_id<<31)|(num_sectors&0x7fffffff));
#ifdef EMUMMC_DDR200_V2
            if (v2_blocked()) {
                rec_push(EV_BLOCK,__LINE__);
                mutex_unlock_handler(mmc_id);
                return FS_READ_WRITE_ERROR;
            }
#endif
            _current_accessor = _this;

            // Call hekates driver.
#ifdef EMUMMC_DDR200_DEEP
            u64 start = get_tmr_us();
            int ok = emummc_read_write_inner(buf, sector, num_sectors, true);
            deep_io(false, true, num_sectors, start, ok);
            if (ok)
#else
            if (emummc_read_write_inner(buf, sector, num_sectors, true))
#endif
            {
                mutex_unlock_handler(mmc_id);
                rec_push(EV_RETURN,mmc_id);
                return 0;
            }

            rec_push(EV_BLOCK,__LINE__);
            mutex_unlock_handler(mmc_id);
            return FS_READ_WRITE_ERROR;
        }

        if (mmc_id == FS_SDMMC_SD)
        {
            rec_push(EV_LOCK_W,mmc_id);
            
#ifdef SDREC
            u64 lock30=get_tmr_us();
#endif
            mutex_lock_handler(mmc_id);
#ifdef SDREC
            u64 lock_end30=get_tmr_us();
            if(lock_end30-lock30>=1500)rec_push(EV_LOCK_US30,((u32)(lock_end30-lock30)&0x7fffffffu)|0x80000000u);
#endif
            rec_push(EV_FS_WRITE,((u32)mmc_id<<31)|(num_sectors&0x7fffffff));
#ifdef EMUMMC_DDR200_V2
            if (v2_blocked()) {
                rec_push(EV_BLOCK,__LINE__);
                mutex_unlock_handler(mmc_id);
                return FS_READ_WRITE_ERROR;
            }
#endif
            _current_accessor = _this;

            // Call hekates driver.
#ifdef EMUMMC_DDR200_DEEP
            u64 start = get_tmr_us();
            int ok = sdmmc_storage_write(&sd_storage, sector, num_sectors, buf);
            deep_io(true, true, num_sectors, start, ok);
#ifdef EMUMMC_CONTROL
            boost_io(buf,bufSize,sector,num_sectors,true,start,ok);
#endif
            if (ok)
#else
            if (sdmmc_storage_write(&sd_storage, sector, num_sectors, buf))
#endif
            {
                mutex_unlock_handler(mmc_id);
                rec_push(EV_RETURN,mmc_id);
                return 0;
            }

            rec_push(EV_BLOCK,__LINE__);
            mutex_unlock_handler(mmc_id);
            return FS_READ_WRITE_ERROR;
        }

        write_res = _this->vtab->read_write(_this, sector, num_sectors, buf, bufSize, 0);
        return write_res;
    }

    fatal_abort(Fatal_WriteNoAccessor);
}

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
