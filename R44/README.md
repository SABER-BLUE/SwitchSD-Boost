# SD Boost · R44.10 / Ultrahand 1.1.25 · SABER-BLUE

**风险：可能黑屏、待机重启或损坏数据。仅在已备份的备用卡和 emuMMC 上测试。未通过实机稳定性验收。**

开机默认 SDR104。面板可手动开启 DDR166，配套系统模块负责待机前降档和唤醒后尝试恢复。无需连接电脑或安装 BoostGuard。模块保留原版 USB 诊断接口，请仅连接可信设备。

## 菜单操作

单击「切换协议」后等 350 ms 确认单击。连续点击 10 次（每次间隔不超过 350 ms）可切换半透明绿色 CRT 字符画背景（112 列 × 120 行 ASCII，扫描亮带每 4.8 秒循环一次），期间不发切换协议命令。再次十击恢复默认。彩蛋开启时，选中行仅显示焦点框，主体外留空，保留图案内部的白色高光。偏好只在插件进程内保存。2 至 9 击不执行操作。确认 DDR166 后标题变为绿色 CRT 动画，回到 SDR104 恢复普通标题。过渡时间设为 80 ms，不含手势判定和实际训练时间。

## 安装和使用

已安装 R44.1 至 R44.9 时，只需退出插件并替换 `switch/.overlays/SwitchSD166.ovl`。无需覆盖已有开机偏好。

选择「切换协议」可在 SDR104 和 DDR166 之间切换。「当前协议」显示实测模式。「待机保护」显示 READY 后即可尝试升档。

目标环境为 HOS 21.2.0、Atmosphère 1.12.2-master-4e3f37038、Hekate emuMMC、Ultrahand 和 ovlloader。其他组合未验证。

1. 完全关机，备份整卡、emuMMC、存档和原启动配置。选择一个语言包，将 SD 文件夹内全部内容合并到卡根目录，覆盖同名文件。请勿只替换 R10 面板。
2. 若已有匹配的 SleepTrace 配置，保持不变。否则仅在现用 bootloader/hekate_ipl.ini 中含 pkg3=atmosphere/package3 和 emummcforce=1 的目标启动项内加一行 `kernel=bootloader/sleeptrace/mesosphere.bin`。已有其他 kernel、使用 payload 链式启动或 fusee 时请勿覆盖。仍从原启动项进入。
3. 冷启动，打开 Ultrahand → Overlays → SD Boost。看到 READY 即可开启 DDR166，无需先待机。开机只检查 SleepTrace 接口、电源管理监听和驱动状态，不能证明待机恢复正常。E30、未连接或其他错误时停止测试，保持 SDR104。
4. 在 SDR104 下可选 1536、1280、1024、768、512 或 256 次采样。建议保留默认 1536。切换时不要待机、拔卡或大量读写。确认当前协议已经更新。
5. 「开机自动 DDR166」默认关闭。开启后下次开机从 SDR104 启动，就绪约 5 秒后尝试一次。电量低于 25%、读取失败、已切换过或进入待机则跳过。以「当前协议」为准。关闭开关不会立即降档。
6. 若开机异常，完全关机后单独用包内 SD/S166.BOT 覆盖卡根目录同名文件即可禁用自动升档。完整覆盖安装包也会重置偏好。
7. 回退时完全关机，恢复原启动配置和被覆盖文件，移除仅由此包新增的文件。

## English

Tap Switch protocol once and wait 350 ms. Ten consecutive taps within 350 ms of each other toggle the green ASCII CRT background with a 4.8-second scan cycle without requesting a protocol change. Repeat to revert. The preference lasts only for this overlay process. The 80 ms title transition follows the observed mode and excludes gesture recognition and training time.

Experimental. Crashes and data loss are possible. Back up the card, saves and emuMMC first. Use a spare card only. No PC app is needed. The module retains USB diagnostics. Connect only to trusted devices.

Power off and merge the contents of SD into the card root. Use the existing Hekate emuMMC entry with pkg3=atmosphere/package3 and emummcforce=1. Add `kernel=bootloader/sleeptrace/mesosphere.bin` once. Do not overwrite another kernel or use a chainloader. Cold boot and wait for READY in Ultrahand. No initial sleep cycle is required. Readiness does not prove suspend/resume stability. DDR166 at boot is off by default. When enabled, one attempt is made about five seconds after readiness on the next boot. Sleep, prior switching, low battery (<25%) or failed checks can skip it. Verify SD mode. To disable offline, power off and restore SD/S166.BOT from this package. Keep 1536 samples. Avoid sleep or heavy I/O during transitions. Stop on errors. To revert, power off, restore backups including the boot configuration and remove newly added files.

## Source and checks

Based on SABER-BLUE/SwitchSD-Boost R44. R44.10 changes only the overlay from R44.1. The kernel and emuMMC driver are unchanged.

Run bash test.sh on Linux with GCC/G++ and UBSan. Build with bash build.sh (set TC and ELF2KIP), bash bridge/build.sh and bash overlay/offline.sh (devkitA64, libnx and switch-tools on PATH, DEVKITPRO set). Use bash kernel/build-kernel.sh with the Atmosphère build dependencies for the bundled source snapshot and SleepTrace patch. Copy rebuilt files into their matching prebuilt paths before running python3 package.py. The English overlay replaces the Chinese overlay at the same path.

The overlay embeds only the ASCII grid. Regenerate it on Linux from the overlay directory with `g++ -std=c++20 ascii47.cpp -o /tmp/ascii47 && /tmp/ascii47 <menu44.rgb >menu47.txt`.
