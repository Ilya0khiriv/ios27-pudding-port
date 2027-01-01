# HANDOFF — Xiaomi 17 (pudding) iOS 27.3 port (read this first)

Written 2026-12-31 ~23:45 local (UTC+5) when switching harness. Everything a new agent needs to continue: where things live, what is done, what is in flight, the rules.

## 0. The goal (user's order)

**SIM first → then GPU (YUV video-layer lag) → then camera.** Do not jump ahead. (Memory topic `goal-order-sim-gpu-camera`.)

## 0.1 Current state — 2027-01-01 ~17:50 (iOS restored, dual19 probe building)

- **iOS 27.3 is booting again from a fresh 64 GB DSU on the phone** (the user had wiped it; HackiOS GSI was removed with `gsi_tool wipe`). Installed with
  `{ cat /data/local/tmp/ios-hyper-system.img; head -c 57829457920 /dev/zero; } | gsi_tool install --gsi-size 64000000000 --userdata-size 1073741824`
  (128 GB no longer fits: needs 128+6+16=150 GB, ~130 GB free). `gsi_tool status` → normal / [0] dsu / installed: system_gsi + userdata_gsi. The last step `enableGsi` fails ("Could not make live image bootable: error code 1", because `/metadata/gsi/dsu/install_status` is absent) — **harmless for the hakios loader**.
- **Why the first boot after that install failed**: the loader reads the *first* lp_metadata copy it finds in the `metadata` partition by magic. At that boot the copy it found (`0x1061000`) was a stale one (3458 extents, first sector `0x25f6000`) → the kernel mounted a broken System volume → `/sbin/launchd.darwin: Input/output error`, `adsp_dtb.b01 read error 5`, `the kernel halted (iOS's Shut Down)`. The good metadata written at 17:15 sits at `0x10e5000` (3447 extents, first sector `0x26e0000`); 20/20 sampled blocks through the extents matched `system27.apfs` md5. Booting again with it worked: `/private/tmp/live136.txt` = SpringBoard up, MegaFon LTE registered, `cell:` line with `prov2 result 0/0, secGW 0x0100, nas2 bound 1, stage 4`.
- **Note**: `restart-to-ios.sh` aborts on its IBootControl check (`service call android.hardware.boot.IBootControl/default 9 i32 1` now returns a 1-word parcel `00000000 '....'`), but the call still works and slot b is already active (code 1 = getActiveBootSlot → 1). Workaround: write the `IOSHNEXTios` wish by hand (dd at `95*256` of `/dev/block/by-name/boot_b`) and `svc power reboot`; or `adb reboot` right after the script (the wish is written before the failed check).
- **dual20 (ChatGPT reply `1b1ddb6`, patched `d60ebe4`) — mode 1 read WORKS**: booted `modem_map=1 modem_data_off=1` (no `modem_sim_slot`), kernel from patched `mpss-dual19.c` + plantrace shim `cellular-dualui7.m` (commit `d60ebe4`). Log `/private/tmp/live139.txt`:
  `mpss: map: txn 7101 msg 002f result 0/0 (error 0x0000)` → `L1 card 1 apps 2 USIM0 state 7 aidLen 16`, `L2 card 1 apps 3 USIM0 state 7 aidLen 12`, `GW 0000/0100`; `txn 7102 msg 0063 result 0/0` → `L1=P1 L2=P2`; `inspect cards=1 pair=12 capabilities unqueried`; `mode 1 verified at step 1 pair 12 GW 0000/0100`. So 0x001e is simply rejected (error 0x47 = 71 = INVALID_QMI_COMMAND), 0x002f/0x0063 answer fine and the modem is on the identity map 12 (L1=MegaFon physical, L2=YOTA eUICC).
- **In flight — dual21 (`mpss-dual21.c` = dual19 + mode 2..4 skip 0x001e, capabilities unqueried)**: mode 2 (`target=21`) sends ONE UIM 0x0062 `{1,9,0,2, 2,0,0,0, 1,0,0,0}` (pair 21 = L1←P2 eUICC, L2←P1 physical) only if `modem_data_off`, no `modem_sim_slot`, both cards state 7 (READY), apps 2/3 as read by 002f; then polls 0063+002f 16×1 s for pair 21 with L1 gw 0000 / L2 gw 0100 both state 7. Kernel build `/tmp/kernel-dual21-build.log` → step4b (CMDLINE switch to `modem_map=2 modem_data_off=1`) → flash → check `mpss: map:` lines. Mode 3 = revert to 12; mode 4 = verify 21.

## 1. Where everything lives

- **Repo (public, always keep updated)**: https://github.com/Ilya0khiriv/ios27-pudding-port
  - local clone: `/Users/ilya/pudding-port` (latest commit `d29df77`, in sync with origin; push a 96 MiB boot image with `git -c http.postBuffer=524288000 -c http.lowSpeedLimit=0 -c http.lowSpeedTime=0 push origin HEAD`; the first attempt may time out — retry).
  - `boot/README.md` = build history with sizes/sha256; `boot/boot_b-avb.img` = latest flashed image.
  - `patches-arena-2026-12-31/` = every source snapshot and every AI answer:
    - kernel: `mpss-dual12-2026-12-31.c` … `mpss-dual17-2026-12-31.c` (+ the newer `mpss-dual18-2026-12-31.c`, see §4), base `mpss-esim-probe-2026-12-31.patch`, `mpss-esim-dual-layoutA-2026-12-31.patch`.
    - shim: `cellular-dual-2026-12-31.m`, `cellular-dual2-…`, `cellular-dualui5-…`, `cellular-dualui6-2026-12-31.m` (latest flashed).
    - AI answers: `chatgpt-dual-sim-answer-1.txt` (the 0x0038/NAS-bind model), `chatgpt-dualsim-audit.md`, `chatgpt-dual-sim-answer-2-android.txt` (HyperOS DSDS evidence), `chatgpt-nas-bind-answer.txt` (0x0045 TLV, active-subscriptions mask), `chatgpt-specifier-injection-answer.txt` (how the SIMs rows got rendered), `chatgpt-gpu-answer-yuv.md`, `chatgpt-camera-answer.md`, plus earlier arena answers `arena_*.txt`.
  - `scripts/INSIGHTS.md` = hard-won device notes (loader protocol `fastboot oem log`/`get_staged`/`oem tap`/`oem stop fastboot`, etc.).
- **Build VM** (QEMU aarch64, SSH `ssh -o StrictHostKeyChecking=no -p 2222 ilya@127.0.0.1`, key auth already set up): **it was DOWN when this handoff was written** (no qemu process → port 2222 refused). Restart it:
  ```
  /Users/ilya/homebrew/bin/qemu-system-aarch64 -machine virt,accel=hvf -cpu host -smp 4 -m 8192 \
    -drive if=pflash,format=raw,readonly=on,file=/Users/ilya/homebrew/share/qemu/edk2-aarch64-code.fd \
    -drive if=pflash,format=raw,file=/Users/ilya/igsi-work/vm/vars.fd \
    -drive if=virtio,file=/Users/ilya/igsi-work/vm/disk.qcow2,format=qcow2,cache=none,discard=unmap \
    -netdev user,id=n0,hostfwd=tcp:127.0.0.1:2222-:22 -device virtio-net-pci,netdev=n0 \
    -display none -serial file:/Users/ilya/igsi-work/vm/vm.log -pidfile /Users/ilya/igsi-work/vm/qemu.pid
  ```
  (run in background; SSH comes up in a few seconds). Inside the VM (`/opt/work/ios27_mi17`):
  - working sources: `hyper-90a5447/components/cellular/cellular.m` (shim) and `hyper-90a5447/drivers/board/mpss.c` (modem driver). The kernel build reads `pudding-build-f5_b7peo/inputs/hyper/drivers/board/mpss.c` → **copy the patched mpss.c there too**.
  - kernel rebuild: `cd /opt/work/ios27_mi17 && python3 pudding_ufs_root.py --force` (prints `OK: mach.ufs-root-<name> … sha256: …`; log e.g. `/tmp/kernel-dualNN-build.log`). Needs `--force` because the receipt check only looks at the old kernel file hash.
  - rootfs (shim dylib) rebuild: `rm -f ios27/root26-darwin-dsu.stamp && cd /opt/work/ios27_mi17 && PUDDING_REDWOOD_ROUTE=0 bash ./dualboot_step4a_pack_usb.sh` → ends with `=== Step 4A pack OK …`.
  - boot_b build: `cd /opt/work/ios27_mi17 && PUDDING_REDWOOD_ROUTE=0 bash ./dualboot_step4b_build_boot_b.sh` → `out/dualboot_build/boot_b-avb.img` (prints `SHA256(boot_b-avb.img) = …`). The boot cmdline (boot args) is the `CMDLINE="…"` line in `dualboot_step4b_build_boot_b.sh` (≤ 520 chars; it now ends `… wallpapaper… th_gtrip=880 modem_sim_slot=2"` — see §4).
  - fetch image: `scp -o StrictHostKeyChecking=no -P 2222 ilya@127.0.0.1:/opt/work/ios27_mi17/out/dualboot_build/boot_b-avb.img /private/tmp/boot_b-<name>.img`.
  - ready-made chain scripts on the Mac: `/private/tmp/build_dual15.sh`, `build_dual16.sh`, `build_dualui5.sh`, `build_dualui6.sh` (templates: wait kernel OK → upload shim → step4a → step4b → print sha), `/private/tmp/flash_dual15.sh` (wait for the phone → flash → boot → pull log).
- **Phone flashing / logs** (USB):
  - when iOS is running the device shows as `xnuloader fastboot` in `fastboot devices`. Pull the live log: `fastboot oem log` then `fastboot get_staged /private/tmp/liveN.bin`, then `tr -d '\000' < liveN.bin > liveN.txt` (≈1.3 MB text, ring drops old lines; logs in `/private/tmp/live1xx.txt`, latest relevant: `live130` = dual17 bind success + YOTA registered, `live134/135` = duaLUI5/6).
  - to reboot into the bootloader fastboot from iOS: `fastboot oem stop fastboot` (loader command), wait for `fastboot devices` → `f39ff1d fastboot`, then `fastboot flash boot_b <img>`, `fastboot reboot`.
  - when the phone is in Android (HyperOS): `adb devices`; `adb reboot bootloader` (user said it's fine to reboot when needed; if the phone state changes unexpectedly, assume the user did it).
  - user taps the phone himself; he reports what the UI shows.
- **ChatGPT / arena helpers**: `/private/tmp/gpt.mjs` (find chatgpt.com tab; `GPT_TAB_ID=<id>` selects one when several tabs are open; subcommands `state type <file>|clear|attach <files>|send|wait [s]|answer [out]|page [out]|downloads|download <name>|newchat`; the GPU agent patched selectors — backup `/private/tmp/gpt.mjs.bak`; tab-id targeted helpers: `/private/tmp/wait_tab.mjs`, `answer_tab.mjs`, `tabcompose.mjs`, `tabsend.mjs`, `tabclick.mjs`, `tabstate.mjs`, `tabdump.mjs`). Chrome runs with `--remote-debugging-port=9222 --user-data-dir=/Users/ilya/.chrome-arena` (never close it).
  - chatgpt tabs at handoff: `7951…` = **old Dual SIM thread** `https://chatgpt.com/c/6b36787f-2dd4-83ed-b30c-411947f6d85a` (all SIM context); `41FE…` = GPU Instant chat `…/c/6b369ad2-c948-83ed-862a-8a3eb68cb970`; `5BD8…` = camera chat `…/c/6b369a4d-2620-83ed-ac42-e9ebc887f22b`; `6b36963c…` = GPU Work-model thread paused on usage limit (resets Jan 1, 01:38; 5 intermediate notes; "go on" resumes).
  - **OpenAI Plus usage limit was hit** ("You're out of usage until Jan 1, 1:38 AM"). Rule (memory `chatgpt-limit-then-arena`): when ChatGPT limit is used → use arena.ai. arena.ai's Agent tab is `https://arena.ai/agent/01a2c8ba-9426-779b-b275-1246a85b5c54` (tab `C36C…`, now at arena.ai/chat; Mode button → Agent; `/private/tmp/arena_post.mjs` was being built to post there — note arena.ai ALSO showed "Daily usage limit reached" at 23:50). Never time-box or limit a prompt to arena (memory `web-ai-arena-agent`).
  - Saved answers: `/private/tmp/gpt_msg16_full.txt` (main dual-SIM answer), `gpt_audit_full.md`, `gpt_msg17_full.txt` (Android DSDS follow-up), `gpt_msg18_full.txt` (NAS bind answer), `gpt_msg20_specifiers.md` (specifier injection), **`/private/tmp/gpt_gpu_answer.md`** (GPU YUV plan — read after SIM), **`/private/tmp/gpt_camera_answer.md`** (camera plan — for later).
- **Memories** (read the relevant ones):
  - user memory `/Users/ilya/.qwen/memories/` — notably `feedback/push-compiled-boot-files-to-git.md` (commit+push after every step, "update github always"), `feedback/chatgpt-limit-then-arena.md`, `feedback/web-ai-arena-agent.md` (arena rules, never time-box), `feedback/verify-every-change-by-testing.md`, `user/no-tables-in-answers.md` (never markdown tables in chat replies).
  - project memory `/Users/ilya/.qwen/projects/-Users-ilya-77513f91e0d1c1f4/memory/` — `project/goal-order-sim-gpu-camera.md`, `project/chatgpt-page-driver.md`, `project/agent-context-from-github-repo.md` (always give an AI the GitHub link + commit of the changed source), `feedback/web-ai-arena-agent.md`, `project/pudding-esim-probe-2026-12-31.md`, `project/pudding-arena-fixes-2026-12-31.md`, `project/yuv-video-layer-cpu-compose-lag.md`.
- Working copies of every source: `/private/tmp/mpss-dual1N.c`, `/private/tmp/cellular-dualuiN.m`, `/private/tmp/cellular-*.m`, `/private/tmp/gpt_*.txt`, `/private/tmp/live*.txt`, boot images `/private/tmp/boot_b-*.img`.

## 2. What is DONE — SIM (as of the last flashed build)

Flashed build: **boot_b sha `fc8a38390177ff59543f3bd100ed220c75b0cf831075c156aa41f37ac2fa9852`** (`/private/tmp/boot_b-dualui6.img`), kernel `mach.ufs-root-2cb85ddf2e67`, shim `cellular-dualui6-2026-12-31.m`, commit `d29df77`.

- **Modem side — both lines registered at the same time** (layout A, no switch; `modem_sim_slot` absent):
  - physical SIM = logical slot 1 = primary GW (index `0x0000`), registered MegaFon LTE;
  - eUICC = logical slot 2 = secondary GW (index `0x0100`) via UIM Change Provisioning Session `0x0038` (txn 0x39; TLV 0x01 = `01 02 00 02 01` session type 2 activate 1; TLV 0x10 = `[slot 2, eUICC USIM AID]`) → modem answers result 0, error 0, readback `secGW 0x0100`;
  - NAS: on the nas2 QRTR client: Get Supported Messages `0x001E` (bitmap 45 bytes, NAS 0x0045 advertised byte 8 mask 0x20) → **NAS Bind Subscription `0x0045` TLV 0x01 = `01 01 00 01`** (11-byte datagram: `00 54 00 45 00 04 00 01 01 00 01`; the first attempt had the length byte wrong → result 1 error 1 = MalformedMessage) → bound (0/0) → Get Serving System `0x0024` + register indications + `0x005C` dual-standby pref (TLV 0x15 active-subscriptions mask) + `0x007C` + `0x0034`: `SERVING SYSTEM: registration 1 (1 registered), CS 1, PS 1, selected network 2, network 250-11 operator "YOTA", RAT 8 -- REGISTERED ON THE SECOND LINE`.
  - `cell:` log line now carries: `prov2 result 0/0, secGW 0x0100, nas2 bound 1, stage 4, bind 0/0, msgsOK 1`. NAS `0x0022` only sent when bound. Selection-pref domain TLV 0x18; EID APDU/RT TLV framing fixed.
  - Kernel sysctls for the UI: `kern.hakios.cellular2_registered` (int), `kern.hakios.cellular2_operator` (string, e.g. "YOTA"), filled in `nas2_serving_system()`.
- **UI side — Settings ▸ Cellular shows the SIMs group** (verified: `viewDidAppear: inserted 4 specifiers after MOBILE_DATA_SETTINGS`, `installed found, indexPath {length = 2, path = 2 - 0}`, `hakiosLineStatus: slot 1 -> Registered`, `slot 2 -> …`):
  - shim `cellular.m`: `-[PSUICellularController viewDidAppear:]` hooked → after the stock call calls `[self insertContiguousSpecifiers:@[group,row1,row2] afterSpecifierID:@"MOBILE_DATA_SETTINGS" animated:NO]` (rows built by `sims_group_specifiers()`: `+[PSSpecifier groupSpecifierWithName:@"SIMs"]`, two `preferenceSpecifierNamed:target:set:get:detail:cell:edit:` PSTitleValueCell (cell 4) rows "Primary" / "Secondary (eSIM)" with getter `hakiosLineStatus:` (added via `class_addMethod`, encoding `@24@0:8@16`), ids `HAKIOS_SIMS_GROUP/HAKIOS_SIM_1/HAKIOS_SIM_2`, private prop `hakiosSlot` 1/2). The `-specifiers` watch is log-only now (modifying its return did NOT render — ChatGPT answer `chatgpt-specifier-injection-answer.txt`).
  - `hakiosLineStatus:` slot 1 → `Registered`; slot 2 → reads the two sysctls → `"YOTA - Registered"` / `"Not registered"` (was "eSIM - registration unverified" before dualUI6).
  - Earlier shim fixes already in: `PSSimStatusCache.subscriptionContexts` returns both lines (empty array → `@[the_context, second_context()]`), `isDualSimCapable` YES, `CTXPCSimStatusRequest` answered with `CTXPCSimCommonResultResponse initWithResult:@"kCTSIMSupportSIMStatusReady"`, SpringBoard `-[STTelephonyStateProvider isDualSIMEnabled]` YES, `is_second_context()` by slotID, About-page hooks etc.
- The user confirmed he sees in Cellular: "HAKIOS SIM row probe appeared" (that probe row was a diagnostic and is removed in duaLUI6) and "Secondary (eSIM) — registration unverified" (now replaced by YOTA - Registered).
- The SIMs rows are read-only (tap does nothing). "Native" per-line options / eSIM management is a later project (needs eUICC ES10 via UIM APDU + plan list; see discussion in chat ~23:10).

## 3. What is IN FLIGHT — the user asked to SWITCH: eSIM as PRIMARY

**2027-01-01: dual18 (UIM Switch Slot 0x0046) was built but abandoned** — after the 0x0046 switch the card status reports SLOT 2 ABSENT, so the physical SIM could never be provisioned as the secondary GW. ChatGPT (commit `7ce4e4c`, files in `patches-arena-2026-12-31/dual19/`, summary `hand_to_local.txt`) recommends **UIM Switch Slot Extended 0x0062 + readback 0x0063** (map both logical slots in one request) — that is what is now uploaded and building (see §0.1).

Original dual18 plan (kept for reference): boot with `modem_sim_slot=2` so UIM Switch Slot `0x0046` points logical slot 1 at physical slot 2 (the eUICC) — after the switch `primary_gw` is `0xffff`, the kernel sends `0x0038` session type 0 (primary GW) for logical slot 1 (the eUICC USIM AID) → eSIM becomes the primary; then `0x0038` session type 2 (secondary GW) for logical slot 2 → the physical SIM becomes secondary.

Changes made just before the handoff (in `/private/tmp/mpss-dual18.c` and committed as `patches-arena-2026-12-31/mpss-dual18-2026-12-31.c`):
1. mpss.c (`mpss-dual17.c` → `mpss-dual18.c`): removed the `want == 0` gates that blocked the secondary path when `modem_sim_slot=2`:
   - `ready_aid2` is now parsed for `slot == 1` regardless of `want`;
   - secondary GW provisioning condition is now `primary_gw != 0xffff && ready_aid2[0] != 0 && !sim_provisioned2 && uim_port != NULL` (was `want == 0 && …`).
2. `dualboot_step4b_build_boot_b.sh` CMDLINE on the VM: appended ` modem_sim_slot=2` before the closing quote (`… th_gtrip=880 modem_sim_slot=2"`). `grep -c modem_sim_slot=2` = 1 (done before the VM died).
3. Uploaded `mpss-dual18.c` to the VM (`hyper-90a5447/drivers/board/mpss.c` + copied to `pudding-build-f5_b7peo/inputs/hyper/drivers/board/mpss.c`) and started `python3 pudding_ufs_root.py --force` (log `/tmp/kernel-dual18-build.log`) — **the VM died mid-build** (SSH refused at handoff). Check `tail /tmp/kernel-dual18-build.log`; likely just rerun it.

### Next steps, in order
1. Start the VM (§1). Verify: `grep -c modem_sim_slot=2 /opt/work/ios27_mi17/dualboot_step4b_build_boot_b.sh` (=1), `md5sum /opt/work/ios27_mi17/hyper-90a5447/drivers/board/mpss.c /opt/work/ios27_mi17/pudding-build-f5_b7peo/inputs/hyper/drivers/board/mpss.c` (must match `/private/tmp/mpss-dual18.c`).
2. `cd /opt/work/ios27_mi17 && python3 pudding_ufs_root.py --force` (wait for `OK: mach.ufs-root-…`), then `PUDDING_REDWOOD_ROUTE=0 bash ./dualboot_step4b_build_boot_b.sh` (rootfs unchanged since duaLUI6 → step4a reuses it; step4b picks the new kernel + new cmdline), fetch `boot_b-avb.img`.
3. Flash: `fastboot devices` (expect `xnuloader`) → `fastboot oem stop fastboot` → wait `f39ff1d fastboot` → `fastboot flash boot_b /private/tmp/boot_b-<name>.img` → `fastboot reboot`.
4. Wait for boot (`fastboot oem log` + `get_staged`, `tr -d '\000'`, grep `SpringBoard started`), pull the log and read the `cell:` line + `mpss: uim:` lines:
   - expect `LOGICAL SLOT 1 IS POINTED AT PHYSICAL SLOT 2…`, `THE USIM OF SLOT 1 IS MADE THE PRIMARY GW APPLICATION`, then `THE USIM OF LOGICAL SLOT 2 (the eSIM) IS MADE THE SECONDARY GW APPLICATION` for the other card — **watch the names**: after the switch slot 1 holds the eUICC; the `secondary GW` provisioning must go to the physical USIM now in logical slot 2 (`secGW` readback should become `0x0000`, primary `0x0100`),
   - `nas sub2: SERVING SYSTEM: … network 250-02 operator "MegaFon"` (secondary = physical now) while the unbound NAS client (primary subscription) should show the eSIM: `cell:` line `network "YOTA"` / `cellular_operator` = YOTA.
   - The `cell:` line carries: `prov2 result … secGW … nas2 bound … stage … bind … msgsOK …`; `uim: the secondary GW application is slot X application Y … the mapping readback: primary GW … secondary GW …` shows the GW index readback.
5. If the swap works: adjust the shim labels/status so the UI matches (after the switch the slot-1 context is the eSIM): e.g. `sims_group_specifiers()` titles: row 1 "Primary (eSIM)" and row 2 "Secondary"; slot 1 getter could show the operator from `kernel_string`/sysctl `kern.hakios.cellular_operator` (primary now YOTA). Then rebuild rootfs (rm stamp, step4a with `PUDDING_REDWOOD_ROUTE=0`) + step4b, flash, verify. Update `boot/README.md`, commit + push.
6. If the switch does not give the physical SIM as secondary (e.g. logical slot 2 mapping not swapped, or the secondary provisioning not sent/refused): fall back to trying `0x0038` session type 0 for logical slot 2 (eUICC) + type 2 for logical slot 1 (physical) without `0x0046` — or re-ask an AI (ChatGPT thread / arena.ai) what the modem expects; log everything to the `cell:` line.
7. Then (per the goal order) **GPU**: read `/private/tmp/gpt_gpu_answer.md` (48.9k — Instant-model answer after the Work model hit its limit; also `patches-arena-2026-12-31/chatgpt-gpu-answer-yuv.md`; the Work-model thread `…/c/6b36963c-…` paused with 5 notes and may be resumed after Jan 1 01:38) and implement the YUV overlay / zero-copy DPU scanout work (kernel files `kernel/iokit/Kernel/MiniIOMobileFramebuffer.cpp`, `MiniIOSurface.cpp`, the `backlight.c` dd path; earlier arena answer `patches-arena-2026-12-31/arena_yuv_full.txt`).
8. Then **camera**: read `/private/tmp/gpt_camera_answer.md` (33.9k, roadmap from `https://github.com/melvincarroz/ios-hyper`: Popsicle/Pandora SM8850 ios-hyper has working camera; timeboxed plan: audit sources, read HyperOS camera configs via adb, port board config, sensor probe, RAW, ISP,NV12, cameracaptured, Camera.app).

## 4. Rules the user insisted on (do not forget)

- **Keep GitHub updated always** — commit + push after every step (sources, patches, AI answers, boot images, README). 96 MiB image: push may 408 once, retry with `-c http.postBuffer=524288000 -c http.lowSpeedLimit=0 -c http.lowSpeedTime=0`.
- **Never time-box / limit an AI's answer** (arena especially): no "be concise / at most N tool calls / then write the final answer". Say "take as long as you need; no tool-call or time limit". Ask for full reasoning.
- **Always give a new AI the GitHub link + commit** of the changed source (and paths), in addition to attachments: https://github.com/Ilya0khiriv/ios27-pudding-port.
- **When ChatGPT's limit is hit, use arena.ai** (Agent mode, the thread URL above).
- Verify every change by actually running it on the phone and reading the log; report failures honestly.
- Never markdown tables in chat replies (terminal glitch).
- Do not stop halfway: carry work through to a working state.
- The user taps the phone himself; if its state changes unexpectedly assume the user did it.
- The phone runs iOS via boot_b on slot B; Android (HyperOS) is still there on slot A (adb available there; it has working dual-SIM + camera — useful as a reference capture source).
