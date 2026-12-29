# SwitchSD-Boost · R44.10 实验分支

> **待机可能崩溃或损坏数据。仅限已备份的备用卡。** 请勿与 R10 混装。

[中文安装包](R44/SwitchSD-Boost-R44-zh-CN.zip) · [English package](R44/SwitchSD-Boost-R44-en.zip) · [安装与回退](R44/README.md) · [校验值](R44/SHA256SUMS)

当前 Switch 端源码和安装包在 [R44](R44/) 目录，包含 Ultrahand 1.1.25 和配套组件，无需电脑端程序。下方是旧版说明，仅供原 R10 用户参考。

---

# R10 旧版

> [!WARNING]
> **实验性驱动，可能导致黑屏、待机重启或数据损坏。** R10 尚未完成实机稳定性验证。请先备份整卡、存档和 emuMMC，只在备用卡上测试。

## 工作原理

SwitchSD-Boost 让你在 Ultrahand 里切换 microSD 卡的传输模式。开机默认使用 SDR104。开启 DDR166 后，驱动会扫描合适的采样时机，读回数据并核对。通过检查后才启用 DDR166，实际提速取决于卡和主机。

## 使用教程

适用于 Hekate 直接加载 Atmosphère 的 emuMMC，需安装 Ultrahand 和 ovlloader。通过 fusee 启动的环境不适用。

1. 在 [Releases](https://github.com/SABER-BLUE/SwitchSD-Boost/releases/latest) 下载[中文包](https://github.com/SABER-BLUE/SwitchSD-Boost/releases/download/v1.0.0/SwitchSD-Boost-R10-zh-CN.zip)或[英文包](https://github.com/SABER-BLUE/SwitchSD-Boost/releases/download/v1.0.0/SwitchSD-Boost-R10-en.zip)。
2. **完全关机**后取卡，备份原有的 `bootloader/sys/emummc.kipm` 和 SwitchSD 文件。将压缩包里 `SD` 文件夹**内的全部内容**合并到卡根目录，包括三个 `S166` 文件。
3. 启动 emuMMC，打开 **Ultrahand → Overlays → SwitchSD DDR166**。在「使用 DDR166」上按 **A**，等待「当前协议」显示 DDR166。再次按 **A** 可切回 SDR104。
4. 切换时不要待机、拔卡或进行大文件读写。出现[错误码](docs/R10.md)请停止测试。要恢复原版，请完全关机，恢复备份文件，移除本次新增的插件和三个 `S166` 文件。
