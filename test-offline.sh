#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
cc -std=c11 -fsanitize=undefined -Iemummc/source/emuMMC check.c -o build/check
g++ -std=c++20 -fsanitize=undefined check_overlay.cpp -o build/check_overlay
build/check | build/check_overlay
cc -std=c11 -fsanitize=undefined -Iemummc/source/emuMMC repeat.c -o build/repeat
build/repeat >build/repeat.bin
python3 tools/extract_guard.py
cc -std=c11 -fsanitize=undefined -Iemummc/source/emuMMC wake_test.c -o build/wake_test
build/wake_test >build/wake.bin
cat build/repeat.bin build/wake.bin >build/combined.bin
build/check_overlay build/combined.bin
if [[ -n "${MARK_DIR:-}" ]]; then
    for lang in SD_ZH SD_EN; do
        cc -std=gnu11 -D"$lang" -I"$MARK_DIR" -pthread -fsanitize=undefined tools/test_mark166.c -lm -o build/mark_"$lang"
        build/mark_"$lang" build/combined.bin
    done
fi
cc -std=c11 -fsanitize=undefined -I. -Iemummc/source/emuMMC tools/replay166.c -o build/replay166
build/replay166
cc -std=c11 -fsanitize=undefined -I. -Iemummc/source/emuMMC tools/retry166.c -o build/retry166
build/retry166
cc -std=c11 -fsanitize=undefined -I. -Iemummc/source/emuMMC tools/game166.c -o build/game166
g++ -std=c++20 -fsanitize=undefined -I. tools/game_overlay.cpp -o build/game_overlay
build/game166 | build/game_overlay
cc -std=c11 -fsanitize=undefined -I. tools/dma166.c -o build/dma166
build/dma166
g++ -std=c++20 -fsanitize=undefined overlay/test_swipe.cpp -o build/test_swipe
build/test_swipe
cc -std=c11 -fsanitize=undefined -I. -Iemummc/source/emuMMC tools/train166.c -o build/train166
g++ -std=c++20 -fsanitize=undefined -I. tools/train_overlay.cpp -o build/train_overlay
build/train166 | build/train_overlay
if [[ ${1:-} != --host ]]; then
    python3 verify.py
fi
