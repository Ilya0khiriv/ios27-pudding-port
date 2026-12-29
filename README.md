# ios27-pudding-port — Xiaomi 17 (pudding) iOS 27.3 port: working changes

Our changes on top of the upstream port https://github.com/yechenan/ios27-xiaomi17-pudding
(v49, commit 6653544) that make the phone boot, display, autoboot and reboot-to-fastboot properly.

## Layout

- `upstream-changes.patch` — diff against the upstream repo (devices/pudding dts, pudding_ufs_root.py,
  kernel_inputs.py, dualboot_step4b_build_boot_b.sh).
- `loader/` — modified ios-hyper loader sources (hyper-90a5447/arch/arm64/boot/src):
  - `return.c` — `fastboot_mark()` / `fastboot_clear_reason()` / `fastboot_reboot()`: writes the PMK8850 SDAM
    restart reason (SPMI slave 0, peripheral 0x71, reg 0x48, bits 7:1 = 0x02) through the SPMI arbiter v8 write
    channels (0x0c900000 + 0x200*n; SDAM is channel 476, owner 0), read-back via the observer, then cold reset.
  - `commands.c` — `reboot-bootloader` / `oem fastboot` command (bootloader fastboot from the loader or from iOS).
  - `autoboot.c` — menu default row = iOS (MENU_DEFAULT_ROW 1), 5 s timeout (cancelled only by a real key press, not
    the power-on press), SDAM restart reason cleared at menu start, `menu_parse()` fixed to split `TLMM:GPIO:SECONDS`
    on ':' (number_given() only ends at a space), memory-map-guarded DPU probe (prints "not in the memory map").
- `uefi/` — Mu-Silicium changes for the loader text to align:
  - `pudding.dsc` — PcdFrameBufferWidth 1220, PcdFrameBufferHeight 2656 (the panel's native size).
  - `SimpleFb.c` — PixelsPerScanLine = Width (no 64-byte rounding): the DPU fetches panel-wide rows (4880 B/row).
- `gpu/` — GPU stack files taken from https://github.com/liuran001/pandora-ios (external/turnip,
  external/metal2vulkan: build.sh + patches), same Mesa pin 85fda3b, newer metal2vulkan (2d78d33a + iDroid/ours/
  release/depth patches) and AdrenoMetal (bfb49d4 + tile-hints/nanouniverse/surface-target/memoryless patches),
  with the host-surface naming (tellHostSurface → tu_darwin_note_surface), memoryless fallback, DontCare clear etc.
  These patches are third-party (GPL-2.0-or-later / LGPL-3.0-or-later / MIT), by their authors.
- `kernel/` — kernel-side patches (hyper-90a5447 drivers): `dd-map-cache.patch` — the display driver's `dd_map()`
  skips its per-frame ~3080-page `kvtophys` walk when the same IOSurface comes back (new per-surface `generation`
  counter in MiniIOSurface), the every-2000th-swap debug page walk is gated behind `fb_direct_log=1`, and the 5 s
  stats print per-frame dd timers (map / registers / latch wait) plus the presenter's wait for a swap.
- `DEVICE.md` — the phone and stock firmware it runs on (HyperOS 3.0.319.0.WPCCNXM, Android 16, SM8850, panel).
- `scripts/` — build and helper scripts: `pudding_ufs_root.py`, `build_probe_vm.py`,
  `dualboot_step4b_build_boot_b.sh`, `dualboot_step3_install_dsu_128gb.sh`, plus `INSIGHTS.md` and
  `PORTING-LINKS.md` (findings and the links they come from).

## Fixes in this tree

- Framebuffer: GOP 1220x2656 (pitch 4880) — UEFI console and loader menu are aligned (was garbled at 4824/4864).
- Autoboot: menu picks iOS after 5 s with no key press; any real key press holds the menu.
- Restart to fastboot from iOS: `fastboot oem fastboot` (loader's USB command channel, kernel running on the other
  core) → SDAM restart reason 0x02<<1 → cold reset → bootloader fastboot; the loader clears the sticky reason on
  its next start.
- Thermal: devices/pudding dtsi thermal tsens + scmi-perf + floor-mhz, cmdline thermal=2 (guard "looking only" until
  a cpufreq { } block exists in soc.dtsi).
- DSU: loader `dsu-darwin = <2042368>` in board.dts (the kernel's /dev/ufs_darwin partition).
