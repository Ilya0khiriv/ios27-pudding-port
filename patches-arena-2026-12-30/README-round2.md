# Patch set — round 2 (2026-12-30, verified with `patch -p1 --dry-run`)

Written against `sources/kernel-src.tar.gz` of commit 377f912a (the tree with applied
loader patches 01–03 + kernel with 04). All three below were machine-verified: dry-run
rc=0 on a fresh unpack, then applied in sequence 05 → 06 → 07, rc=0 each.

- `05-loader-usb-health.patch` (RE-SENT as a real unified diff; supersedes the old
  prose version) — the idle wedge: event pump drained 8/pass (unknown kinds logged
  once), endpoints re-armed after 30 s of host silence, `USB->stop()` + full
  `usb_start()` restart after 150 s (host sees a re-enumeration); `usb_wait` gives up
  on an unknown event flood instead of spinning; `usb_start` no longer re-allocates
  the 1 MiB buffers on restart. On top of applied patch 01.
- `06-loader-oem-touch.patch` — `oem tap X Y` / `oem swipe X1 Y1 X2 Y2 [MS]`
  (pixels of the panel) → `loader_live` mailbox (magic3 "XNULIVE3"-gated fields after
  `crumb`, seq counter; coords normalized 0..65535 by SCREEN). Applies after 05.
- `07-kernel-touch-exec.patch` — kernel: touch fields + magic3 in `struct loader_live`,
  accessor `hakios_loader_touch_take()`, 30 Hz poll thread_call + gesture thread
  (tap = DOWN/50 ms/UP; swipe = DOWN, MOVEs every 8 ms, UP — the at_swipe pattern)
  via `hakios_touch_post`, started from cputop.c next to `hakios_autotouch_start()`;
  sysctls `hw.touch.tap` (x|y<<16), `hw.touch.swipe0/swipe1` (x|y<<16 each),
  `hw.touch.swipe_ms` (write ms = run). Applies to the kernel tree independently.

`oem tap/swipe` FAILs with "the kernel does not take touches (an older kernel)" when
magic3 is absent — safe to flash the loader and kernel independently.

01–04 are already in the repo (applied); the earlier prose patches 01–04 remain in
this folder for reference only.
