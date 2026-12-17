# DDR166 Idle V3

This experimental microSD driver targets 166.4 MHz DDR on compatible cards. One Mariko system running HOS 23.6.0, Atmosphère 1.12.3 and emuMMC with a Kingston Canvas Go! Plus 256 GB passed a short sleep/wake test. Long-term integrity and other configurations remain unverified.

**Storage failure can cause data loss.** Back up the entire SD card, emuMMC, saves and original boot files. Keep a card reader available. Power off fully and use a recoverable test card. Pick exactly one path from the release ZIP or the repository's prebuilt directory.

- Hekate pkg3/fss0 — copy `Hekate/bootloader/sys/emummc.kipm` to `/bootloader/sys/emummc.kipm`. Restore the matching original Hekate file to revert.
- Direct or chainloaded fusee.bin — copy `fusee/atmosphere/emummc.kip` to `/atmosphere/emummc.kip`. Restore any previous file or remove the override if none existed.

For diagnostics, copy both marker files to the card root. After 30 seconds in emuMMC export DDR_A.TXT via DBI MTP. Check idle_build=3, last_init_mode=166, compare_ok=4 and idle_error=0. The legacy header says v1. Stop and revert on errors. To test sleep, close DBI, disconnect USB, sleep for 30 seconds and wake. Export DDR_B.TXT during the same boot. Open compare.html locally and select both snapshots.

Use `bash build.sh` for development and `bash build.sh --verify-release` for an exact comparison against V3. See [build details](BUILD.md). Distributed under [GPL v2 only](../LICENSE), with upstream notices preserved.
