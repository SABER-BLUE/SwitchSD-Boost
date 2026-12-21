// SPDX-License-Identifier: GPL-2.0-only
// Called with the SD and NAND locks held, on an SD read boundary only.
// Use the same scratch selection as a non-DMA read, never an arbitrary index.
u32 boost_read_chunk(sdmmc_storage_t *s,u32 offset,u64 *elapsed)
{
    u32 count=256;
    if (!s->initialized || s->sec_cnt<32768 || offset>=16384 ||
        !_current_accessor || !_current_accessor->parent ||
        !sdmmc_get_sd_inserted() || !clock_sdmmc_is_not_reset_and_enabled(SDMMC_1)) return false;
    sdmmc_dma_buffer_t *b=NULL;
    for (;count>=8;count>>=1) {
        int idx=sdmmc_calculate_fitting_dma_index(_current_accessor,count);
        if (idx<0 || idx>=3) return 0;
        b=&_current_accessor->parent->dmaBuffers[idx];
        if (count<=16384-offset && b->device_addr_buffer && b->device_addr_buffer_masked &&
            b->device_addr_buffer_size>=count*512u &&
            sdmmc_calculate_dma_addr(_current_accessor,b->device_addr_buffer,count)) break;
    }
    if (count<8) return 0;
    u32 got=0;
    u64 t=get_tmr_us();
    int ok=_sdmmc_storage_readwrite_ex(s,&got,s->sec_cnt/2+offset,count,b->device_addr_buffer,0) && got==count;
    *elapsed+=get_tmr_us()-t;
    deep_command(false,count,t,ok);
    // No card contents are exposed to the panel.
    memset(b->device_addr_buffer,0,count*512u);
    if (!ok) deep.read_errors++;
    return ok?count:0;
}
