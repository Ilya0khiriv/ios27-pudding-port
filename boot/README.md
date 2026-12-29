# Compiled boot files (latest build, 2026-12-29, cmdline 495 chars: tu_gen8=127 adsp_mic_ios=2 gpu_fair_ms=16 mg_keep=1 m2v_memoryless=1 tu_debug=sysmem; metal2vulkan 2d78d33a + iDroid PR #5787 hand-applied (transient_reads); GPU stack = pandora-ios Turnip + metal2vulkan 2d78 + AdrenoMetal bfb49d4)

- `boot_b-avb.img` (100663296 B, sha256 47cfd67a63c82a16a56a7aab770ef8e3822437889b4d47dea4182f66ececd161) — slot_b boot image
  (UEFI FD 1220x2656 + ios-hyper loader payload: iOS autoboot 5 s, `oem fastboot`, thermal=2, tu_gen8=127, adsp_mic_ios=2, mg_keep=1, m2v_memoryless=1, tu_debug=sysmem; new GPU stack in md1).
  Flash: `fastboot flash boot_b boot_b-avb.img`.
- `test-boot.img` (2682880 B, sha256 0aa46ad9e13e9b863abc647617cdb6bedc3b838504790fd321dd5334859317a1) — RAM-boot test image.
- `loader.efi` (463360 B, sha256 dc70c1a3f2198d55dffe9038c3ea3a0a308560f56e2dd8cbffef5c440a0dcef7) — ios-hyper loader.
- `payload-menu.bin` (463536 B, sha256 bb0ac4e636df64c0f58a08c4d0b4db423e9919110abd94e67a16132a3ff9d7bf) — payload (menu, 5 s, autoboot boot_b).
