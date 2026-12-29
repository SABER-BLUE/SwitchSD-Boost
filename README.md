# SwitchSD-Boost

为 Atmosphère 添加 DDR166 传输模式支持，可在 Ultrahand 面板中切换 SD 卡协议。与 SDR104 相比，DDR166 的理论顺序读写带宽提升约 **60%**。

**仅支持具备 DDR200 模式的 microSD 卡。**

> [!WARNING]
> **本驱动处于实验阶段，可能导致黑屏、卡死、数据丢失或硬件损坏，并造成财产损失。使用风险由用户自行承担，项目创建者对使用本项目造成的财产损失概不负责。**
>
> 使用前务必备份整卡、游戏存档和 emuMMC。
>
> 目前仅在 `Atmosphère 1.12.2`、`Ultrahand 2.54`、`nx-ovlloader 2.0.3` 的组合下进行过实机测试。如遇系统或插件版本不兼容，请停止使用并等待适配。

## 插件界面

| SDR104 模式 | DDR166 模式 |
| :---: | :---: |
| <a href="docs/images/R45-SDR104.png"><img src="docs/images/R45-SDR104.png" width="268" alt="当前协议为 SDR104"></a> | <a href="docs/images/R45-DDR166.png"><img src="docs/images/R45-DDR166.png" width="268" alt="成功切换至 DDR166"></a> |

## 测速截图

SwitchSD Mark v1.2.1 测速结果

**SDR104 模式**

![SDR104 未加速](docs/images/mark-a.jpg)

**DDR166 模式**

![DDR166 已加速](docs/images/mark-b.jpg)

## 工作原理

当 SD 卡总线空闲时，自定义驱动 `emummc.kipm` 通过 `CMD6` 请求 SD 卡进入 DDR 模式，并调整主机端 SDMMC1 控制器的时钟分频和传输时序，使两端的工作模式匹配。

进入 DDR 模式后，驱动通过 `CMD19` 反复读取标准调谐数据，逐个校验不同的采样位置。连续通过校验的区间称为「有效采样窗口」。驱动从窗口中选取合适的采样点，以提高传输稳定性。

最后，驱动综合检查 `CMD6` 返回的功能状态、`CMD13` 返回的卡状态和 SDMMC1 寄存器配置，并将切换后读回的数据与切换前的参考数据比对。检查完成后，插件面板会显示当前协议和切换结果。

## 使用教程

推荐使用 `Atmosphère 1.12.2`、`Ultrahand 2.5.2–2.6.5` 和 `nx-ovlloader 2.0.2–2.1.0`。推荐范围内的版本组合尚未逐一验证。

1. **下载安装包。** 前往 [Releases](https://github.com/SABER-BLUE/SwitchSD-Boost/releases/latest)，选择对应语言的完整安装包。首次安装请勿使用仅含插件的 Overlay 更新包。
2. **完全关机后取卡。** 备份整卡、游戏存档和 emuMMC，尤其要保留原有的 `bootloader/sys/emummc.kipm` 和 `bootloader/hekate_ipl.ini`。将压缩包内 `SD/` 文件夹中的**全部内容**合并到 SD 卡根目录。
3. **检查 Hekate 启动配置。** 本版本适用于通过 Hekate 直接引导 Atmosphère 的 emuMMC。首次安装时，在 `bootloader/hekate_ipl.ini` 中找到包含 `pkg3=atmosphere/package3` 和 `emummcforce=1` 的目标启动项，加入以下一行。如果已有其他 `kernel=` 设置，或使用 payload 链式启动、fusee 启动，请勿直接覆盖配置。

   ```ini
   kernel=bootloader/sleeptrace/mesosphere.bin
   ```

4. **切换协议。** 通过 Hekate 启动 emuMMC，打开 **Ultrahand → Overlays → SD Boost**。待「待机保护」显示 `READY` 后，选择「切换协议」。当「当前协议」显示 **DDR166** 时，表示切换成功。再次选择「切换协议」即可恢复默认的 **SDR104**。
5. **注意切换期间的操作。** 请勿待机、拔卡或进行大文件读写。如出现错误，请停止测试并查阅[错误码与排查指南](R44/ERROR_CODES.zh-CN.md)。
6. **恢复原版。** 完全关机后取卡，移除本次安装新增的文件，并用备份恢复原启动配置和所有被覆盖的文件。
