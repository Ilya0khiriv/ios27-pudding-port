# Compiled boot files (latest build, 2026-12-30, cmdline 497 chars: tu_gen8=127 adsp_mic_ios=2 mg_keep=1 m2v_memoryless=1 gpu8_speed=11 (826 MHz) wallpaper_raster=0 (libhakios-wallpaper leaves CollectionsPoster's shape layers alone so its animation is not flattened to a still image); fb_hz default 120, gpu8_preempt default 1, fb_double default 0; HM_POSTERS includes WeatherPoster, DynamicBackgroundPosterExtension, GradientBackgroundPosterExtension, WeatherFace; metal2vulkan 2d78d33a + iDroid PR #5787 hand-applied)

- `boot_b-avb.img` (100663296 B, sha256 4d50d2a36e6ef768f753ddd3d81288414c625dbbf2661a49bc2ef45f014faa7c) — slot_b boot image
  (UEFI FD 1220x2656 + ios-hyper loader payload: iOS autoboot 5 s, `oem fastboot`, thermal=2, tu_gen8=127, adsp_mic_ios=2, mg_keep=1, m2v_memoryless=1, gpu8_speed=11, wallpaper_raster=0; poster extensions in HM_POSTERS; new GPU stack in md1).
  Flash: `fastboot flash boot_b boot_b-avb.img`.
- `test-boot.img` (2682880 B, sha256 0aa46ad9e13e9b863abc647617cdb6bedc3b838504790fd321dd5334859317a1) — RAM-boot test image.
- `loader.efi` (463360 B, sha256 dc70c1a3f2198d55dffe9038c3ea3a0a308560f56e2dd8cbffef5c440a0dcef7) — ios-hyper loader.
- `payload-menu.bin` (463536 B, sha256 bb0ac4e636df64c0f58a08c4d0b4db423e9919110abd94e67a16132a3ff9d7bf) — payload (menu, 5 s, autoboot boot_b).
