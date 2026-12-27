#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/exefs dist-idle166
nx="$DEVKITPRO/libnx"
aarch64-none-elf-gcc -std=gnu11 -D__SWITCH__=1 -I"$nx/include" -specs="$nx/switch.specs" \
 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -O2 -Wall -Wextra -Werror \
 bridge/main.c -L"$nx/lib" -lnx -o build/bridge.elf
aarch64-none-elf-objdump -d build/bridge.elf > build/bridge.dis
grep -Eq "[[:space:]]crc32x[[:space:]]" build/bridge.dis || { echo "missing hardware CRC32"; exit 1; }
elf2nso build/bridge.elf build/exefs/main
npdmtool bridge/rec.json build/exefs/main.npdm
build_pfs0 build/exefs dist-idle166/exefs.nsp
aarch64-none-elf-size build/bridge.elf
