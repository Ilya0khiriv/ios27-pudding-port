# Source snapshots for review (2026-12-31)

- `kernel-src.tar.gz` — the unpacked kernel sources used for the current boot_b build (kernel `mach.ufs-root-0ee5f9a808ec`):
  - `kernel/osfmk/arm64/` — XNU arm64 (loader_return.c: the loader handback, heartbeat, hv_wdt, reasons 3/4/5; psci_smp.c: `hakios_bind_slow_core()` skips cpu 0)
  - `kernel/bsd/dev/board/` — the board drivers (backlight.c with the dd path + Night Shift colour, buttons.c with the
    SPMI arbiter stack, sm8850_dsp.c mpss/adsp, thermal.c with `TH_GUARD_PARK = TH_GUARD_MOST`, input.c touch mailbox, etc.)
  - `kernel/iokit/Kernel/MiniIOMobileFramebuffer.cpp`, `MiniIOSurface.cpp/.h` — the framebuffer driver (show(): `recorded = held` in the dd/direct path so the `rec_*` screen recording also works with fb_direct)
  - `loader/` — the ios-hyper UEFI loader (loader.c: after a kernel return with a screen recording the loader restarts its USB device (stop+start) and stays in the usb command loop; src/*.c: return.c fastboot_mark/PSCI reboot, commands.c USB channel + oem tap/swipe/recording/screenshot, othercore.c / othercore_start.c the core-1 watch loop + heartbeat, watchdog.c, run.c boot args, autoboot.c)
- `userland-src.tar.gz` — the /hakios userland sources injected into iOS processes: `userland/components/` (brightness, settings iconagent.m, wallpaper, video videodec.c, audio: `audio_plugin.c` with `hostclock_24C69.h` (24C69 host-clock addresses, 19.2 MHz) and `TIMESTAMP_PERIOD 32768`, island/sb_island.m, ...) and `userland/darwin/` (root26-darwin.sh, inj26.sh, gen_hostclock_24c69.py, ...).

Changes in this snapshot (2026-12-31, arena.ai round — heat / audio-video stutter):
- audio host clock regenerated for 24C69 (`gen_hostclock_24c69.py` -> `hostclock_24C69.h`), `TIMESTAMP_PERIOD` 32768 — CoreAudio/AudioToolbox/AudioSession patched to 19.2 MHz (log: `host clock ... at 19.2 MHz (64 of 64 places)`, `audio: io ... skips 0`).
- cmdline: `core0_doze=0` dropped (core 0 dozes), `th_gtrip=850` kept; daily `boot_b` 3424119a (kernel 0ee5f9a8), flashed.
- kernel: presenter off cpu 0; thermal guard parks only at step 9; `recorded = held` for dd frames.
- loader: recording-stays-USB (`oem recording` after `oem stop`) with USB restart.

Built from these: boot_b d9133d5e and 3424119a — see `boot/README.md`.
