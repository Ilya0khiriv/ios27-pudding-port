# Device and firmware

- Device: Xiaomi 17 (codename `pudding`, model 25113PN0EG), SoC SM8850 (Snapdragon 8 Elite Gen 5),
  Adreno 840 (A8XX), variant SM8 UFS, hw-revision 20000, serial f39ff1d.
- Stock firmware (slot_a, HyperOS, left untouched): **HyperOS 3.0.319.0.WPCCNXM**, Android 16,
  fingerprint `pudding:16/OS3.0.319.0.WPCCNXM:user`, security patch 2026-08-01, bootloader unlocked
  (`fastboot getvar unlocked: yes`), `kernel: uefi`, `hwid.hwid_value=1638400`, `hwid.project=2`.
- Panel: `qcom,mdss_dsi_p3_42_02_0a_mp_dsc_vhm_pmic_b` (DSC video mode), native 1220x2656
  (`mdss-dsi-panel-width = 0x4c4`, height `0xa60`, DSC slice width 0x262 = 610), panel cell id AL4558P044AB1.
- Boot layout: slot_a = HyperOS (boot_a stock), slot_b = iOS 27.3 (24C69) — boot_b = ios-hyper loader + payload
  (kernel, md1 root, cmdline), 128 GB Android DSU image on userdata (system27 image), /fw on DSU.
- iOS: iPhone18,3 / 24C69 (iOS 27.3) rootfs, surfaces 1206x2622 (4864 B/row), `island=2622`.
- Source of these values: `/sys/firmware/fdt` (bootargs `swinfo.fingerprint=...`), `fastboot getvar all`,
  the phone's decompiled DTB (`/tmp/pdt.dts` in the VM).

## SIM / eSIM

- Physical SIM works in iOS: slot 1 (UIM) — ICCID read, MegaFon LTE registered (`mpss: uim: the SIM's ICCID is
  known (physical slot 1)`, `cell: NAS registered, LTE`).
- eSIM: **not possible on this unit** — the CN model 25113PN0EG has no eUICC/eSIM hardware: the phone's own DTB
  (`/tmp/pdt.dts`) has no `euicc` / `esim` node, only the physical UIM; so there is nothing for an eSIM fix to bind to.
