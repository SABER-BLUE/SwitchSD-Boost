#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
export UBSAN_OPTIONS=halt_on_error=1
cc -std=c11 -O2 -fsanitize=undefined tests/lite.c -o build/lite
build/lite
g++ -std=c++20 -Wall -Wextra -Werror -fsanitize=undefined tests/overlay26.cpp -o build/overlay26
build/overlay26
cc -std=c11 -O2 -fsanitize=undefined -I. -Iemummc/source/emuMMC check.c -o build/driver-ui26
g++ -std=c++20 -O2 -fsanitize=undefined overlay/check_overlay.cpp -o build/overlay-ack26
build/driver-ui26 | build/overlay-ack26
g++ -std=c++20 -O2 overlay/test_swipe.cpp -o build/swipe26
build/swipe26

cc -std=c11 -Wall -Wextra -Werror -fsanitize=undefined tests/boot44.c -o build/boot44
build/boot44

g++ -std=c++20 -O2 -Wall -Wextra -Werror -fsanitize=undefined tests/crt45.cpp -o build/crt45
build/crt45

# The optional R44.2 renderer stays in source only, disabled in SD Boost.
if [[ "${TEST_AURORA:-0}" != 1 ]]; then exit 0; fi
for language in SD_ZH SD_EN; do
    g++ -std=c++20 -O2 -Wall -Wextra -Werror -fsanitize=undefined -D"$language" tests/aurora.cpp -o build/aurora-"$language"
    build/aurora-"$language"
done
echo "PASS dashboard / sampling headers, 256 phases, zh + en"
