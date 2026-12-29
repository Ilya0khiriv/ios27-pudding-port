# Xiaomi 17 (pudding) iOS 27.3 port — links and what each is for

Saved 2026-12-29. Everything the port relies on or that helped debug it, with a line on why it matters.

## The port we build from

- https://github.com/yechenan/ios27-xiaomi17-pudding — the upstream repo this build follows (v49, commit 6653544): unpack_24c69.sh → kernel_inputs.py → pudding_ufs_root.py → build_24c69_sb_root.sh → build_24c69_m2v_turnip.sh → hardware_step1/2 → dualboot step3/4a/4b. VM copy: `/opt/work/ios27_mi17`.
- https://github.com/yechenan/data-a-live — data-a-live (referenced by the repo): XNU patches (sweet_ufs 0028/0034/0088, USB serial 0248–0253) and tools; VM copy `/opt/work/refs/data-a-live`.
- https://github.com/Project-Silicium/Mu-Silicium — Mu-Silicium EDK2 UEFI firmware; our `puddingPkg` (Silicon/Silicium/SiliciumPkg/Drivers/SimpleFbDxe, Binaries/pudding, port patches from hyper tools/ios-hyper/phone) is built in it; FD at `Mu-Silicium/Build/puddingPkg/DEBUG_CLANGPDB/FV/SILICIUM_UEFI.fd`.
- https://github.com/melvincarroz/ios-hyper — ios-hyper fork the repo's refs/hyper (`hyper-90a5447`) comes from; its issue #8 reports the same GPU log lines we hit.

## Same-family ports worth copying fixes from

- https://github.com/liuran001/pandora-ios — newer ios-hyper fork for pandora (1220x2656) and popsicle: `docs/thermal.md`, `metal-plugin.md`, `boot-args.md`, `external/metal2vulkan/*` patches (metal2vulkan-43e08512-*, metal2vulkan-2d78-*), `adrenometal-{bfb49d4,m2v-43e08512,memoryless,tile-hints,surface-target,nanouniverse}.patch`, `components/metal/plugin`, `uefi/board-pkg.py`, `soc.dtsi thermal { tsens }` + `board.dts thermal { floor-mhz }` + `scmi-perf` (the thermal setup we copied).
- https://github.com/liuran001/pandora-ios/blob/main/CHANGELOG.md — "Metal: twenty-two corrections of metal2vulkan taken from its later commits", depth/stencil in two textures, self-reading depth, memoryless textures, older compilers, tile-hints.
- https://github.com/liuran001/pandora-ios/tree/main/external/metal2vulkan — the patches themselves.
- https://github.com/tiann/idroid — idroid; carries userspace metal2vulkan fixes (PR #4000/#4001 Adreno `vkGetBufferMemoryRequirements` quirk, dma-buf padding).
- https://github.com/Xyvern08371/pudding-ios — another pudding port (NOT the one we use; listed only so it is not confused with the repo above).

## GPU stack

- https://github.com/steelbrain/metal2vulkan — metal2vulkan upstream (our pin: commit 624bab3). Useful: issue #10 (older compilers / llvm.dbg.cu), PR #99 (R10Unorm_X6/RG10Unorm_X12 planes, format 115), PR #108 / 15cb551 (Memoryless → TRANSIENT_ATTACHMENT + LAZILY_ALLOCATED with Private fallback), PR #123 / 56e89332e, PR #122 / adc7aa5, PR #46, PR #72, PR #115, PR #150; CHANGELOG at https://github.com/steelbrain/metal2vulkan/blob/master/CHANGELOG.md.
- https://github.com/UniXNU/AdrenoMetal — AdrenoMetal (our pin 243d63c; pandora uses bfb49d4 which adds `tellHostSurface` → `tu_darwin_note_surface`); PRs https://github.com/UniXNU/AdrenoMetal/pull/10 (rotation/resolve), https://github.com/UniXNU/AdrenoMetal/pull/71 (iOS cfg gates).
- https://gitlab.freedesktop.org/mesa/mesa — Turnip Mesa (our pin 85fda3b → `ios27/obj/libvulkan_freedreno.dylib`); freedreno docs https://docs.mesa3d.org/drivers/freedreno.html (`TU_DEBUG=sysmem,noubwc,nolrz,syncdraw,flushall,…`).
- https://github.com/whitebelyash/freedreno_turnip-CI/releases — prebuilt Turnip builds (tu_v20.5, tu_v20.6-nolrz, tu_vgralloc-exp).
- https://github.com/The412Banner/Banners-Turnip/releases — more prebuilt Turnip.
- https://github.com/UniXNU/UniXNU/issues/314 — UniXNU issue referenced in the GPU research.

## arena.ai answers (Chrome CDP port 9222, profile /tmp/chrome-agent-profile)

- https://arena.ai/agent/01a2c288-18f4-7e33-be03-4803cf25f5d8 — Agent-mode answer (deepest, commit SHAs); tab state in `/tmp/arena_current_tab.txt`, helper `/tmp/t.mjs`.
- `/tmp/agent_answer_full.txt`, `/tmp/web_gemini-3.8-flash-high.txt`, `/tmp/web_gpt-6-luna-max.txt`, `/tmp/arena_gemini-4-hydrogen-high.txt`, `/tmp/arena_gpt-6-luna-max.txt` — saved transcripts.

## Local paths (artefacts)

- VM `/opt/work/ios27_mi17` — repo build root; `hyper-90a5447` (kernel+loader source), `Mu-Silicium` (UEFI), `devices/pudding/{board.dts,soc.dtsi}`, `out/dualboot_build/` (loader.efi, payload-menu.bin, boot_b-avb.img, test-boot.img), `out/kernel-ufs-root.json` (kernel).
- VM `/opt/work/refs` — refs: `ios-hyper` → hyper-90a5447, `data-a-live`, `onepluspad-2pro-macos` (UEFI SPMI/SDAM write reference: `firmware/boot-manager/ErhaiSdam.h`).
- Mac `/Users/ilya/pudding-work` — `system27.apfs`, `dualboot/boot_b-avb.img` (latest flashed), `dualboot/dualboot_step4b_install_boot_b.sh`, `reboot_ios.sh`, `dualboot_step3_install_dsu_128gb.sh`.
- Phone fastboot serial `f39ff1d`; loader USB device name `xnuloader` (fastboot protocol: `oem log`, `get_staged`, `oem screenshot`, `oem read`, `reboot`/`oem reboot`, and our new `oem fastboot`/`reboot-bootloader` → writes SDAM restart reason 0x02<<1 at SPMI slave 0 peripheral 0x71 reg 0x48 via arbiter channels 0x0c900000 + 0x200*476, then cold reset).
