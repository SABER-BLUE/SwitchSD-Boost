# 在 Linux 或 WSL2 上构建 DDR166 Idle V3

仓库已包含完整的 emuMMC 驱动源码、模块描述、链接脚本和转换工具。不需要另行检出 Atmosphère，不需要设备密钥。所有命令都在仓库根目录执行。

## 1. 主机测试

使用 x86-64 Linux、Bash、Python 3.10 或更高版本、GCC、UBSan、GNU binutils 和 coreutils。在 Ubuntu 上可以安装以下基础包。

```bash
sudo apt-get install build-essential python3 git autoconf automake libtool pkg-config liblz4-dev zlib1g-dev
bash test.sh
```

这会校验 prebuilt 中的文件、模拟时钟切换与失败路径，并用占位文件生成两份快照。GitHub Actions 只执行此步骤。主机模拟不验证实机信号质量。

## 2. 交叉工具链

- [xPack GNU AArch64 Embedded GCC 13.3.1-1.1](https://github.com/xpack-dev-tools/aarch64-none-elf-gcc-xpack/releases/tag/v13.3.1-1.1)，Linux x64，带 newlib。将 TC 设为包含 aarch64-none-elf-gcc、readelf、nm 的 bin 目录。默认 /opt/xpack/bin。
- [switchbrew/switch-tools](https://github.com/switchbrew/switch-tools/tree/22756068dd0ed6ff9734c59cb4f99ebd3f62555b) 的 elf2kip。默认 /opt/switch-tools/bin/elf2kip。下列命令可将其单独构建到用户目录。

```bash
git clone https://github.com/switchbrew/switch-tools.git "$HOME/switch-tools-v3"
(
  cd "$HOME/switch-tools-v3"
  git checkout 22756068dd0ed6ff9734c59cb4f99ebd3f62555b
  autoreconf -fi
  ./configure --prefix="$HOME/.local/switch-tools-v3"
  make -j2
  make install
)
export ELF2KIP="$HOME/.local/switch-tools-v3/bin/elf2kip"
```

如编译器解压在自定义目录，执行 `export TC="$HOME/实际工具链目录/bin"`。

## 3. 构建与复核

```bash
bash build.sh
bash build.sh --verify-release
```

日常修改使用第一条命令即可。产物在 `dist-idle166/emummc.kip` 和 `dist-idle166/emummc.kipm`。原始预编译文件不会被覆盖。GNU 链接器默认根据构建内容生成 Build ID，工作目录变化可能导致输出哈希变化。

第二条命令仅用于复核原始 V3。它使用原始 ELF 的 20 字节 GNU Build ID `b46f565522d0dddf6446f7103c58adabd493843a`，对原始文件校验 SHA-256，并将两个新编译文件与 prebuilt 逐字节比较。若其他字节不符即停止。修改后的发行版应使用新的 Build ID 和新的校验清单。

模块由 elf2kip 打包。tools/elf_sections.py 从同一 ELF 读取三段 PT_LOAD，与 KIP 的地址和长度逐段核对，再交给原有 kip1converter.py 生成 Hekate 使用的映像。V3 的中间文件已与原始 hactool 解包结果逐字节核对。编译过程还检查入口地址、段布局、重定位类型、能力表和 BSS。

## 发布

先从干净的 Git 检出运行测试。复核当前版本时运行 `bash build.sh --verify-release`。运行 `python3 tools/package_v3.py` 从已提交的 HEAD 生成两个 ZIP 和 SHA256SUMS，保存在 release 目录。脚本仅打包已核验的 V3 预编译文件。GitHub Release 建议同时附上安装包和完整源码包。
