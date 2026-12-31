# Compiled boot files (latest build, 2026-12-31 19:55 UTC, kernel mach.ufs-root-22bf25d9cb6d: dual-SIM UI in Settings > Cellular, arena.ai answer)

- `boot_b-avb.img` = `boot_b-22bf25d9-dualui2.img` (100663296 B, sha256 dcec8132039bbed813bef27b2ada7119040559edbb1dd8ce28f5aefd02a047dc) — daily cmdline, same kernel (22bf25d9, eSIM secondary-GW provisioning), userland `libhakios-cellular.dylib` (135328 B) rebuilt from `patches-arena-2026-12-31/cellular-dual2-2026-12-31.m`. Flashed to boot_b and booted: `dual SIM: -[STTelephonyStateProvider isDualSIMEnabled] hooked`, `-[STTelephonyStateProvider isDualSIMEnabled] -> YES` in SpringBoard, launchd, SpringBoard started, MegaFon LTE registered.
- Dual-SIM UI fixes (arena.ai, `patches-arena-2026-12-31/arena_dualui_full.txt`): (1) `sendRequest:completionHandler:` answers `CTXPCSimStatusRequest` with `CTXPCSimCommonResultResponse` `initWithResult:@"kCTSIMSupportSIMStatusReady"` (was falling through to the dead CommCenter: 4099 for every slot); (2) `PSSimStatusCache.subscriptionContexts` now returns both lines in the Cellular pane too (was gated to AboutSettings by `from_about()`): appends `second_context()` to a one-line array, or `@[the_context, second_context()]` when empty (calls `make_subscription()` if the slot-1 context is not made yet); `isDualSimCapable` stays forced YES while the eSIM line exists; (3) SpringBoard `-[STTelephonyStateProvider isDualSIMEnabled]` hooked -> YES when `second_context()` exists (the iDroid CellularCompat pattern).
- Not yet observed: the two lines in Settings > Cellular (Preferences had not been opened on the new build when the log was pulled; watch for `hakios-cell: Preferences[...]: the second SIM line added to subscriptionContexts`, `CommCenter asked sendRequest:completionHandler: ... ANSWERED here` for CTXPCSimStatusRequest, and `dual SIM: ... isDualSIMEnabled` lines).

# Compiled boot files (latest build, 2026-12-31 17:45 UTC, kernel mach.ufs-root-22bf25d9cb6d: eSIM secondary-GW provisioning confirmed by counters)

- `boot_b-avb.img` = `boot_b-22bf25d9-esim.img` (100663296 B, sha256 b5e9ff95088d0614f80aafc9f6b0533a2a9c57a4a7ec74538dbcfad12f82ad10) — daily cmdline (487 chars, physical SIM primary). Flashed and booted; MegaFon LTE registered, 0 modem crashes.
- `mpss.c`: the `cell:` status line (every 10 s, survives log loss) now carries `probe late %d, card answers %d, prov2 %d, prov2 sent %d` (hakios_cell_nas_summary; counters card_answers/prov2_sent). Boot log: **`probe late 1, card answers 3, prov2 1, prov2 sent 1`** → the nas-thread late probe fires, the UIM Get Card Status answers arrive and the eUICC USIM secondary-GW provisioning (Change Provisioning Session 0x38, session type 2, logical slot 2) is sent on this boot. Also: the nas-thread debug tell every 10 s (`mpss: nas-thread: cellular_registered … sim_probe_late … uim … nas2 …`), and the block is triggered on `cellular_registered || (nas.state.registered && nas.state.has_signal)`.
- Arena answer about the "missing tells" (`patches-arena-2026-12-31/arena_nasthread_full.txt`): debug tell throttled to 10 s vs 2 s loop iterations; lines lost to the kernel log ring; step_nas's registered branch does fire (nas_thread starts ~21 s into the 90 s window).
- Same userland as the 0960882d build (md1 with the two-subscription `cellular.m` shim).

# Compiled boot files (latest build, 2026-12-31 13:15 UTC, kernel mach.ufs-root-545dab5c4faf: eSIM as the second line, NEON YUV, IPA ring 256)

- `boot_b-avb.img` = `boot_b-545dab5c-esim.img` (100663296 B, sha256 0960882d5c58be03258597b931294d0550a12341c14c501c2aed3bda3bf288bf) — daily cmdline (487 chars, physical SIM is the primary line). Flashed and booted; physical MegaFon LTE registered, 0 modem crashes.
- GPU (arena.ai c1): `drawYUVRows` (MiniIOMobileFramebuffer.cpp) does 8 pixels at a time — scalar table gathers, NEON adds/`>> 8`/clamps and `vst4_u8` pack (`fb_neon=0` = old scalar loop). For the 420v video frames dd falls back to the CPU compose path (dd: not direct); this speeds that path.
- Modem (arena.ai, melvincarroz/ios-hyper #22 same assert on SM8850): `ipa.c` `modem_rx` receive ring 64 → 256 slots (the modem IPA HAL assert `ipa_hal.c:9232 status == GSI_STATUS_SUCCESS failed` after ~40 s of eSIM data traffic).
- eSIM, dual-SIM layout A (no slot switch; arena.ai): `mpss.c` asks the card status before leaving the NAS loop (it used to exit first on a fast boot), captures the eUICC USIM AID on logical slot 2 and sends Change Provisioning Session 0x38 **session type 2** (secondary GW) for slot 2 — the modem answers result 0, error 0 (`THE USIM OF LOGICAL SLOT 2 (the eSIM) IS MADE THE SECONDARY GW APPLICATION`), the physical SIM stays registered as primary. Boot arg `modem_sim_slot=2` still exists (old forced-switch experiment; not in the daily cmdline).
- EID: UIM Send APDU 0x003B (`00 CA 00 5A 00`, with Channel ID 0), Get Supported Messages 0x001E, Read Transparent 0x0020 (EF_ICCID 0x2FE2 / EF 0x005A on card slot 2 and on the secondary GW session) are all refused by this modem firmware (MalformedMessage / InvalidArgument); Get Slot Status TLV 0x12 stays `02 00 00`, isEUICC 0. The EID is not read yet.
- userland (md1 rebuilt): `libhakios-cellular.dylib` (135104 B) from `components/cellular/cellular.m` (patches-arena-2026-12-31/cellular-dual-2026-12-31.m): two subscriptions — slot 1 physical SIM, slot 2 eSIM (`isDigitalSIM` YES, `isDualSimCapable` YES, both in subscriptions/inUse/valid, two CTXPCContextInfo, line 2 SIM status Ready). The two-line UI shows when Settings opens (the shim's `second line:` / `isDualSimCapable` lines appear then; not yet observed).
- `loader.efi` (sha256 94e74ec6…), `payload-menu.bin` (98f2eb98…), `test-boot.img` (52d83fe4…) unchanged.

# Compiled boot files (latest build, 2026-12-31 10:37 UTC, kernel mach.ufs-root-2adda6e4424f, GPU completion IRQ)

- `boot_b-avb.img` = `boot_b-2adda6e4-irq.img` (100663296 B, sha256 588740202655f940afdf23e02683dbceb0273eb8f008005b9c6899d607e4eafb) — kernel with the async GPU path ported from SiLeDeAnSha 09a61980: GIC SPI 332 (kgsl_3d0_irq) completion IRQ attached (`dgpu: GIC SPI 332 (kgsl_3d0_irq) attached (mask 33d283c2)`), fence wait sleeps on the IRQ channel (BoardGPU gpuWait -> hakios_gpu_wait -> gen8_gpu_wait; 80 us spin then assert_wait_deadline 2 ms slices) instead of 200 us polling; RBBM_INT_0_MASK/CLEAR with storm guard; boot-arg gpu_irq=0 disables. th_gtrip=880 cmdline. Flashed and booted: launchd.darwin.1, `waiting for the GPU` 159 us (was 3.9-6 ms).

# Compiled boot files (latest build, 2026-12-31 10:05 UTC, kernel mach.ufs-root-0ee5f9a808ec, th_gtrip=880)

- `boot_b-avb.img` = `boot_b-0ee5f9a8-th880.img` (100663296 B, sha256 a792f5fef8f8d5d6926de8b754c24d1809da16795754ebefc9c28433fd6084b3) — daily cmdline with `th_gtrip=880` (thermal guard trips at 88 C instead of 85 C, per the SiLeDeAnSha base), island tweak back to masksToBounds=NO. Flashed and booted (launchd, host clock 19.2 MHz, presenter cpu 1).

# Compiled boot files (latest build, 2026-12-30 23:19 UTC, kernel mach.ufs-root-0ee5f9a808ec, loader with USB restart after a recording)

- `boot_b-avb.img` (100663296 B, sha256 3424119a9108664fd6618f8037baa114451e2277814a00e4e45502bba3e5dd3e; also `boot_b-0ee5f9a8-usb-restart.img`) — slot_b boot image, daily cmdline (th_gtrip=850, no rec args), loader restarts the USB device (stop + start) before entering its command loop when the kernel returns a screen recording.
- `loader.efi` (sha256 94e74ec69e2c0208cc1bc4856f8e738cc8eee551d3ff89ac590072ba2dff1fb7), `payload-menu.bin` (sha256 98f2eb984966f128e75669a54f2d943e4f0df48f8108303f7809fb2f7457c020), `test-boot.img` (sha256 52d83fe46ae35d1f02aed16000d7a4feae95000cec9274121af02839eca22901).

# Compiled boot files (latest build, 2026-12-30 23:05 UTC, kernel mach.ufs-root-0ee5f9a808ec)

New in this build: screen-recording handoff for screenshots over USB (`rec_secs`/`rec_start`/`rec_mb` boot args) — loader stays in its USB command loop when the kernel returns a screen recording (`oem recording` then `get_staged`); kernel sets `recorded = held` for direct (dd) frames too; the daily cmdline is restored (`th_gtrip=850`, no rec args, 476 chars). Verified boot: dd direct active, presenter cpu 1, audio hostclock 19.2 MHz, core 0 doze on. Note: `rec_secs!=0` disables the dd path (gRecSeconds == 0 condition) and the `recording begins` line has not been observed yet.

- `boot_b-avb.img` (100663296 B, sha256 d9133d5e93ef5ac2aa14850138f6cd9e205fbb0f012689b0ff1671f027672baf; also `boot_b-0ee5f9a8.img`) — slot_b boot image.
- `test-boot.img` (2682880 B, sha256 ff84d3cad8766a66b127fa5003a566383753a2e6f10e281db894d9de54d4c503) — RAM-boot test image.
- `loader.efi` (467968 B, sha256 9c1c24cd81d3393997b4a7e7c07a67cac46f4d2a7e54aab2f93c91fc8db1a7b6) — ios-hyper loader (with recording-stays-USB patch).
- `payload-menu.bin` (468144 B, sha256 85d21ea973860cd74eeb2437d2d47ae53eb858941a6e051c583edc4e33f96a97) — payload (menu, 5 s, autoboot boot_b).

# Compiled boot files (latest build, 2026-12-30 22:29 UTC, kernel mach.ufs-root-c48af4c6b1d9)

Fixes in this build (arena.ai audit — heat / audio-video stutter):
- audio: `hostclock_24C69.h` (24C69 shared-cache addresses, from `gen_hostclock_24c69.py`) + `TIMESTAMP_PERIOD` 32768 → audio host clock patched to 19.2 MHz (CoreAudio 64/64, AudioToolboxCore 6/6, AudioToolbox 112/112, AudioSession 6/6), audio I/O skips 0 (was: 24A437 table → "left at 24 MHz" → stutter). Sources: components/audio/audio_plugin.c, components/audio/hostclock_24C69.h, gen_hostclock_24c69.py.
- cmdline: `core0_doze=0` dropped → core 0 (loader USB) dozes between polls (`core 0: dozes when the storage is quiet for 2 ms`), USB log access unchanged (loader usb health v2 restarts on 30 s host silence).
- kernel: presenter bound to a slow core that is not cpu 0 (`hakios_bind_slow_core` skips cpu 0 in arch/arm64/kernel/psci_smp.c) → `the presenter on cpu 1, a slower core`, helpers on cpu 3/4.
- kernel: thermal guard parks the prime cores only at step 9 (`TH_GUARD_PARK` = `TH_GUARD_MOST` in drivers/board/thermal.c) instead of at step 2 — the GPU ceiling keeps stepping instead.
- reboot to fastboot from iOS: `fastboot oem fastboot` over the loader's USB (xnuloader) → SDAM restart reason 0x02<<1 → cold reset → bootloader fastboot; the loader clears the sticky reason at its next menu start.

- `boot_b-avb.img` (100663296 B, sha256 66daae08ad53e75530648fbad72888eeecb4199ef8e9f01e1e23f73530580b51; also saved as `boot_b-c48af4c6.img`) — slot_b boot image (flash: `fastboot flash boot_b boot_b-avb.img`).
- `test-boot.img` (2682880 B, sha256 55a5afd39882bd709d28a7c5693d8e7f7a24072afaf2049de5914e434dca6743) — RAM-boot test image.
- `loader.efi` (467456 B, sha256 678a2c7ccea91dc295d5067865a859959a72c87d0805014b54ab0c7c0656fa9c) — ios-hyper loader.
- `payload-menu.bin` (467632 B, sha256 5cd89aeca87a1f164fa61a7add5072802ad661ed8715e3fa708b1b5c653f5f0d) — payload (menu, 5 s, autoboot boot_b).

# Compiled boot files (latest build, 2026-12-30 07:57, cmdline 500 chars: tu_gen8=127 adsp_mic_ios=2 mg_keep=1 m2v_memoryless=1 gpu8_speed=11 (826 MHz) wallpaper_raster=0 th_gtrip=850 (guard trips at 85 C); fb_hz default 120, gpu8_preempt default 1, fb_double default 0; HM_POSTERS includes WeatherPoster, DynamicBackgroundPosterExtension, GradientBackgroundPosterExtension, WeatherFace; metal2vulkan 2d78d33a + iDroid PR #5787 hand-applied)

New in this build: `libhakios-backlight` with a bounded boot grace (idle timer reset every 10 s for 180 s after SpringBoard starts, then the real Auto-Lock) — candidate fix for the 4f6b695b lock-screen freeze (kernel/dd-map-cache.patch, kernel/backlight-boot-grace.patch). Kernel `mach.ufs-root-c72042821829`: Night Shift / True Tone — selector 55 kFBMethodSetMatrix + hakios_display_colour() + colour_core.h from ios-hyper main 2026-12-19, pudding gate, dd_lock; plus `mach.ufs-root-734f79fe72a3`'s dd_map cache, patch in `kernel/dd-map-cache.patch`; rootfs rebuilt with `gallery-tiles-reset.sh` VERSION 1230a so stale empty gallery tile caches are moved aside on the next boot and PosterBoard recaptures them; iconagent ICON_FIX 5 from ios-hyper 1369a6e: wide-colour retry for the document-icon paper, icon store emptied once more; libhakios-backlight rebuilt: idle timer left as iOS sets it (Auto-Lock live, no +24h keep-awake hold); libhakios-videodec.dylib now included: FFmpeg n7.1 static H.264/HEVC software decoder registered with VideoToolbox — it was missing from the rootfs because external/ffmpeg had never been built):
- `dd_map()` skips its per-frame ~3080-page `kvtophys` walk when the same IOSurface comes back (new per-surface `generation` counter in MiniIOSurface; a live surface's pages cannot change) — the presenter's pure work per frame shrinks (arena: ~0.55 ms pure work, the rest of the "6.2 ms in the driver" is the `dd_flush_wait` latch wait).
- the every-2000th-swap debug page walk (`fSwapsShown % 2000 == 0`) is gated behind `fb_direct_log=1` (default off) — no more periodic 0.5–1 ms hitch.
- diagnostics: `dd: per frame: map X us, registers Y us, the wait for the latch Z us` and `MiniIOMobileFramebuffer: the presenter waited X us for a swap` in the 5-second stats line (next to `frames in ... ms (N a second)`).

- `boot_b-avb.img` (100663296 B, sha256 eaae67af5155ddefc598166dda7393691d6deb24b0807e1d9e02b1d6e1103382) — slot_b boot image
  (UEFI FD 1220x2656 + ios-hyper loader payload: iOS autoboot 5 s, `oem fastboot`, thermal=2, tu_gen8=127, adsp_mic_ios=2, mg_keep=1, m2v_memoryless=1, gpu8_speed=11, wallpaper_raster=0, th_gtrip=850; poster extensions in HM_POSTERS; new GPU stack in md1).
  Flash: `fastboot flash boot_b boot_b-avb.img`.
- `test-boot.img` (2682880 B, sha256 0aa46ad9e13e9b863abc647617cdb6bedc3b838504790fd321dd5334859317a1) — RAM-boot test image.
- `loader.efi` (463360 B, sha256 dc70c1a3f2198d55dffe9038c3ea3a0a308560f56e2dd8cbffef5c440a0dcef7) — ios-hyper loader.
- `payload-menu.bin` (463536 B, sha256 bb0ac4e636df64c0f58a08c4d0b4db423e9919110abd94e67a16132a3ff9d7bf) — payload (menu, 5 s, autoboot boot_b).
