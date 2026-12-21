# SwitchSD-Boost · DDR166 Direct R9

**实验分支 · Hekate emuMMC · Ultrahand 1.0.3**

开机默认 SDR104。通过插件手动开启 DDR166，支持查看当前协议、训练窗口及运行读错详情。无需 BoostGuard。

> [!WARNING]
> 仅供已安装 Direct 脱机版的备用测试卡升级。请先备份整卡、存档、emuMMC 和原驱动，完全关机后再替换。此前待机崩溃尚未确认解决。使用一段时间后从 DDR166 降到 SDR104，再次升档时可能出现 **E106**，表示调谐采样未完成。请保持 SDR104 并停止本轮测试。

## 下载与安装

| 文件 | 内容 |
| --- | --- |
| [中文更新包](prebuilt/Direct-R9/SwitchSD-DDR166-Direct-R9-Update-zh-CN.zip?raw=true) | 驱动、中文插件和诊断标记 |
| [English update](prebuilt/Direct-R9/SwitchSD-DDR166-Direct-R9-Update-en.zip?raw=true) | Driver, English overlay and diagnostic marker |
| [R9 完整源码包](prebuilt/Direct-R9/SwitchSD-DDR166-Direct-R9-Source.zip?raw=true) | 对应本次构建的驱动、插件、测试和许可证 |
| [SHA256SUMS](prebuilt/Direct-R9/SHA256SUMS) | 三个压缩包的校验值 |

仅适用于 Hekate 直接加载 `bootloader/sys/emummc.kipm` 的已有 Direct 环境。选择一个语言包，合并其中的 `bootloader`、`switch` 到卡根目录，复制 `S166.DIA`，保留已有 `S166.INI` 和 `S166.REQ`。请勿整仓覆盖 SD 卡。首次安装、Idle V3 或链式启动 fusee 的用户请勿直接套用此更新。

[中文说明和回退步骤](direct-r9/README.md) · [English instructions](direct-r9/overlay/README-en.md) · [驱动源码](direct-r9/emummc/) · [插件源码](direct-r9/overlay/) · [许可与改动](direct-r9/NOTICE.md)

**Experimental update for existing Hekate Direct installations only.** Back up your card and power off before changing files. Use a spare test card. Sleep stability remains unverified. Switching back to DDR166 can fail with E106 after a downshift. Stay at SDR104 and stop testing if this occurs.

## 构建与核对

R9 的源码和脚本位于 [direct-r9](direct-r9/) 目录。按该目录下的说明准备编译工具链后运行以下命令。

```bash
cd direct-r9
bash build.sh
bash overlay/offline.sh
bash test-offline.sh
python3 pack.py
```

根目录的驱动源码、构建脚本和旧安装文件属于 [Idle V3](https://github.com/SABER-BLUE/SwitchSD-Boost/tree/ddr166-idle-v3)。两个版本的文件请勿混用。根目录的 `bash test.sh` 还会检查 R9 压缩包与对应源码。
