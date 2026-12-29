# Compiled boot files (latest build, 2026-12-29, cmdline: tu_gen8=63 adsp_mic_ios=2 (497 chars), GPU stack = pandora-ios Turnip + metal2vulkan 2d78 + AdrenoMetal bfb49d4)

- `boot_b-avb.img` (100663296 B, sha256 c5278a12127d8337f22ef0cef7ba3b42a4043154d6b67f2b86a386984cc42183) — slot_b boot image
  (UEFI FD 1220x2656 + ios-hyper loader payload: iOS autoboot 5 s, `oem fastboot`, thermal=2, tu_gen8=63, adsp_mic_ios=2; new GPU stack in md1).
  Flash: `fastboot flash boot_b boot_b-avb.img`.
- `test-boot.img` (2682880 B, sha256 0aa46ad9e13e9b863abc647617cdb6bedc3b838504790fd321dd5334859317a1) — RAM-boot test image.
- `loader.efi` (463360 B, sha256 dc70c1a3f2198d55dffe9038c3ea3a0a308560f56e2dd8cbffef5c440a0dcef7) — ios-hyper loader.
- `payload-menu.bin` (463536 B, sha256 bb0ac4e636df64c0f58a08c4d0b4db423e9919110abd94e67a16132a3ff9d7bf) — payload (menu, 5 s, autoboot boot_b).
