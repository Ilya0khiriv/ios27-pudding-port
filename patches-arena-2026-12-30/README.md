# Patch set 2026-12-30 — "always reboot from iOS no matter the state" + the dead-channel fix

Written against the real sources in `sources/kernel-src.tar.gz` (commit 97b8f60). Paths inside each
patch are the loader/kernel files as packed in the tarball; in your kernel repo they live at
`arch/arm64/boot/loader.c`, `arch/arm64/boot/src/*.c` and `bsd/dev/board/buttons.c`.
All diffs hand-apply (context is quoted verbatim from the snapshot); tabs matter.

Apply order:

1. `01-loader-usb-channel-selfheal.patch` — the fix for the 12-30 "channel died": usb.c cancels
   an abandoned transfer with the protocol's own `abort_xfer` (it exists, efi.h:250, never used),
   tracks a possibly-armed IN endpoint, recovers on the next event, logs every state change.
2. `02-loader-fastboot-leg.patch` — the reliable reboot-to-fastboot legs:
   - `fastboot oem stop fastboot` (NEW): iOS does its full orderly return (loader_return, the same
     path as iOS's own Restart), and only after the kernel is gone does the loader write the SDAM
     reason + the logdump once-flag (nothing races them), then resets into the bootloader fastboot.
   - `oem fastboot` unchanged, but `fastboot_mark` now tries 12 times / 50 ms with a 50 ms poll.
   - kernel reason 5 (`hw.loader.fastboot`, patch 04) lands as `kernel_fastboot` in run.c and
     takes the same no-race path in loader.c.
   - the logdump once-flag: set by every fastboot way out (when UEFI owns the storage), read and
     cleared by autoboot() → the next start lands in the loader's own fastboot.
   - `reboot`/`oem reboot` now go through `reboot()` (log written first, PSCI first) instead of a
     bare `reset_system` that loses the log.
3. `03-loader-watchdog-and-logging.patch` — the watchdog made usable and the episodes made
   capturable: `host_wdt=1` boot arg (the PC is the petter; kernel does not feed), the arm print on
   every wdt_arm() exit, `flush_log()` every 30 s of a run (an episode leaves its lines on logdump),
   PSCI first in the exception hook.
4. `04-kernel-fastboot-sysctl.patch` — kernel leg: `hakios_spmi_sdam_mark()` through buttons.c's
   serialized arbiter stack + sysctl `hw.loader.fastboot=1` → SDAM mark → `loader_return(5)`.

## Boot args after patching

- normal daily boots: keep exactly as today (`untethered=1`), plus nothing.
- bench / channel-death hunts: add `host_wdt=1` and REMOVE `untethered=1` — the PC is then the
  watchdog's only petter: no host word for 180 s → the Haven watchdog bites (~60 s) → reset.
- the manual escape stays: hold Volume Down at boot → the loader's own fastboot (autoboot.c:800).

## What to capture per test

- `fastboot oem log` + `get_staged` right after the event; the loader log now also persists itself
  every 30 s (`oem read logdump 0 <len>` after a lost episode).
- lines that decide each question are listed in the chat answer (T0–T6).
