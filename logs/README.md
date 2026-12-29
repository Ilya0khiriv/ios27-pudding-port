# Phone logs (loader + kernel log, `fastboot oem log` / `get_staged` from the loader's USB channel)

Xiaomi 17 (pudding, SM8850) iOS 27.3 port, 2026-12-29. Each file is the composed log of one boot (loader part + kernel log).

- `xnu-log7.txt`, `xnu-log8.txt`, `xnu-log9.txt`, `xnu-log10.txt` — boots with the pandora GPU stack (tu_gen8=63 in log8+):
  thermal guard stepping (`thermal: the guard: 837 tenths C: step 1 of 9` → `915 … step 2 of 9`, `the prime cores (0x60) parked`),
  GPU governor `dgpu: gov: … rest 222 … to 726`, frame pacing (`MiniIOMobileFramebuffer: from one frame to the next: … longest 74 ms`),
  audio HAL skips (`hakios: audio: io: … skips 4 (8636 frames jumped) … longest between writes 47.5 ms`), video YUV lines
  (`metal2vulkan: backboardd yuvlog planes surface 983 fmt 500 …`).
- `xnu-log13.txt` — boot with `adsp_mic_ios=2` (microphone): `adsp: mic: iOS records (1): the path up` … `adsp: 11: rec: 174 buffers asked, 170 FILLED … THE DSP RECORDS IN REAL TIME`.
- `xnu-log14.txt` — FPS tuning boot (gpu8_preempt default 1, fb_double 0, gpu8_speed=12, gpu_fair_ms=16): GPU start FAILED at 902 MHz —
  `dgpu: 4: the 3D core at 902 MHz (speed 12) … the GMU does not answer (0) to the speed wanted … phase 4 (3D core power) FAILED`,
  then `no device: no HakiosGPU service` / `hakios-metal's instead` (no Metal, no liquid glass).
- `xnu-log15.txt` — boot with gpu8_speed back to default 10 and the patched init (`mg_cache_fresh` skips `lowdma=`/`ufs_shared_pa=`):
  GPU ok (`dgpu: phase 4 (3D core power) done`, `device: Adreno (TM) 840 (metal2vulkan over Turnip)`); `MobileGestalt's cache: removed (the boot line changed …)`
  → `exec: SIGTERM to SpringBoard[32] from mg_extra[58]` (the saved line was still the old one).
- `xnu-log16.txt`, `xnu-log17.txt` — reboot with the same cmdline: `MobileGestalt's cache: kept (the boot line is the one of the boot that made it)`, no SIGTERM to SpringBoard.
- `xnu-log18.txt` — boot after adding `th_gclear=770` to the cmdline: `thermal: the guard is on: from 80 C, given back at 77 C, all at 100 C`;
  `MobileGestalt's cache: removed (the boot line changed …)` (line 420) → `exec: SIGTERM to SpringBoard[32] from mg_extra[58]` (line 6899) — respring once per cmdline change.
- `xnu-log19.txt`, `xnu-log20.txt` — reboot with the same cmdline: `MobileGestalt's cache: kept`, no SIGTERM.

Useful greps: `MobileGestalt's cache`, `SIGTERM to SpringBoard`, `mg_extra`, `thermal: the guard`, `dgpu:`, `HakiosMetal`, `hakios: audio: io:`, `MiniIOMobileFramebuffer: from one frame`.

- `xnu-log21.txt` — boot with `mg_keep=1` (cmdline changed): no 'MobileGestalt's cache' line at all (mg_cache_fresh returns early), no SIGTERM to SpringBoard.
- `xnu-log22.txt`, `xnu-log23.txt` — boot with `tu_gen8=127` (bit 64 COMPOSITOR_PASSES) + `gpu8_cg=1` (clock gating on): `gen8 fixes 0x7f`, `dgpu: clock gating (gpu8_cg=1): on, as a8xx_set_hwcg`; in log22 the guard makes one jump `1004 tenths C: step 9 of 9` (line 8850) then 698→8, 667→7, 663→6; in log23 the guard is 0 again (hottest 55.8 C), gov `guard 0; MHz:ms 422:1843 500:1680 578:491 646:1381 726:23896`.
- `xnu-log24.txt` — boot with `tu_gen8=127`, `gpu8_cg` dropped: `gen8 fixes 0x7f`, Metal device up, no GPU errors (no ERROR_INVALID_EXTERNAL_HANDLE / no-copy refusals).
- `xnu-log25.txt` — boot with `m2v_memoryless=1` (cmdline 493 chars): `gen8 fixes 0x7f`, Metal device up.
- `xnu-log26.txt` — boot with metal2vulkan PR #5787 fix (transient_reads in texture.rs) + m2v_memoryless=1 + tu_gen8=127: `gen8 fixes 0x7f`, Metal device up.
- `xnu-log28.txt` — reverted build (tu_gen8=127, 15a085e4): boots, gen8 fixes 0x7f.
- `xnu-log29.txt` — tu_gen8=255 retry (boot_b adc385e4): boots this time, gen8 fixes 0xff (first flash of tu_gen8=255 did not reach iOS).
- `xnu-log31.txt` — diagnostic boot `tu_debug=sysmem` (Turnip forces all allocations to sysmem; no GMEM): `metal2vulkan: TU_DEBUG=sysmem`, `gen8 fixes 0x7f`, Metal device up.
- `xnu-log32.txt` — FPS build `gpu8_speed=11` (826 MHz) + `gpu8_frame_us=8333`: `dgpu: 4: the 3D core at 826 MHz (speed 11)`, `phase 4 (3D core power) done`, `gov: ... to 826`; `gen8 fixes 0x7f`, Metal device up.
- `xnu-log32.txt` — `gpu8_speed=11` (826 MHz) + `gpu8_frame_us=8333`: 3D core at 826 MHz; PosterBoard `snapshot … FBSceneErrorDomain Code=1 "Scene activation failed"` loop (22x) and `HakiosMetal[WeatherFace N]: WeatherFace is not shown the device …` (the weather wallpaper extension had no Metal device — not in HM_SHOWN).
- `xnu-log33.txt` — `metal_procs=WeatherFace` (cmdline 488): no "WeatherFace is not shown" and no "Scene activation failed" lines.
- `xnu-log34.txt` — boot of the reverted build (0088f238, loader usb_poll_command patch removed after the a2003fb2 boot hang): boots, gen8 fixes 0x7f, Metal device up, loader `oem log` channel answers.
- `xnu-log35.txt` — boot with the poster extensions in HM_POSTERS (WeatherPoster, DynamicBackgroundPosterExtension, GradientBackgroundPosterExtension, WeatherFace) + snapformat list: the "not shown the device" list now includes them; gen8 fixes 0x7f.
