#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
cd "$(dirname "$0")"
export LC_ALL=C
export TC="${TC:-/opt/xpack/bin}"
CC="$TC/aarch64-none-elf-gcc"
ELF2KIP="${ELF2KIP:-/opt/switch-tools/bin/elf2kip}"
case "${1:-}" in
  "") verify=0 ;;
  --verify-release) verify=1 ;;
  *) echo "Usage: bash build.sh [--verify-release]" >&2; exit 2 ;;
esac
unset PYTHONOPTIMIZE
for x in "$CC" "$ELF2KIP"; do
  [[ -x "$x" ]] || { echo "Missing executable: $x" >&2; exit 1; }
done
mkdir -p build dist-idle166
BUILD=build/emummc-idle166
KIPM=build/kipm-idle166
mkdir -p "$BUILD" "$KIPM"
mapfile -t flags < flags.txt
common=(-march=armv8-a -mtune=cortex-a57 -fPIE -g)
objects=()
while IFS= read -r -d '' f; do
  name="${f#emummc/source/}"
  o="$BUILD/${name//\//_}.o"
  "$CC" "${common[@]}" -O2 -ffunction-sections -fdata-sections -Wno-unused-function \
    -DINNER_HEAP_SIZE=0x8000 -D__SWITCH__ -DEMUMMC_GNU_TOOLCHAIN "${flags[@]}" \
    -Iemummc/source -c "$f" -o "$o"
  objects+=("$o")
done < <(find emummc/source -type f \( -name '*.c' -o -name '*.s' \) -print0 | sort -z)
mapfile -t objects < <(printf '%s\n' "${objects[@]}" | sort)
specs=tools/emummc_gnu.specs
if (( verify )); then
  # The GNU build ID also depends on debug paths. Only pin it for exact verification.
  sed 's/--build-id=sha1/--build-id=0xb46f565522d0dddf6446f7103c58adabd493843a/' "$specs" > "$BUILD/v3.specs"
  specs="$BUILD/v3.specs"
fi
TOPDIR=emummc "$CC" -specs="$specs" "${common[@]}" -o "$BUILD/emummc.elf" \
  "${objects[@]}" -Wl,-Map="$BUILD/emummc.map"
"$ELF2KIP" "$BUILD/emummc.elf" emummc/emummc.json "$BUILD/emummc.kip"
python3 tools/elf_sections.py "$BUILD"
(
  cd "$KIPM"
  python3 ../../emummc/tools/kip1converter.py ../emummc-idle166/emummc_unpacked.kip emummc.data >/dev/null
  cat emummc.caps emummc.data > emummc.kipm
)
if (( verify )); then
  (cd prebuilt && sha256sum -c SHA256SUMS)
  cmp "$BUILD/emummc.kip" prebuilt/fusee/atmosphere/emummc.kip
  cmp "$KIPM/emummc.kipm" prebuilt/Hekate/bootloader/sys/emummc.kipm
  echo 'V3 KIP and KIPM match byte for byte.'
fi
cp "$BUILD/emummc.kip" "$KIPM/emummc.kipm" dist-idle166/
python3 tools/test_idle166_tuning.py
python3 tools/verify_idle166.py
sha256sum dist-idle166/emummc.kip*
