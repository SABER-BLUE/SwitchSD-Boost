# SwitchSD DDR166 · R44 / Ultrahand 1.1.15

**风险：可能黑屏、待机重启或损坏数据。仅在已备份的备用卡和 emuMMC 上测试。未通过实机稳定性验收。**

开机默认 SDR104。面板可手动开启 DDR166，配套系统模块负责待机前降档和唤醒后尝试恢复。无需连接电脑或安装 BoostGuard。模块保留原版 USB 诊断接口，请仅连接可信设备。

## 安装和使用

目标环境为 HOS 21.2.0、Atmosphère 1.12.2-master-4e3f37038、Hekate emuMMC、Ultrahand 和 ovlloader。其他组合未验证。

1. 完全关机，备份整卡、emuMMC、存档和原启动配置。选择一个语言包，将 SD 文件夹内全部内容合并到卡根目录，覆盖同名文件。请勿只替换 R10 面板。
2. 若已有匹配的 SleepTrace 配置，保持不变。否则仅在现用 bootloader/hekate_ipl.ini 中含 pkg3=atmosphere/package3 和 emummcforce=1 的目标启动项内加一行 `kernel=bootloader/sleeptrace/mesosphere.bin`。已有其他 kernel、使用 payload 链式启动或 fusee 时请勿覆盖。仍从原启动项进入。
3. 冷启动，在 HOME 空闲时以 SDR104 待机约 30 秒再唤醒。打开 Ultrahand → Overlays → SwitchSD DDR166，确认 R20 READY 后才开启 DDR166。E30、未连接或其他错误时停止测试，保持 SDR104。
4. 在 SDR104 下可选 1536、1280、1024、768、512 或 256 次采样。建议保留默认 1536。切换时不要待机、拔卡或大量读写。确认当前协议已经更新。
5. 回退时完全关机，恢复原启动配置和被覆盖文件，移除仅由此包新增的文件。

## English

Experimental. Crashes and data loss are possible. Back up the card, saves and emuMMC first. Use a spare card only. No PC app is needed. The module retains USB diagnostics. Connect only to trusted devices.

Power off and merge the contents of SD into the card root. Use the existing Hekate emuMMC entry with pkg3=atmosphere/package3 and emummcforce=1. Add `kernel=bootloader/sleeptrace/mesosphere.bin` once. Do not overwrite another kernel or use a chainloader. Cold boot, sleep on HOME for 30 seconds at SDR104 and wake. Wait for R20 READY in Ultrahand before enabling DDR166. Keep 1536 samples. Avoid sleep or heavy I/O during transitions. Stop on errors. To revert, power off, restore backups including the boot configuration and remove newly added files.

## Source and checks

https://github.com/SABER-BLUE/SwitchSD-Boost/tree/ultrahand-r44/R44

Run bash test.sh on Linux with GCC/G++ and UBSan. Build with bash build.sh (set TC and ELF2KIP), bash bridge/build.sh and bash overlay/offline.sh (devkitA64, libnx and switch-tools on PATH, DEVKITPRO set). Use bash kernel/build-kernel.sh with the Atmosphère build dependencies for the bundled source snapshot and SleepTrace patch. Copy rebuilt files into their matching prebuilt paths before running python3 package.py. The English overlay replaces the Chinese overlay at the same path.
