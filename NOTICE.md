# 来源与改动

上游基线为 Atmosphère 1.12.3 的 emummc 目录，提交 `48d32d17722d8d5785a9e35f4fdaf66df88a06a2`。保留了原始版权声明、文件内许可证、链接脚本、模块配置和 KIP 转换脚本。上游 SDMMC 实现及 DDR200 参考代码来自 Hekate。第三方文件按其原始声明保留授权。

2026-12-17 整理的 SwitchSD-Boost V3 改动涵盖 SDMMC1 时钟、SD 卡模式切换、采样窗口、读写保护、空闲时钟切换、恢复、诊断及 GNU 工具链支持。具体文件见下表。历史实验分支残留在条件编译代码中，发行配置见 flags.txt。

原始归档 `switch-ddr166-idle-v3.zip` 的 SHA-256 为 `0730062f7db3341a7446aec9f008499a19ef00819f924a533b03bbb738cb4858`。对上游基线应用该归档内的 V3 补丁，补充修改日期注释。二进制和占位文件校验值见 [SHA256SUMS](prebuilt/SHA256SUMS)。

| 修改或新增的文件 |
| --- |
| `emummc/source/emmc/nx_sd.c` |
| `emummc/source/emmc/nx_sd.h` |
| `emummc/source/emmc/sd.h` |
| `emummc/source/emmc/sdmmc.c` |
| `emummc/source/emmc/sdmmc.h` |
| `emummc/source/emmc/sdmmc_driver.c` |
| `emummc/source/emmc/sdmmc_driver.h` |
| `emummc/source/emmc/v4_tune.inc` |
| `emummc/source/emmc/v6_search.inc` |
| `emummc/source/emmc/v7_compare.inc` |
| `emummc/source/emmc/v9_pad.inc` |
| `emummc/source/emmc/wake166.inc` |
| `emummc/source/emuMMC/deep.c` |
| `emummc/source/emuMMC/deep.h` |
| `emummc/source/emuMMC/emummc.c` |
| `emummc/source/emuMMC/panel166.inc` |
| `emummc/source/emuMMC/panel_marker.inc` |
| `emummc/source/emuMMC/v2.inc` |
| `emummc/source/emuMMC/v3.inc` |
| `emummc/source/soc/clock.c` |
| `emummc/source/soc/clock.h` |
| `emummc/source/soc/gpio.c` |
| `emummc/source/soc/gpio.h` |
| `emummc/source/utils/newlib_stubs.c` |
