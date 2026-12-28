#!/bin/bash
set -eu
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:/opt/switch-tools/bin:$PATH"
cd "$(dirname "$0")"
for lang in zh-CN en; do
    if [[ $lang == zh-CN ]]; then flag=-DSD_ZH; else flag=-DSD_EN; fi
    out="build/$lang"
    mkdir -p "$out"
aarch64-none-elf-g++ "$flag" -std=c++20 -fno-exceptions -D__SWITCH__=1 -Ilibtesla/include -I"$DEVKITPRO/libnx/include" -specs="$DEVKITPRO/libnx/switch.specs" -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -Os -ffunction-sections -fdata-sections overlay.cpp -L"$DEVKITPRO/libnx/lib" -lnx -lm -o "$out"/overlay.elf
nacptool --create "SwitchSD DDR166 ($lang)" "SABER-BLUE" "1.1.16" "$out"/overlay.nacp
elf2nro "$out"/overlay.elf "$out"/SwitchSD166.ovl --nacp="$out"/overlay.nacp
done
