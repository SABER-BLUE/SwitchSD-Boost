# R10

基于 Direct R9，增加手动升档的 CMD19 时钟门控回读、Tap 稳定等待、漏采快照、经验证的 SDR104 回退后一次有条件重训，以及中英文插件 1.0.4、模拟调谐与失败注入测试。保留既有许可与历史说明。

# R9

基于 Direct R8 与 SwitchSD-Bilingual。增加读请求结果、命令阶段与中断快照、SDMA 边界处理、S166.DIA 只读虚拟页、中英文插件 1.0.3、离线故障注入与打包验证。插件及其 libtesla 源码的许可分别见 overlay/LICENSE 和 overlay/libtesla/LICENSE。保留上游声明。

# R8

基于 Direct R7。修改 emmc/wake166.inc 中的空闲恢复检查，增加 tools/retry166.c 并扩展重试、故障注入、打包及验证脚本。保留既有许可及历史说明。

# R7

基于 Direct R6，借鉴原有 Idle V3 的卡端协议保持策略。修改 emuMMC/boost.inc、deep.h、emummc.c、v2.inc、v3.inc 和 emmc/wake166.inc，取消待机主动换档并保留硬件检查。更新测试、构建验证和打包说明。保留上游许可和历史说明。

# R6

基于 Direct R5，修改 emuMMC/emummc.c、deep.h、v2.inc、v3.inc，区分直接 SD 和 emuMMC 读取，增加唤醒后的延时、负载检查和过期取消。更新 check.c、wake_test.c、tools/test_idle166.c、pack.py 与说明。保留原有许可证和上游来源。

# R5 · 2026-12-20

基于 Direct R4 的独立驱动更新。修改 emuMMC/deep.h、boost.inc、v2.inc 和 emmc/wake166.inc，区分手动关闭与唤醒恢复。对本次启动中已经验证的 DDR166 会话，在经过 SDR104 检查后自动尝试一次重新训练。更新主机模拟、可选 Mark 协议测试和打包脚本。

# R4 · 2026-12-20

基于 Direct R3 的独立驱动更新。修改 emuMMC/v2.inc、emmc/wake166.inc 和 emmc/sdmmc.h，提前处理控制器恢复 SDR104 后的首次读取，保留先写保护及首错记录。更新模拟测试、构建与打包脚本。仅 deep.c 使用 -Os 以保持模块尺寸。

# R3 · 2026-12-20

基于 Direct R2 的独立驱动更新。修改 emuMMC/deep.h、boost.inc、v2.inc、panel166.inc 及 emmc/sdmmc.c、wake166.inc，增加首错记录及升档复查。补充主机测试和打包脚本。保留上游许可及下列历史说明。

# 来源与改动

上游基线为 Atmosphère 1.12.3 的 emummc 目录，提交 `48d32d17722d8d5785a9e35f4fdaf66df88a06a2`。保留了原始版权声明、文件内许可证、链接脚本、模块配置和 KIP 转换脚本。上游 SDMMC 实现及 DDR200 参考代码来自 Hekate。第三方文件按其原始声明保留授权。

2026-12-17 整理的 SwitchSD-Boost V3 改动涵盖 SDMMC1 时钟、SD 卡模式切换、采样窗口、读写保护、空闲时钟切换、恢复、诊断及 GNU 工具链支持。具体文件见下表。历史实验分支残留在条件编译代码中，发行配置见 flags.txt。

本脱机版本的改动和构建方法见 [README.md](README.md)。下文仅记录原始 V3 的来源。

原始归档 `switch-ddr166-idle-v3.zip` 的 SHA-256 为 `0730062f7db3341a7446aec9f008499a19ef00819f924a533b03bbb738cb4858`。对上游基线应用该归档内的 V3 补丁，补充修改日期注释。本次发布的校验值见安装压缩包内的 SHA256SUMS。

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
