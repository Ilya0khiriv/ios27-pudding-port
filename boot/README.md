# Compiled boot files (latest build, 2026-12-29, cmdline 499 chars: tu_gen8=63 adsp_mic_ios=2 gpu8_speed=12 gpu_fair_ms=16, gpu8_preempt default 1 (on), fb_double default 0 (fb_direct scanout); GPU stack = pandora-ios Turnip + metal2vulkan 2d78 + AdrenoMetal bfb49d4)

- `boot_b-avb.img` (100663296 B, sha256 955fc5a3ab5e038b434b8e2b2bced1945d683875ca5d6fb210777a5f4f6337ed) — slot_b boot image
  (UEFI FD 1220x2656 + ios-hyper loader payload: iOS autoboot 5 s, `oem fastboot`, thermal=2, tu_gen8=63, adsp_mic_ios=2; new GPU stack in md1).
  Flash: `fastboot flash boot_b boot_b-avb.img`.
- `test-boot.img` (2682880 B, sha256 0aa46ad9e13e9b863abc647617cdb6bedc3b838504790fd321dd5334859317a1) — RAM-boot test image.
- `loader.efi` (463360 B, sha256 dc70c1a3f2198d55dffe9038c3ea3a0a308560f56e2dd8cbffef5c440a0dcef7) — ios-hyper loader.
- `payload-menu.bin` (463536 B, sha256 bb0ac4e636df64c0f58a08c4d0b4db423e9919110abd94e67a16132a3ff9d7bf) — payload (menu, 5 s, autoboot boot_b).
