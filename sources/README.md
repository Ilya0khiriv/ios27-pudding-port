# Source snapshots for review (2026-12-30)

- `kernel-src.tar.gz` — the unpacked kernel sources used for the current boot_b builds:
  - `kernel/osfmk/arm64/` — XNU arm64 (loader_return.c: the loader handback, heartbeat, hv_wdt, reasons 3/4)
  - `kernel/bsd/dev/board/` — the board drivers (backlight.c with the dd path + Night Shift colour, buttons.c with the
    SPMI arbiter stack, sm8850_dsp.c mpss/adsp, thermal, etc.)
  - `kernel/iokit/Kernel/MiniIOMobileFramebuffer.cpp`, `MiniIOSurface.cpp/.h` — the framebuffer driver
  - `loader/` — the ios-hyper UEFI loader (loader.c + src/*.c: return.c fastboot_mark/PSCI reboot, commands.c USB
    channel, othercore.c / othercore_start.c the core-1 watch loop + heartbeat SILENCE_SECONDS, watchdog.c Haven
    watchdog, run.c boot args, autoboot.c)
- `userland-src.tar.gz` — the /hakios userland sources injected into iOS processes: `userland/components/` (brightness
  inject_backlight.c / inject_brightness.c, settings iconagent.m, wallpaper, video videodec.c, ...) and
  `userland/darwin/` (root26-darwin.sh, inj26.sh, ...).

Built from these: boot_b c9f2f377 (stable, old +24h backlight) and 6905549b (Auto-Lock live).
