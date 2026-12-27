#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")"
export LC_ALL=C
export TC="${TC:-/opt/xpack/bin}"
CC="$TC/aarch64-none-elf-gcc"
ELF2KIP="${ELF2KIP:-/opt/switch-tools/bin/elf2kip}"
if (( $# )); then echo "Offline build accepts no arguments" >&2; exit 2; fi
unset PYTHONOPTIMIZE
for x in "$CC" "$ELF2KIP"; do
  [[ -x "$x" ]] || { echo "Missing executable: $x" >&2; exit 1; }
done
mkdir -p build dist-idle166
BUILD=build/emummc-idle166
KIPM=build/kipm-idle166
mkdir -p "$BUILD" "$KIPM"
mapfile -t flags < flags.txt
common=(-march=armv8-a -mtune=cortex-a57 -fPIE -g0)
objects=()
while IFS= read -r -d '' f; do
  name="${f#emummc/source/}"
  o="$BUILD/${name//\//_}.o"
  opt=-O2
  if [[ "$name" == emmc/sdmmc.c ]]; then flags+=("-DSETTLE43_US=${SETTLE43_US:-2000}"); fi
  # Keep the R3 module footprint. Leave SDMMC timing and transfer code at -O2.
  if [[ "$name" == emuMMC/*.c || "$name" == main.c || "$name" == emmc/nx_sd.c || "$name" == FS/FS_offsets.c || "$name" == libs/fatfs/*.c || "$name" == soc/*.c || "$name" == utils/util.c || "$name" == nx/smc.c || "$name" == utils/newlib_stubs.c ]]; then opt=-Os; fi
  "$CC" "${common[@]}" "$opt" -ffunction-sections -fdata-sections -Wno-unused-function \
    -DINNER_HEAP_SIZE=0x8000 -D__SWITCH__ -DEMUMMC_GNU_TOOLCHAIN "${flags[@]}" \
    -Iemummc/source -c "$f" -o "$o"
  objects+=("$o")
done < <(find emummc/source -type f \( -name '*.c' -o -name '*.s' \) -print0 | sort -z)
mapfile -t objects < <(printf '%s\n' "${objects[@]}" | sort)
specs=tools/emummc_gnu.specs
TOPDIR=emummc "$CC" -specs="$specs" "${common[@]}" -o "$BUILD/emummc.elf" \
  "${objects[@]}" -Wl,-Map="$BUILD/emummc.map"
"$ELF2KIP" "$BUILD/emummc.elf" emummc/emummc.json "$BUILD/emummc.kip"
python3 tools/elf_sections.py "$BUILD"
(
  cd "$KIPM"
  python3 ../../emummc/tools/kip1converter.py ../emummc-idle166/emummc_unpacked.kip emummc.data >/dev/null
  cat emummc.caps emummc.data > emummc.kipm
)
cp "$BUILD/emummc.kip" "$KIPM/emummc.kipm" dist-idle166/
sha256sum dist-idle166/emummc.kip*
