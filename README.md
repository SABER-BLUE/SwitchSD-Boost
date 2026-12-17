# SwitchSD-Boost

**DDR166 Idle V3** · Atmosphère 1.12.3 · Nintendo Switch emuMMC · GPL-2.0-only

An experimental high-speed microSD driver for Nintendo Switch Atmosphère emuMMC, featuring DDR166, DDR200 research, hardware-level tuning, and sleep/wake recovery.

This release targets 166.4 MHz DDR transfers. DDR200 is a research goal and is disabled in the V3 binaries.

[中文安装与回退](#安装与回退) · [English instructions](docs/EN.md) · [源码构建](docs/BUILD.md) · [发行记录](CHANGELOG.md)

本仓库保存通过一次实机待机验证的 **DDR166 Idle V3**。目标卡时钟为 166.4 MHz，卡片和控制器必须支持对应的厂商 DDR 模式。此版本无面板，不在 199.68 MHz 下探测或读写。

| 实测项目 | 记录 |
| --- | --- |
| 环境 | Mariko，HOS 23.6.0，Atmosphère 1.12.3，emuMMC |
| microSD | Kingston Canvas Go! Plus 256 GB，具体 SKU 未确认 |
| 调谐 | 12 轮采样交集宽度 20，中心 Tap 42 |
| 约 139 秒的两次快照之间 | 新增 6,345 次 DDR166 传输，未记录新增读写或中断错误 |
| 待机 | 用户确认唤醒返回原会话，驱动记录两次模式恢复成功 |

这些数据只代表上述组合的短期测试。模式恢复计数和待机次数不一定相等。其他型号、系统版本及长期数据完整性尚未验证。

## 安装与回退

> [!WARNING]
> 实验性存储驱动可能导致无法启动、待机重启或数据损坏。请先备份存档、整卡、emuMMC 和原启动文件，并准备读卡器。只在可恢复的测试卡上操作。

完全关机后，按实际启动项 **只选一行**。仓库文件位于 [prebuilt](prebuilt/) 下，安装包内则直接从 Hekate 或 fusee 文件夹开始。只复制对应文件，保留目录中其他内容。

| 启动方式 | 文件 | SD 卡目标 | 回退 |
| --- | --- | --- | --- |
| Hekate 的 pkg3 或 fss0 | [emummc.kipm](prebuilt/Hekate/bootloader/sys/emummc.kipm) | `/bootloader/sys/emummc.kipm` | 放回与当前 Hekate 匹配的原文件 |
| 直接注入或经 Hekate 链式启动 fusee.bin | [emummc.kip](prebuilt/fusee/atmosphere/emummc.kip) | `/atmosphere/emummc.kip` | 恢复原文件。原来没有该文件时移走自定义 KIP，使用原版 package3 |

不要将代码仓库整体覆盖到 SD 卡。启动或待机异常时停止测试，完全关机后用读卡器回退。保留新增的崩溃报告。

## 验证运行模式

1. 关机时将 [markers](prebuilt/markers/) 下的两个 4096 字节占位文件放入 SD 根目录。先备份同名文件，已有原始占位文件可沿用。
2. 进入目标 emuMMC，等 30 秒。用 DBI MTP 将 `DDR_A.TXT` 导出到电脑，避免提前预览 B。读卡器直接看到占位内容属于正常情况。
3. 日志首行沿用 `DDR166 FIXED v1`。检查 `idle_build=3`、`last_init_mode=166`、`inplace=2`、`compare_ok=4`、`idle_error=0`、`parks` 和 `returns` 均大于 0。若显示 104，当前处于 SDR104。出现错误时请停止测试。
4. 可选待机验证。退出游戏，关闭 DBI 并断开 USB，待机 30 秒后唤醒。同一次开机中导出 `DDR_B.TXT`。保存 [compare.html](prebuilt/compare.html) 到电脑并用浏览器打开，同时选择 A 和 B。页面离线运行。若设备重启，重新开机后的 B 无法与此前的 A 配对。

## 驱动实现

- [模式切换及调谐](emummc/source/emmc/) 在原生 FS 初始化后尝试切换。三组各 4 轮，每轮 128 个 Tap，要求共同窗口至少连续 8 点并通过扇区读回校验。
- [空闲与恢复](emummc/source/emmc/wake166.inc) 在总线空闲时关闭卡时钟并切回原 SDMMC1 时钟源。读写前检查模式变化，必要时重新调谐。没有接管系统电源管理。
- [快照](emummc/source/emuMMC/deep.c) 通过运行时读取的占位扇区提供 A/B 数据。无需 Ultrahand。
- [构建配置](flags.txt) 保留原始 V3 使用的历史宏名。部分宏含 DDR200 字样，实际目标由固定 DDR166 和 Idle166 开关决定。

## 许可与来源

衍生驱动整体按 [GNU GPL v2 only](LICENSE) 分发。保留各文件原有版权和许可证。基于 [Atmosphère 1.12.3](https://github.com/Atmosphere-NX/Atmosphere/tree/1.12.3/emummc)，感谢 m4xw、Atmosphère 团队、CTCaer、naehrwert 和 [Hekate](https://github.com/CTCaer/hekate) 项目。详见 [来源和改动](NOTICE.md)。本项目与上游及 Nintendo 无官方关联。
