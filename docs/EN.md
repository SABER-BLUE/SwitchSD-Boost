# SwitchSD-Boost R10

**Experimental driver. Boot failure, sleep crashes and data loss are possible.** R10 has not been validated on hardware. Back up your card, saves and emuMMC and use a spare card.

Use Hekate to boot Atmosphère emuMMC directly with Ultrahand and ovlloader installed. Booting through fusee is unsupported.

1. Download the English installation archive from [Releases](https://github.com/SABER-BLUE/SwitchSD-Boost/releases/latest).
2. Shut down fully before removing the card. Back up `bootloader/sys/emummc.kipm` and any existing SwitchSD files. Merge the contents of the archive’s `SD` folder into the card root, including `S166.INI`, `S166.REQ` and `S166.DIA`.
3. Boot emuMMC and open **Ultrahand → Overlays → SwitchSD DDR166**. Each boot starts with SDR104. Press **A** on **Enable DDR166** and wait for the displayed mode to change. Press **A** again to return to SDR104.
4. Avoid sleep, card removal and heavy I/O during switching. Stop if errors appear. To roll back, shut down, restore the original driver and remove the newly installed overlay and S166 files. Restore any files you replaced.
