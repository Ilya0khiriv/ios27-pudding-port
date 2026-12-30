# Genuine insights — Xiaomi 17 (pudding) iOS 27.3 port

Collected 2026-12-29 from the arena.ai answers (`/tmp/agent_answer_full.txt`, `/tmp/web_*.txt`, `/tmp/arena_*.txt`)
and from our own experiments on the phone. Links to the sources are in `PORTING-LINKS.md`.

## GPU / metal2vulkan / Turnip

- `ERROR_INVALID_EXTERNAL_HANDLE` + "no-copy buffer refused: HostMemory": upstream Mesa 85fda3b Turnip has **no**
  `VK_EXT_external_memory_host`; it advertises the extension but rejects the pointer (no userptr pinning in `tu_knl`,
  pointer not 4 KiB aligned, or the IOSurface was never named). The real fix is pandora-ios's `tu_knl_darwin` backend:
  AdrenoMetal `tellHostSurface(surface, base, bytes)` → `tu_darwin_note_surface(id, base, bytes)` (in
  `adrenometal-bfb49d4.patch`; our AdrenoMetal 243d63c predates it), or the copied-host-buffer fallback (`copied.rs`).
  `darwin_bo_init_dmabuf()` is a stub on XNU.
- Memoryless textures: `has_lazy_bos=false` on darwin → PR #108 (`15cb551`) falls back to pooled Private; lazy BOs are
  not required for correctness. Missing/flickering textures also blamed on: DontCare-loaded colour not cleared
  (`e91710f` — CoreAnimation reads colours before writing), stale bindless descriptors (Mesa `c88b6ebd`), LRZ on
  imported depth (`50623f710`), split depth/stencil + self-reading depth (pandora `tu_separate_zs_view` +
  `separate_depth_stencil`, commits `df9c3c593`, `2c64bb173`, `b030dff1e`), surface-target formats
  10/30/70/71/80/81/90/94/115 (`adrenometal-surface-target.patch`).
- Cheap diagnostics: `TU_DEBUG=sysmem` then `nolrz,noubwc`, `syncdraw`/`flushall`, `fb_double=0`; `nolrz` is read once
  at device creation, `TU_DEBUG_FILE` reloads at runtime. Matrix: copy fixes it → import/plane metadata; syncdraw
  fixes it → fences/surface reuse; noubwc → modifier/layout; sysmem vs gmem differ → render-pass/attachment.
- Upstream pins: our m2v 624bab3 / AdrenoMetal 243d63c / Mesa 85fda3b (2026-03-07) vs pandora HEAD m2v 43e08512,
  AdrenoMetal bfb49d4, Mesa 85fda3b + patches. Don't blind-rebase 624bab3 (off-branch upstream) — cherry-pick.
  pandora's "22 corrections" are one squashed commit `d428841fd` (`metal2vulkan-picks-1224.patch`).
- Our exact log lines are also reported in melvincarroz/ios-hyper issue #8.

## Display / framebuffer (UEFI + loader)

- Panel native geometry from the phone DTB (active panel `qcom,mdss_dsi_p3_42_02_0a_mp_dsc_vhm_pmic_b`):
  `mdss-dsi-panel-width = 0x4c4` (1220), `mdss-dsi-panel-height = 0xa60` (2656), DSC slice width 0x262 (610).
  iOS surfaces are 1206x2622 with **4864 bytes/row** (64-byte aligned; MINISURF_ROW_ALIGN 64); the kernel's `dd`
  scales 1206x2622 → 1220x2656 (pudding: DD_PANEL_W/H 1220/2656 in pudding_ufs_root.py).
- DisplayDxe (DPU/DSI setup) is a prebuilt binary from the phone's uefi_a; it leaves two video pipes VIG0/VIG1.
  The UEFI console text was garbled with SimpleFb `PixelsPerScanLine` = 1206 (4824 B/row) and still with 1216
  (4864 B/row) → the DPU's actual ystride is neither of those; must be read from the DPU.
- **SOLVED (2026-12-29): the GOP framebuffer must be the panel's native 1220x2656, pitch 4880 B/row.**
  The DPU fetches rows as wide as the panel (the author's own pudding GOP is 1220x2656x4 = 12,961,280 B at
  0xfc800000 — see `github.com/yechenan/UniXNU-pudding` docs/BRINGUP_STATUS.md). Fix applied in Mu-Silicium:
  `Platforms/Xiaomi/puddingPkg/pudding.dsc` PcdFrameBufferWidth|1220, PcdFrameBufferHeight|2656, and SimpleFb.c
  `PixelsPerScanLine = Width` (no 64-byte rounding — the rounding was our wrong guess). Loader log now:
  "display 1220 x 2656 at fc800000", "screen 1220 x 2656, 4880 bytes a row"; the menu (1200x2608 images) is centred
  at (10, 24). iOS itself still uses 1206x2622 surfaces with 4864 B/row — the kernel's `dd` sets its own ystride.
- The loader **cannot** read the MDP registers: 0x09801000 is not in the firmware's memory map → the read faults and
  the loader's exception handler resets the phone (boot loop). A memory-map-guarded probe prints "not in the memory map".
- The kernel's `dpu_probe()` (drivers/board/backlight.c) reads the MDP fine (ml_io_map) but is called only for
  `strcmp(profile.board, "popsicle") == 0` → never on pudding. The kernel's `dd` code saves the UEFI's VIG0/VIG1
  registers (`dd.saved[p][3]` = rec+0x5c = UEFI's ystride) but does not print them.
- `number_given()` (payload.c) only ends a number at a space or end-of-string, so the loader's `menu_parse()`
  never parsed `TLMM:GPIO:SECONDS` (`0f100000:101:5` → "Volume Up pin not given", menu_seconds 0). Fixed by splitting
  on ':' first.
- Menu autoboot: default row is now iOS (MENU_DEFAULT_ROW 1), a 5 s timeout picks the highlighted row, a real key
  press (not the power-on press inside MENU_POWER_SETTLE) cancels the timeout.

## Reboot to fastboot from iOS

- SDAM restart reason: PMK8850 slave 0, peripheral 0x71 (sdam@7100), register 0x48 (restart@48), bits 7:1 =
  reason (0x02 = bootloader). Written via SPMI arbiter v8: channel-map 0x0c403000, owner table 0x0c42a000,
  write channels 0x0c900000 + 0x200*n (SDAM is channel 476, owner 0), read-back via observer 0x0c4c0000 + 0x20*n.
- The reason is **sticky**: XBL keeps going to fastboot until it is cleared; the loader now clears it (writes 0) at
  menu start ("the restart reason cleared: yes").
- Loader commands added: `reboot-bootloader` / `oem fastboot` → write reason 0x02<<1, read back, cold reset →
  bootloader fastboot. Works both from the loader's menu phase (kernel running on the other core, `xnuloader` USB)
  and from iOS. Tested: `fastboot oem fastboot` from iOS → `f39ff1d fastboot`.
- Loader USB (xnuloader) is only up when a kernel is running (`usb_start()` after `autoboot()` returns 1); the menu
  phase itself has no USB.

## Thermal (kernel)

- `thermal=2` is in the cmdline; the kernel prints "thermal: the guard is on: from 80 C, given back at 70 C, all at
  100 C" but also "this board's SoC file has no cpufreq { } and SCMI gave no levels (scmi_perf=2): looking only" —
  the guard only looks because the DTS has no cpufreq block (the SCMI perf driver exists: scmi_perf=2 domain 0/1
  levels are read and set).
- `devices/pudding/soc.dtsi` needs `thermal { tsens = <0x0c229000 ... 0x0c22f000>; }` and `scmi-perf { shmem,
  mailbox, doorbell }`, `board.dts` needs `thermal { floor-mhz = <1000 1000>; }`; `pudding_ufs_root.py` appends the
  extra soc stanzas only if `scmi-perf {` is already present in the devices soc.dtsi.

## Audio / microphone / video (2026-12-29)

- Microphone: the SM8850 (pudding) record path is gated by boot-arg `adsp_mic_ios=N` in
  `drivers/board/sm8850_dsp.c` (1 = record graph from iOS's first open until the run ends, 2 = up/down with each
  open/close). Without it `/dev/hakios-mic` is never made and the audio plug-in's "Codec" input is silent.
  With `adsp_mic_ios=2` the log shows `adsp: mic: iOS records (1): the path up` … `adsp: 11: rec: 174 buffers asked,
  170 FILLED … THE DSP RECORDS IN REAL TIME` — microphone works. (The older `mic=4`/`hakios.mic.c` path is the
  popsicle WCD938x codec only, not SM8850.)
- Audio crackle during video: `hakios: audio: io: 35 cycles of 1024-1536 frames (HAL buffer 1024), skips 1 (5596
  frames jumped) … longest between writes 32.5 ms`, later `skips 4 (8636 frames jumped) … 47.5 ms` — the userspace
  HAL thread's writes arrive late and whole buffers are jumped.
- Video frame drops: frame pacing during playback `67 under 10 ms, 16 under 18, 11 under 26, 24 under 35, 62 longer
  (longest 85 ms); 95 in 100 under 43 ms` vs ~95% under 17-23 ms idle; video goes through metal2vulkan's YUV planes
  (`yuvlog planes surface 983 fmt 500 … luma at 512 row 768, chroma at 295424 row 768`), GPU capped at 726 MHz
  (`gpu8_speed=10`; table: 10=726, 11=826, 12=902, 13=967, 14=1050 MHz) with the thermal guard stepping
  (`thermal: the guard: 833 tenths C: step 1 of 9` → `810 tenths C: step 2 of 9`, prime cores parked; guard defaults
  trip 80 C / clear 70 C / critical 100 C, `th_gtrip`/`th_gclear`/`th_guard=0` boot args).
- Bare metal Metal: TurnipMetal (yzddmr6) / AetherMetal (SM8850, Xiaomi 17 Pro, iOS 27) replace the
  metal2vulkan layer; kernel side needs user-client 0x4133 (12 methods) or a `HakiosGPU` service,
  GpuRings/GpuWalker/GpuPower, chipID 0x44050a31 (vs 0x44050a01 in another pudding tree), GPU_SWAP_EVENTS.

## FPS / respring / GPU speed (2026-12-29, evening)

- Lockscreen dynamic wallpapers lag: `gpu8_preempt=0` (one ring, no preemption) made the wallpaper's 40-55 ms
  submissions block the window server's frames (BoardGPU.cpp gpu_fair_ms comment); `fb_double=1` copied every frame
  by CPU. Fixes: drop both (defaults `gpu8_preempt=1`, `fb_double=0` = fb_direct scanout) + `gpu_fair_ms=16`.
  `fb_hz` default in our tree is 120; `fb_yuv` default 1.
- `gpu8_speed=12` (902 MHz) FAILS the GPU start: `dgpu: 4: the 3D core at 902 MHz (speed 12) ... the GMU does not
  answer (0) to the speed wanted ... phase 4 (3D core power) FAILED` -> no HakiosGPU -> no Metal -> liquid glass
  disappears ("hakios-metal's instead"). Keep `gpu8_speed` at the default 10 (726 MHz). Speed table: 10=726, 11=826,
  12=902, 13=967, 14=1050 MHz.
- Thermal guard (thermal.c): trip 80 C / clear 70 C / critical 100 C, step 2 parks the prime cores, GPU ceiling =
  gpu8_speed index minus guard step. Boot args `th_trip` `th_clear` `th_critical` `th_gtrip` `th_gclear` `th_guard=0`.
  The arena's suggested values: `th_gtrip=850 th_gclear=770 th_trip=850 th_clear=770 th_critical=950` (not applied yet:
  cmdline 485/500 chars).
- Respring on every cold boot: init's `mg_cache_fresh()` compared the whole boot line; the loader's `lowdma=` and
  `ufs_shared_pa=` change between boots -> MobileGestalt cache removed -> `mg_extra` SIGTERM to SpringBoard
  (ios-hyper commit 2e5d45c). Fix in init/init.c: skip those words like `epoch=`; after one reboot the log shows
  `MobileGestalt's cache: kept` and no `SIGTERM to SpringBoard from mg_extra`.
- Audio crackle during video: HAL thread writes 1024-frame buffers (~21 ms) and is descheduled 31-47 ms (thermal
  guard parks prime cores; no RT priority) -> frames jumped. Video frame drops: software FFmpeg decode (no `iris=`
  VPU decoder in this tree; components/video/src/videodec.c) + metal2vulkan YUV translation. Bare-metal Metal:
  TurnipMetal / AetherMetal (SM8850, iOS 27) — kernel needs user-client 0x4133 / HakiosGPU rings, chip ID
  0x44050a31 vs 0x44050a01.
- Respring on cmdline change: init's mg_cache_fresh() compares the whole boot line (minus epoch=, lowdma=,
  ufs_shared_pa=), so ANY boot-arg change removes the MobileGestalt cache and mg_extra SIGTERMs SpringBoard once.
  Fix: `mg_keep=1` in the cmdline (mg_cache_fresh returns at once, cache kept, no respring); trade-off: boot-arg
  values that inject into the device tree (torch=, island, cellular, faceid) stay stale until one boot without
  mg_keep=1. `adsp_llcc=1 adsp_lnoc=1 adsp_xo=1` were no-op args in our tree (not read anywhere) and were dropped
  to make room (cmdline now 475 chars).

## GPU textures: PR #5787 hand-applied (2026-12-29)

- iDroid PR #5787 (8be136f, merged Dec 29 2026) does not `git apply` on our metal2vulkan 2d78d33a tree with
  pandora's 4 patches (our tree uses `core.tile_image_color_read` / a `(feedback_loop, tile_image_color_read)`
  tuple in `transient_plan`). Hand-applied in `crates/metal2vulkan-runtime/src/texture.rs`:
  `pub(crate) fn transient_reads(feedback_loop: bool, use_inputs: bool, tile_reads: bool) -> (bool, bool) {
  (feedback_loop && !use_inputs, tile_reads) }` and in `transient_plan`:
  `let reads = transient_reads(core.feedback_loop, core.use_inputs(d.sample_count), core.tile_image_color_read);`
  Effect: on Turnip (hybrid: feedback_loop + input attachments) transient Memoryless colour targets with
  attachment reads can take TRANSIENT_ATTACHMENT | INPUT_ATTACHMENT in lazily-allocated memory instead of pooled DRAM.
- Needs `m2v_memoryless=1` (or =2) to reach that path (adrenometal-memoryless.patch maps MTLStorageModeMemoryless
  to rt::StorageMode::Memoryless). Build: rm m2v/out/frontend.o + libadreno_metal_bridge.a + ios27/obj/HakiosMetal
  to force the rebuild (cargo ~3 min incremental, HakiosMetal link, md1), then step4b.
- Next candidates: iDroid #3868 (render-area narrowing -> black frames at UI bounds; re-export needed), #5478/#5504
  (memoryless clears), tu_gen8=255 (bit 128 skip tiles), tu_gen8=383 + gpu8_ifpc=1 (pvtmem 32 waves), m2v_ordered=1
  last (Home Screen icons regression).

## Dynamic wallpapers not animating (2026-12-29)

- The weather wallpaper extension `WeatherFace` (com.apple.weather.face) is NOT in the metal plug-in's HM_SHOWN list
  (HakiosMetalCA.m: `HM_SHOWN = "cameracaptured,PosterBoard,faceunlockd,Preferences,AppStore,Maps,com.apple.WebKit.GPU,MediaRemoteUI,Weather," HM_POSTERS` — `Weather` is there, `WeatherFace` is not), so it logs
  `HakiosMetal[WeatherFace N]: WeatherFace is not shown the device …` and PosterBoard loops
  `hakios: snapshot(PosterBoard): snapshot of an extension finished: result none, Error Domain=FBSceneErrorDomain
  Code=1 "Scene activation failed."` → the dynamic wallpaper never renders/animates.
- Fix: boot arg `metal_procs=WeatherFace` (the plug-in's boot-arg list of extra processes shown the device;
  `metal_all=1` would give it to every process). After adding it the log has no "WeatherFace is not shown" and no
  "Scene activation failed" lines.
- FPS tweaks that made no difference: gpu8_speed=11 (826 MHz — boots fine, 902 MHz gpu8_speed=12 fails GPU start),
  gpu8_frame_us=8333. fb_hz default in our tree is 120 (MiniIOMobileFramebuffer.cpp: `TUNABLE(..., "fb_hz", 120)`).
  `promotion=1` does not exist as a boot arg in pandora's tree (IsPromoted is hard-coded false in publishModes()).

## Dynamic wallpaper animation: wallpaper_raster=0 (2026-12-30)

- The CollectionsPoster ("dynamic" / Collections) wallpaper animates once `wallpaper_raster=0` is in the cmdline:
  `components/wallpaper/inject_wallpaper.m` (libhakios-wallpaper, injected into CollectionsPoster) defaults to
  `wallpaper_raster=2` — any layer with >= 2 CAShapeLayer sublayers is drawn once into a CGImage via
  renderInContext:, set as `contents`, and its shape layers hidden; it only redraws when the shape layers' model
  properties change. That flattens the poster's animation into a still image. With `wallpaper_raster=0` the log
  says `hakios: wallpaper: left as it is (wallpaper_raster=0)` and the wallpaper animates.
- The Weather/Dynamic VFX wallpapers (WeatherPoster, DynamicBackgroundPosterExtension) needed the HM_POSTERS list
  (Metal device) — done earlier; this one is for CollectionsPoster.
- Current cmdline (497 chars): tu_gen8=127 adsp_mic_ios=2 mg_keep=1 m2v_memoryless=1 gpu8_speed=11 wallpaper_raster=0
  (th_gtrip=850 dropped to fit). The user reported the phone "much more responsive" with gpu8_speed=11.

## FPS 78 -> 120: the presenter's latch wait, W vs P, dd_map cache (2026-12-30, arena.ai Agent mode)

- The presenter's "6220 us each in the driver" is NOT CPU work: `fStatDrawing` is measured from after the GPU fence
  to the end of `show()`, and that includes `dd_flush_wait()` (drivers/board/backlight.c): it writes `CTL_FLUSH`
  (`ctl+0x18 = 1<<0|1<<1|1<<17`) and polls `(rd(ctl+0x18) & 3) == 0` with `delay(100)` until the DPU takes the flush
  at the next frame start. `touch_lat=1` lines (`tl: v ... composed - shown`): avg 4.69 ms, min 0.53 ms over 265
  frames in xnu-log41 — a uniform 0..8.33 ms latch wait (avg = work 0.55 + 8.33/2), not a 60 Hz lock (that would
  pile up at one value). Pure dd work ~0.55 ms.
- The swap is returned only at the end of `show()` (after the latch) and `swapQueue()` returns 1 with `fb_direct`
  (dd4 anti-flicker), so the serial chain per frame is: server commit tail (CA/RenderBox/m2v encode -> swap queued,
  ~2.8-4 ms; `fStatHeld=0` in both logs: the queue is never full) + GPU fence (3.74 ms) + work (0.55 ms) + latch
  wait (uniform 0..8.33). W = commit tail + fence + work ~ 7.2-8.6 ms straddles the 8.33 ms panel period -> CA
  paces commits on its own clock, the flush-write phase drifts against the panel boundary: intermittent 120-locked
  stretches (frames <10 ms) and slipped ~78 stretches (10-18 ms).
- Fixes applied (kernel `mach.ufs-root-734f79fe72a3`, patch `kernel/dd-map-cache.patch`):
  - `dd_map()` skips its per-frame ~3080-page `kvtophys` walk when the same IOSurface comes back: MiniIOSurface has
    a new `generation` counter (++ per surface created, `surfaceCreate`), the dd slot stores it, a hit returns the
    same IOVA without the walk. Sound because a live surface's pages cannot change (VA reuse gets a new generation).
  - the every-2000th-swap debug page walk (`fSwapsShown % 2000 == 0`, the "direct: ... contiguous runs" line) is now
    gated behind `fb_direct_log=1` (default 0).
  - diagnostics in the 5 s stats: `dd: per frame: map X us, registers Y us, the wait for the latch Z us` and
    `MiniIOMobileFramebuffer: the presenter waited X us for a swap (the server's commit)`.
- Next lever if the numbers still straddle P (arena): return swap(N) at the end of show(N+1) (one latch late) with
  `fb_queue=2` (new boot arg e.g. `fb_late=1`) — commit+GPU of N+1 overlap N's display. Early return before the
  flush wait is unsafe (dd4 flicker). `fb_frameinfo=1` is a worthwhile one-boot diagnostic (CA's assumed vs actual
  latch phase; `tl: fi` lines with touch_lat=1).

## fb_late=1 (delayed swap return + queue 2) — implemented, default off (2026-12-30)

- Arena's structural lever for the W≈P straddle: with `fb_late=1` the swap is given back one frame late — at the end
  of show(N+1) (the moment the DPU leaves N's surface) instead of at its own latch — and `swapQueue()` returns 2.
  Then CA can commit N+1 while N is displayed, the GPU finishes during the latch wait, and the presenter only does
  its ~0.55 ms + latch residual -> phase-locks at 120 Hz even with W > P. (Early return before the flush wait is the
  dd4 flicker; the one-frame-late return restores the dd2 invariant.)
- Code (kernel/dd-map-cache.patch, MiniIOMobileFramebuffer.cpp): `gLate` TUNABLE "fb_late" (0); `swapGiveBack()` —
  non-late: fSwapTail = (fShowSlot+1)%2, fSwapsWaiting--; late: returns fPendingSlot (the previously shown swap)
  and makes the current one pending; presenter pops by `fSwapsReady` and advances `fSwapFirst` at the pop; the
  enqueue slot is `(fSwapTail + fSwapsWaiting) % SWAP_QUEUE`; the lost-frame path calls swapGiveBack() too.
- Compiles (kernel mach.ufs-root-14116f7dc742). NOT in the pushed boot_b d4f8a420 (which is kernel 734f79fe with
  fb_late absent) — flip it on only after the d4f8a420 diagnostics show the commit tail is the binding constraint.

## Settings icons and Collections gallery previews (arena.ai Agent mode, 2026-12-30 04:21)

- Settings row icons come from iconservicesagent on demand as "graphic icons" (SF Symbol on a coloured tile) at
  28x28@2 (components/settings/iconagent.m header): CoreUI answers nil for some symbols at that size (Wi-Fi, Camera,
  Sounds, Privacy, Focus: ~10 ms fully transparent), and iOS shows transparent placeholders; `draw_tile()` redraws
  the tile by hand when ISGraphicSymbolResource answers nil — active in our build ("empty graphic symbols drawn
  again: yes"). Document icons (`ISTypeIcon ... public.data ... 153x153 0%`) are the missing "paper": iOS 27 keeps
  `document/solarium_ios/page` for wide-colour displays only, and asks with the device's sRGB range -> "Failed to
  find a icon resources with named: document/solarium_ios/page". ios-hyper's newer iconagent.m (ICON_FIX 5) adds a
  wide-colour retry on -[ISAssetCatalogResource imageWithName:scale:] and empties the icon store once more; our tree
  is at ICON_FIX 4 (Music's 27.2 icon). `metal_procs=iconservicesagent` would likely work now (hm_linked_of links
  custom_fn/custom_blend; ~20 s of compiles on first look) but needs 27 cmdline chars and is redundant with the
  CPU-path fix.
- Collections gallery tiles are snapshot bundles cached per poster in
  PRBPosterExtensionDataStore/<v>/Extensions/<ext>/descriptors|staticdescriptors/<id>/versions/<n>/scratch/SnapshotCache.cachedb
  (persist with var_flash=ufs). Empty tiles captured while the extensions had no Metal device stay "valid" forever
  (PosterBoard never asks again: kick > recv, enq 0). gallery-tiles-reset.sh moves every such cache aside once per
  VERSION and stops PosterBoard; VERSION bumped 1128c -> 1230a in this build (rootfs rebuilt). The boot snapshot
  itself is healthy (capture finished 46 ms, opaque 3480, empty 0, mean light 173) and wallpaper_raster=0 does not
  break the snapshot path; the PNG substitution is consistent across writer/reader processes.
- MercuryPosterExtension, AvatarPosterExtension, InfographPoster, AmbientPhotoFramePosterProvider are NOT in
  HM_POSTERS (they would get no Metal device if the gallery instantiates them for a preview); Mercury was kept out
  deliberately (3 s metal2vulkan GPU waits, heavy CPU) — check the Collections section before adding it.

## ICON_FIX 5 (ios-hyper 1369a6e) applied to iconagent.m (2026-12-30 04:29)

- ios-hyper 1369a6e6b0f99d5985d633717d8581ca12b5fd85 ("Files: Recently Deleted without the flash, document icons whole",
  Dec 27 2026) is the only change to components/settings/iconagent.m after the import (pandora-ios never got it). It
  bumps ICON_FIX 4 -> 5 and adds `my_res_image`, a hook on `-[ISAssetCatalogResource imageWithName:scale:]`: when the
  sRGB-device-range lookup returns nil it re-asks the catalog with
  `imageWithName:scaleFactor:displayGamut:layoutDirection:` (displayGamut 1 = wide colour) and wraps the CGImage in
  IFImage. Log lines: "wide-colour pictures where there is no other: yes" at start, up to 8x "<name>: not there for
  this display; the wide-colour one taken|is not there either". ICON_FIX 5 makes empty_icon_store_once() wipe the
  icons cache once more ("icon store emptied for fix 5: N items removed"), so cached empty document icons redraw.
- Applied verbatim to hyper-90a5447/components/settings/iconagent.m; libhakios-iconagent.dylib rebuilt (inj26.sh,
  which stops later at audiotune mktune.py's missing VAD dir — pre-existing, the dylib is built before that);
  rootfs rebuilt (root26-darwin-dsu.apfs) and boot_b a8ba636c built.
- MercuryPosterExtension is NOT needed for the Collections section previews (CollectionsPoster's own snapshot
  captures; CollectionsPoster + the four VFX extensions are in HM_POSTERS). Keep Mercury out (upstream note: 3 s
  metal2vulkan GPU waits, backboardd 14-20 s CPU/30 s, 73-76 C, boot-r9-wp27-h.log). Check with
  `HakiosMetal[MercuryPosterExtension` / `snapshot(MercuryPosterExtension)` in a gallery-session log.

## Screen timeout (Auto-Lock), warmth, video decoder (2026-12-30 05:00)

- Screen timeout: build 614037f5's rootfs still had the OLD libhakios-backlight.dylib ("idle timer +24h keep-awake
  active (Auto-Lock held off)"). The source in hyper-90a5447 already has the newer inject_backlight.c ("idle timer
  left as iOS sets it (no boot grace): Auto-Lock is live" + the filter dropping idle-timer resets from
  -[SBTelephonyManager updateSpringBoard] while no call exists). Rebuilding the rootfs (obj libs rebuilt by
  inj26.sh) brings it in — that also removes the always-on panel as a heat source (idle log showed 49-50 C with the
  screen on, guard 0).
- Video: libhakios-videodec.dylib (components/video/src/videodec.c: FFmpeg n7.1 static H.264/HEVC decoders registered
  with VTRegisterVideoDecoder) was MISSING from the rootfs — inj26.sh only builds it if
  $EXT/ffmpeg/prefix/lib/libavcodec.a exists, and external/ffmpeg/build.sh had never been run in this tree. Built it
  (needs the real host gcc FIRST in PATH — with $XNUDEPS/host/bin first, `gcc` is xnu-clang and configure dies with
  "Host compiler lacks C11 support"; LLVM=/usr/lib/llvm-20/bin), then inj26.sh produced libhakios-videodec.dylib
  (2.9 MB), rootfs rebuilt. Decoder settings: thread_count 4, FF_THREAD_SLICE (frame threading may help single-slice
  streams later).
- Night Shift: NOT implemented in this port — no colour-temperature/gamma hook anywhere in the tree (CoreBrightness's
  blue-light client has no driver to talk to; the panel is driven by the MDP direct path). Would need a hook on
  CoreBrightness's blue-light strength + a warm colour transform (MDP colour LUT/DSP block or a compositor shader).

## Night Shift / True Tone: selector 55 kFBMethodSetMatrix + DPU PCC colour block (2026-12-30 05:25, arena.ai Agent mode)

- The log's own smoking gun: `MiniIOMobileFramebuffer: selector 55 not implemented (scalars 1 in [0x9 0x0 0x0], 0 out;
  structure 72 in, 0 out)` (xnu-log-latest2.txt:1662) — iOS (backboardd, CoreBrightness / CBBlueLightClient) already
  sends the Night Shift / True Tone 3x3 colour matrix as selector 55 (kFBMethodSetMatrix, 9 x int64 linear-light
  Q1.31); the port's user client had no handler, so it was dropped.
- Upstream ios-hyper / pandora-ios main (2026-12-19, "Night Shift works / True Tone works") implements it:
  - MiniIOMobileFramebuffer.cpp: `kFBMethodSetMatrix = 55` in the enum + the case (scalars[0] == 9, structureInput
    9*sizeof(int64_t) -> hakios_display_colour(matrix)).
  - drivers/board/backlight.c: `hakios_display_colour()` writes the matrix into the PCC block of DSPP 0 and 1
    (post-LM, pre-DSC — no GPU cost, honoured in video mode + DSC + fb_direct): DD_DSPP(n) = 0x105000 + 0x8000*n off
    the MDP base, PCC enable at DSPP+0x1700, nine Q1.15 coefficients column-by-column at 0x10 + 12*in + 4*out,
    flush via CTL0+0x13C+4n = 1<<4 (DD_DSPP_PCC) and CTL0+0x18 = 1<<29 (DD_FLUSH_DSPP) | 1<<17; the frame's own
    flush write keeps any pending DSPP bit (`| (rd(ctl+0x18) & DD_FLUSH_DSPP)`); dd_lock serialises frames vs colour.
  - drivers/board/colour_core.h: converts iOS's linear-light matrix to gamma-encoded PCC gains (x^(1/2.2) rational
    power, row shares kept, own-colour takes the rounding; gates |v| <= 4.0, white in [1/32, 2.0]).
  - boot arg display_colour=0 disables it; gate on profile.board popsicle/pandora -> we added pudding.
- Ported into hyper-90a5447 (patch kernel/dd-map-cache.patch), kernel mach.ufs-root-c72042821829, boot_b 4f6b695b.
  Verify after flash: no "selector 55 not implemented"; `colour: change N (asked M times): on; of 32768: red ...`.

## Lock-screen freeze of 4f6b695b (kernel c7204282 + Auto-Lock-live rootfs) and the bounded boot grace (2026-12-30 07:57)

- Symptom: 4f6b695b boots to the lock screen (regulatory "!" badge) but swipe-up does nothing; 614037f5 (old kernel
  + old rootfs) works. 0aa36381 (kernel 734f79fe + new rootfs) also froze. A full power-off/on restores booting.
  NOTE: `fastboot get_staged` returns the copy staged by the last `fastboot oem log` — always run `oem log` first
  (a stale staged copy had made it look as if the boot hung at the mpss PAS step).
- arena.ai (Agent mode) verdict on our diff: dd_lock deadlock ruled out (both holders bounded: presenter
  dd_show_frame incl. dd_flush_wait <= ~50 ms; hakios_display_colour: dsi_reachable <= 2x10 ms + math + MMIO; lock
  order dd_lock -> scan_lock one-way; upstream ships the same, live-tested 12-22). Swap give-back sites checked:
  only swapGiveBack() and the presenter pop touch fSwapFirst/fSwapsWaiting. Top suspect: the Auto-Lock/display-mode
  path running for the FIRST time on this phone — the old rootfs held the idle timer +24 h; the rebuilt
  libhakios-backlight ("Auto-Lock is live, no boot grace") lets SpringBoard's idle timer fire ~10 s after the last
  touch -> first Dim->Off transition -> hw.backlight.power -> kernel apply_dark + DCS 0x28 -> if that wedges on the
  pudding panel (or the lib's typed hooks fail on 27.3 -> Darwin's BLS backlight watchdog aborts SpringBoard), the
  lock screen stays frozen. Second suspect: the first-ever DSPP/PCC colour flush (selector 55 arrives at
  window-server bring-up, before the lock screen renders — one grep of "colour:" in the new log settles it).
- Fix candidate: bounded boot grace in components/brightness/inject_backlight.c (kernel/backlight-boot-grace.patch):
  capture the SBIdleTimerGlobalCoordinator instance in the reset hooks and reset the idle timer every 10 s for the
  first 180 s after SpringBoard starts (not the old +24 h, which got baked into the timer at boot and could not be
  re-asked on 27). Build boot_b eaae67af = kernel c7204282 + rootfs with the grace lib.
- Diagnostic protocol for the next re-flash: `oem log` then `get_staged` at T and T+60 s at the frozen state;
  grep "dd: per frame", "the presenter waited", "colour:", "idle timer", "display mode", "boot grace", "BLS",
  "watchdog", "SIGTERM". Optional boot args: display_colour=0 (colour path off), bl_trace=1 (every display mode).

## Diagnostic image c55a4312 (2026-12-30 08:04)

- boot_b c55a4312 = kernel 1ae9f67a (c7204282 with `display_colour` defaulting to 0 — colour/PCC path off unless
  display_colour=1) + rootfs with `bl_trace` defaulting to on (every display-mode transition logged) and the 180 s
  boot grace. Source defaults were reverted after the build (colour on, bl_trace off) — only this image has them.
- Test order: flash eaae67af (grace, colour on) first; if it freezes at the lock screen immediately, flash c55a4312:
  boots + log shows "colour: ..." absent and "hakios: SpringBoard: display mode ..." lines → the colour path is the
  culprit; still freezes → neither grace nor colour → the rebuilt rootfs libs or the dd_map/fb_late kernel diff.
- Log protocol: `fastboot oem log` THEN `fastboot get_staged` (get_staged returns the last staged copy).

## Lock-screen freeze bisect results (2026-12-30 08:49)

- Frozen at the lock screen (swipe dead, regulatory "!" screen): 4f6b695b (kernel c7204282 + new rootfs),
  0aa36381 (old kernel 2388fe9f + new rootfs), eaae67af (c7204282 + grace backlight), c55a4312 (kernel 1ae9f67a,
  colour OFF, bl_trace on, grace). Works: 614037f5 (old kernel + old rootfs).
  => NOT the colour/PCC path (colour off still froze), NOT the idle timer (180 s grace still froze ~90 s in),
     NOT the dd_map/fb_late kernel diff (old kernel + new rootfs froze). The common factor is the NEW ROOTFS
     (userland rebuilt by inj26.sh + iconagent ICON_FIX 5 + backlight Auto-Lock + videodec + gallery-tiles-reset 1230a).
- Diagnostic c55a4312 boot log (seen before the phone was rebooted): SpringBoard up (16 lines), "colour:" absent,
  "hakios: SpringBoard: display mode 3 (AlwaysOnLive): panel lit", idle timer resets happening (telephony filter),
  dd: per frame lines present (map 0-159 us, registers ~90 us, latch wait 3-6 ms), presenter waited 76-97 ms.
- Next bisect image 0b170034 = kernel c7204282 + new rootfs with the backlight lib reverted to the old behaviour
  ("idle timer +24h keep-awake active (Auto-Lock held off)", timeout hook installed, no grace timer): boots => the
  Auto-Lock/display-mode lib is the culprit; freezes => another rebuilt lib / videodec / gallery reset in the rootfs.

## "iOS refuses to reboot from PC commands" — arena.ai verdict + loader fix (2026-12-30 09:25)

- Question: `oem fastboot`/`reboot` on the loader's `xnuloader` channel answer OKAY but the phone often does not
  reboot (or comes back into iOS). Arena (Agent mode, /tmp/reboot_answer.txt, /tmp/arena_insights_reboot.md):
  1. UEFI stays resident and valid after XNU boots (ExitBootServices is never called; per-core MMU; loader core polls,
     no IRQs after 24 s; timers CNTVCT only) — reset_system from the loader core is not dead in principle.
  2. #1 failure = SPMI arbiter contention on fastboot_mark: the kernel's PMIC arbiter driver (buttons, battery, torch,
     bt, haptic, thermal) has constant traffic; its own comment: "with two at once the arbiter drops one". Early after
     boot few users -> the SDAM write lands; once iOS is up it often does not (the 2 ms channel-status poll expires).
  3. Reset choice: PSCI SYSTEM_RESET (0x84000009) via SMC is the clean path and verified on this phone
     (pudding.dsc "PSCI reset works"); loader already has psci_call() (othercore_start.c, PLAT->psci_hvc conduit).
  4. Loader-core fault (exception.c -> reset_system(0) + spin) or "log: NOT WRITTEN to logdump" (UFS transfer list
     contention) are the other failure shapes; dead-man watchdog dormant (HOST_SILENCE_SECONDS=180, not armed).
  5. USB channel stays alive only because the kernel USB is opt-in (usb=/usb_= args absent) — do not add them.
- Loader patch (loader/return-reboot-psci.patch, loader/return.c): reboot() calls psci_call(0x84000009,0,0,0) first,
  falls back to ST->rt->reset_system(0); fastboot_mark() retries 3x (10 ms apart) with a 20 ms channel poll instead of
  2 ms; logs "the SDAM write N of 3 did not land, again". Built into boot_b 089cf624 (loader.efi + payload-menu.bin
  rebuilt, strings verified), kernel c7204282, rootfs = current (old +24h backlight lib).
- Still open: every build with the NEW rootfs (userland from hyper-90a5447, rebuilt by inj26.sh) freezes at the
  regulatory lock screen within 1-15 min (4f6b695b, 0aa36381, eaae67af, c55a4312, 0b170034); 614037f5 (old kernel +
  old rootfs, older userland tree) works. Colour off, idle-timer grace, and the old +24h backlight lib did not stop
  it. Next: compare the old rootfs images in ios27/ (root26-darwin-24c69-m2v.apfs, ...-keepawake.apfs) with the new
  root26-darwin-dsu.apfs via tools/apfs/apfs-tool census to find which dylibs changed.

## Rootfs bisect: old vs new rootfs differ only in inject.conf + backlight + iconagent + videodec (2026-12-30 09:50)

- tools/apfs/apfs-tool census of the old rootfs images in ios27/ (root26-darwin-24c69-m2v.apfs) vs the new
  root26-darwin-dsu.apfs: identical userland except /etc/inject.conf (+1 line), libhakios-backlight.dylib
  (53760 -> 53792), libhakios-iconagent.dylib (89408 -> 89504, ICON_FIX 5), libhakios-videodec.dylib (new, 2969200).
  The old inject_backlight_keepawake.c source differs from hyper-90a5447's only by the +24h/grace block, and the
  0b170034 build with that behaviour reverted still froze => backlight lib unlikely.
- Next bisect build 575618cd = kernel c7204282 + rootfs with the videodec inject.conf line commented out (no
  videodec injected into mediaplaybackd/videocodecd/mediaparserd/WebKit.GPU/WebContent/Photos/assetsd/
  photoanalysisd/mediaanalysisd) + loader reboot fix. If it stays alive -> the videodec injection is the freeze
  cause; if it still freezes -> ICON_FIX 5 (iconagent) or the rebuilt backlight lib.

## ROOT CAUSE of the lock-screen freeze: inj26.sh had no 24C69 case -> libhakios-sb built without the 24C69 SpringBoard hooks (2026-12-30 10:00)

- Every rebuilt-rootfs build froze at the regulatory lock screen (4f6b695b, 0aa36381, eaae67af, c55a4312, 0b170034,
  575618cd) while 614037f5 (old rootfs) worked. Eliminated: colour/PCC (colour off), idle timer (180 s grace), old
  +24h backlight behaviour, videodec injection (575618cd froze without it), the kernel diff (0aa36381 = old kernel +
  new rootfs froze).
- The old rootfs was built with ios27/inj26-24c69.sh which has a `24C69)` case with the 24C69 SpringBoard offsets
  (SB_ACTIVATION=0x22a586c04 SB_SETUP=0x22a6f5bb4 SB_SNAPSHOT_FORMAT=0x2bb5dbd38 SB_LONG_PRESS=0x22ab885b0
  SB_POSTER=0x22a39d5c8 SB_DEFS=(-DHAKIOS_IOS27)). hyper-90a5447/darwin/userland/inj26.sh has only 23G90/24B119/
  24A437 and a `*)` default that prints "inj26.sh: no SpringBoard addresses for $BUILD: those hooks will be left
  alone" -> rebuilding the userland with BUILD=24C69 produced libhakios-sb.dylib WITHOUT the SpringBoard hooks
  (activation state, setup assistant, snapshot format, long press, poster switcher) -> the phone sat at the lock
  screen not activated: the regulatory screen, swipe-up did nothing.
- Fix: added the 24C69 line to hyper-90a5447/darwin/userland/inj26.sh (same offsets as ios27/inj26-24c69.sh),
  rebuilt inj26 (no warning), rootfs, boot_b c9f2f377 (kernel c7204282, videodec restored, old +24h backlight lib,
  ICON_FIX 5, gallery reset, loader reboot fix). Boot log now: "hakios: SpringBoard: activation answered here, setup
  assistant refused, application snapshots ..." and the phone stays alive (6+ min, LTE registered, dd stats:
  map 0 us, registers 58 us, latch 4.2 ms).

## Auto-Lock-live build 6905549b (2026-12-30 10:12)

- With the 24C69 SpringBoard hooks restored (c9f2f377, stable), the backlight lib was put back to the source's
  "idle timer left as iOS sets it (no boot grace): Auto-Lock is live" (components/brightness/inject_backlight.c),
  rebuilt inj26 + rootfs + boot_b 6905549b (kernel c7204282, videodec, ICON_FIX 5, gallery reset, loader reboot fix).
  This re-enables the screen timeout / Auto-Lock the user asked for; not yet flashed (phone on c9f2f377).

## "Always reboot from iOS no matter the state" + the channel-death fix (arena patches applied 2026-12-30 14:50)

- Arena (Agent mode, /tmp/reboot_always_answer.txt, insights /tmp/arena_insights_reboot_always.md) root cause of the
  "channel died": usb.c usb_wait() abandons a transfer after 3 s when a kernel runs but never cancels it (abort_xfer
  in usb_device_protocol never called); a stalled staged-upload chunk (get_staged, 1 MiB chunks) leaves the IN
  endpoint armed; every later reply sends on the busy endpoint -> refused -> timeouts while the loader core keeps
  polling; one fastboot reboot squeaked through on the host's port reset (DeviceStateChange flushes endpoint state).
  Nothing resets the phone because only kernel-heartbeat silence triggers OTHER_CPU_HUNG, not channel silence.
- Four patches (patches-arena-2026-12-30/01..04, applied to sources; hunk headers were miscounted so they were
  re-counted with fixpatch.py, loader.c hunk inserted by hand):
  01 usb.c + commands.c: abort_xfer on abandon, usb_in_busy tracking, cancel before send, log state changes.
  02 return.c/commands.c/run.c/loader.c/autoboot.c: new `oem stop` and `oem stop fastboot` (orderly loader_return ->
     SDAM mark + logdump once-flag -> reset into bootloader fastboot), fastboot_mark 12 tries x 50 ms, PSCI-first
     reboot path (no bare reset_system), kernel reason 5 path, logdump once-flag read/cleared in autoboot().
  03 base.c/run.c/othercore_start.c/watchdog.c/exception.c: wdt_arm print on every exit, host_wdt=1 boot arg (PC is
     the only Haven petter; PC silence 180 s -> bite -> reset), 30 s flush_log, PSCI in the exception hook.
  04 kernel bsd/dev/board/buttons.c: hakios_spmi_sdam_mark() via the serialized SPMI stack + sysctl
     hw.loader.fastboot=1 -> SDAM mark -> loader_return(5).
- Sources tarball sources/kernel-src.tar.gz refreshed with the patched sources. Test matrix T0-T6 in the answer:
  T0 watchdog print; T1 `oem stop`; T2 `oem stop fastboot`; T3 `oem fastboot`; T4 sysctl hw.loader.fastboot=1;
  T5 channel-death repro (15 min idle + get_staged); T6 host_wdt=1 + untethered removed.

## Patch 05 verified: the loader's USB channel now self-heals (2026-12-30 15:38)

- boot_b 174f6be2 (loader 01-03 + 05, kernel 9968de3f, Auto-Lock rootfs) on the phone: after the boot, with no host
  traffic, the log shows `usb: no host word for 35/65/95/125 s: both endpoints re-armed` then
  `usb: no host word for 185 s: the device protocol is restarted` -> `usb: started`; the channel answered `oem log` +
  `get_staged` (1.3 MB) right after. A second idle cycle (display off: `hw.backlight.power = 1` then `= 0` from
  SpringBoard) again ended with `the device protocol is restarted` -> `usb: started` and the channel answered again
  at 15:38:28. So the 12-30 "channel died after idle/display-off" is fixed (H2/H3 healed by the 30 s re-arm + 150 s
  protocol restart; H1 drained 8 events/pass).
- Notes: the loader's print does not render %u ("usb: state u", "usb: event u") — cosmetic; `oem fastboot` from the
  xnuloader channel to bootloader fastboot worked in ~15 s (again); a `fastboot flash` interrupted mid-write (device
  vanished) left boot_b intact (phone booted the old build).

## 557153f3 (hand-05 base + 06 touch + v2 health, wdt stripped) and the fb_late=1 GPU build 21913fad (2026-12-30 16:50)

- 2b84c64f and 7923974b used arena's real-05 base (usb_health in usb.c + 08) and were both silent: usb_health never
  acted, the channel never healed; 7923974b (wdt_arm armed) also hung on the Apple logo for >10 min ("stuck non
  apple logo") and the channel never healed. Reverted to the hand-05 base (usb_health in usb.c, usb_started
  file-scope, re-allocating rx buffers on restart) with commands.c from 06 (oem tap/swipe, oem stop/stop fastboot)
  and the v2 health by hand (restart at 30 s host silence, retry every 30 s, usb_connected=1 + "usb: started
  (connected)"; the 150 s tier removed), wdt_arm() still stripped by dualboot_step4a_pack_usb.sh sed.
- boot_b 557153f3 (kernel 3209773c, Auto-Lock rootfs) on the phone: channel alive the whole session; `usb: started
  (connected)` after each ~30 s silence restart, log fetched (1.3 MB); `oem tap` / `oem swipe` reply OKAY and the
  kernel touch executor posts them (hw.touch.* sysctls exist); a tap woke the display (hw.backlight.power = 1
  (write 3)). So: hand-05 + v2 health heals, real-05 does not (the difference is still unexplained — arena suspects
  the usb_connected hole / the strange-event bail in usb_wait; 7923974b's loader log was never captured).
- GPU stats from 557153f3 while active: `frames in 5006 ms (51 a second), 6631 us each in the driver, after
  1460 us waiting for the GPU ... 206 swaps waited ...`; `dd: per frame: map 0-1 us, registers 63-68 us, the wait
  for the latch 4884-6560 us; 257 frames`; `presenter waited 219 us`. The latch wait dominates; the serial chain
  commit tail + GPU fence 3.74 ms + dd 0.55 ms + latch wait W 7.2-8.6 ms straddles the 8.33 ms frame period.
- Lever built: fb_late=1 (swap given back one frame late at the end of show(N+1), swap queue 2; hyper
  drivers/iokit/MiniIOMobileFramebuffer.cpp `static TUNABLE(uint32_t, gLate, "fb_late", 1)`), kernel
  21913fad86df, packed boot_b 21913fad (sha256 1997829e...; loader = 557153f3 sources, same Auto-Lock rootfs).
  NOT YET FLASHED (phone unplugged by the user 16:47, will be reconnected tonight). Risk: dd4 flicker from the
  early return — watch for it; revert gLate to 0 if so.
- sources/kernel-src.tar.gz refreshed from trial-ghtg5cjp (osfmk/arm64, bsd/dev/board, iokit Kernel fb driver with
  fb_late=1, loader.c + src); the old tarball already contained osfmk/arm64/psci_smp.c (arena had asked for it).
