# Compiled boot files (latest build, 2026-12-30 04:29, cmdline 500 chars: tu_gen8=127 adsp_mic_ios=2 mg_keep=1 m2v_memoryless=1 gpu8_speed=11 (826 MHz) wallpaper_raster=0 th_gtrip=850 (guard trips at 85 C); fb_hz default 120, gpu8_preempt default 1, fb_double default 0; HM_POSTERS includes WeatherPoster, DynamicBackgroundPosterExtension, GradientBackgroundPosterExtension, WeatherFace; metal2vulkan 2d78d33a + iDroid PR #5787 hand-applied)

New in this build (kernel `mach.ufs-root-734f79fe72a3`, patch in `kernel/dd-map-cache.patch`; rootfs rebuilt with `gallery-tiles-reset.sh` VERSION 1230a so stale empty gallery tile caches are moved aside on the next boot and PosterBoard recaptures them; iconagent ICON_FIX 5 from ios-hyper 1369a6e: wide-colour retry for the document-icon paper, icon store emptied once more):
- `dd_map()` skips its per-frame ~3080-page `kvtophys` walk when the same IOSurface comes back (new per-surface `generation` counter in MiniIOSurface; a live surface's pages cannot change) — the presenter's pure work per frame shrinks (arena: ~0.55 ms pure work, the rest of the "6.2 ms in the driver" is the `dd_flush_wait` latch wait).
- the every-2000th-swap debug page walk (`fSwapsShown % 2000 == 0`) is gated behind `fb_direct_log=1` (default off) — no more periodic 0.5–1 ms hitch.
- diagnostics: `dd: per frame: map X us, registers Y us, the wait for the latch Z us` and `MiniIOMobileFramebuffer: the presenter waited X us for a swap` in the 5-second stats line (next to `frames in ... ms (N a second)`).

- `boot_b-avb.img` (100663296 B, sha256 a8ba636c2c1d41a65bf78f81fd74ee956c16acdb2f472770cef48dfca1f3b18f) — slot_b boot image
  (UEFI FD 1220x2656 + ios-hyper loader payload: iOS autoboot 5 s, `oem fastboot`, thermal=2, tu_gen8=127, adsp_mic_ios=2, mg_keep=1, m2v_memoryless=1, gpu8_speed=11, wallpaper_raster=0, th_gtrip=850; poster extensions in HM_POSTERS; new GPU stack in md1).
  Flash: `fastboot flash boot_b boot_b-avb.img`.
- `test-boot.img` (2682880 B, sha256 0aa46ad9e13e9b863abc647617cdb6bedc3b838504790fd321dd5334859317a1) — RAM-boot test image.
- `loader.efi` (463360 B, sha256 dc70c1a3f2198d55dffe9038c3ea3a0a308560f56e2dd8cbffef5c440a0dcef7) — ios-hyper loader.
- `payload-menu.bin` (463536 B, sha256 bb0ac4e636df64c0f58a08c4d0b4db423e9919110abd94e67a16132a3ff9d7bf) — payload (menu, 5 s, autoboot boot_b).
