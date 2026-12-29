# Compiled boot files (latest build, 2026-12-29, cmdline 493 chars: tu_gen8=127 adsp_mic_ios=2 gpu_fair_ms=16 th_gclear=770 mg_keep=1 m2v_memoryless=1; metal2vulkan 2d78d33a + iDroid PR #5787 hand-applied; GPU stack = pandora-ios Turnip + metal2vulkan 2d78 + AdrenoMetal bfb49d4; tu_debug removed again)

- `boot_b-avb.img` (100663296 B, sha256 43f8fb6312c9bed4c106401ec33d36b248fee7e847b920e37e0e2196f2dbd61a) — slot_b boot image
  (UEFI FD 1220x2656 + ios-hyper loader payload: iOS autoboot 5 s, `oem fastboot`, thermal=2, tu_gen8=127, adsp_mic_ios=2, th_gclear=770, mg_keep=1, m2v_memoryless=1; new GPU stack in md1).
  Flash: `fastboot flash boot_b boot_b-avb.img`.
- `test-boot.img` (2682880 B, sha256 0aa46ad9e13e9b863abc647617cdb6bedc3b838504790fd321dd5334859317a1) — RAM-boot test image.
- `loader.efi` (463360 B, sha256 dc70c1a3f2198d55dffe9038c3ea3a0a308560f56e2dd8cbffef5c440a0dcef7) — ios-hyper loader.
- `payload-menu.bin` (463536 B, sha256 bb0ac4e636df64c0f58a08c4d0b4db423e9919110abd94e67a16132a3ff9d7bf) — payload (menu, 5 s, autoboot boot_b).
