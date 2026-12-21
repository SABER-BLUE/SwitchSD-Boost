# SwitchSD DDR166 1.0.3 with Direct R9

Experimental update for an existing Direct emuMMC installation loaded by Hekate. Use a backed-up spare card only. This build has no on-device validation. Data loss and boot failures are possible. Sleep stability remains unverified.

Power off fully. Back up the old files. Merge bootloader and switch at the card root and copy S166.DIA to the root. Keep S166.INI and S166.REQ. For rollback, power off and restore the original driver matching your Hekate version, then remove the test overlay and S166.DIA.

Check SDR104 first, then manually enable DDR166 and open the same game once. Avoid sleep and write benchmarks. If E16301 appears, capture the mode and full error line, exit the game and return to SDR104. Stop testing. Retry OK or Reinit OK refers only to completion of the first affected read request. Read failed means that request failed. Read error without a suffix means no paired detail. The first error stays latched until reboot. The suffix gives stage and hexadecimal IRQ bits. Stages 0–6 indicate entry, inhibit, DMA setup, send, response, data and busy. S166.DIA is a live marker, not a persistent log.
