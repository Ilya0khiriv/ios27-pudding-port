# Patch set — round 3 (2026-12-30, all machine-verified with `patch -p1 --dry-run`, rc=0)

Base: `sources/kernel-src.tar.gz` of commit 9cb468d (round-2 patches 05-07 + their fixes already
applied in the repo tree).

- `08-loader-usb-health-v2.patch` (4,687 B) — replaces the two-tier usb_health:
  * restart (`USB->stop()` + `usb_start()`) at the FIRST tier, 30 s of host silence, retried
    every 30 s while quiet (the endpoint re-arm tier is dropped — it never healed anything:
    builds 174f6be2 / 549129f6; the stop+start healed twice);
  * all `usb:` prints now use `%d`/`(int)` (the loader's print() does not render `%u` — the
    state lines printed a bare "u" until now);
  * `usb_start()` sets `usb_connected = 1` and prints "usb: started (connected)" — with it 0,
    usb_health() was silent forever (the 2b84c64f shape), and it now prints
    "usb: the controller says disconnected N s without a host word" if that state occurs;
  * a healthy upload/download keeps host_last_cmd fresh per chunk, so a restart can never
    interrupt a transfer in flight.
  A restart every 30 s makes the Mac re-enumerate during quiet — cosmetic; raise the 30 s
  constants (three places in usb_health) to 60 s if the Mac misbehaves.
- 06/07 (touch) are already in the repo tree; no new touch patches this round.

Watchdog (A): remove the sed — arm it. Denial is harmless (`wdt_armed = (r_pet == 0)`);
check the first boot's log for `watchdog: status ret=... pet=...` (pet=0 = armed) and
`hv_wdt_pet=1` on the cmdline line; then 15 min uptime without a spurious reset.
