# SPDX-License-Identifier: GPL-2.0-only
# Compile the production pre-transfer guards, stopping before real card I/O.
from pathlib import Path
s=Path("emummc/source/emmc/sdmmc.c").read_text()
start=s.index("static int _sdmmc_storage_readwrite_ex(sdmmc_storage_t *storage,")
guard=s[start:s.index("u32 tmp = 0;",start)]
assert "wake166_ready(storage)" in guard and "deep.checked++" in guard
Path("build/pretransfer.inc").write_text(guard+"return 1;\n}\n")

# Test the actual retry loop. Replace only card I/O after all guards pass.
loop=s[s.index("static int _sdmmc_storage_readwrite(sdmmc_storage_t *storage,"):s.index("extern _sdmmc_accessor_sd sdmmc_accessor_sd;")]
assert "reinit_try:" in loop and "msleep(50)" in loop
Path("build/retry.inc").write_text(guard+"""
    transfers++;
    *blkcnt_out=num_sectors;
    return 1;
}
"""+loop)

# Keep CMD18 handling including capture before STOP, and the real retry loop.
Path("build/command.inc").write_text(s[start:s.index("#ifdef EMUMMC_DDR200_V4",s.index("reqbuf.is_auto_cmd12 = 1;",start))]+loop)
driver=Path("emummc/source/emmc/sdmmc_driver.c").read_text()
Path("build/dma.inc").write_text(driver[driver.index("static int _sdmmc_config_dma("):driver.index("static int _sdmmc_update_dma(")])

h=Path("emummc/source/emmc/sdmmc_driver.h").read_text()
Path("build/dma_helpers.inc").write_text("\n".join(l for l in h.splitlines() if l.startswith("#define SDHCI_TRNS_"))+"\n"+
    s[s.index("intptr_t sdmmc_calculate_dma_addr("):s.index("int sdmmc_calculate_dma_index(")]+
    s[s.index("int sdmmc_calculate_fitting_dma_index("):s.index("\n}",s.index("int sdmmc_calculate_fitting_dma_index("))+3])

v4=Path("emummc/source/emmc/v4_tune.inc").read_text()
v7=Path("emummc/source/emmc/v7_compare.inc").read_text()
Path("build/training.inc").write_text(
    driver[driver.index("#ifdef EMUMMC_CONTROL\nstatic void trace_failure"):driver.index("/*",driver.index("static int _sdmmc_manual_tuning_set_tap"))]+
    v4[:v4.index("#ifdef EMUMMC_DDR200_V6\n#ifdef EMUMMC_DDR200_V7")]+
    "\n#define V4_EXPECTED_SAMPLES 512u\n"+v7[:v7.index("\n}",v7.index("static int train_one("))+3])
