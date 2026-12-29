#!/usr/bin/env bash
set -euo pipefail

REF="../refs/ios-hyper"
MU="port/upstream/Mu-Silicium-7a2ada1"
FD="$MU/Build/puddingPkg/DEBUG_CLANGPDB/FV/SILICIUM_UEFI.fd"
DTB="out/dualboot_phone/sys/firmware/fdt"
BOOT_A="out/dualboot_phone/partitions/boot_a.img"
WORK="out/dualboot_build"
IOS="/opt/work/ios27_mi17/ios27"
mkdir -p "$WORK"

echo "============================================================"
echo "Xiaomi 17 (pudding) Dual-Boot Step 4B:"
echo "  Build permanent boot_b-avb.img (HyperOS / iOS boot menu)"
echo "  + safe RAM-bootable test-boot.img"
echo "============================================================"

KNAME=$(python3 -c 'import json; print(json.load(open("out/kernel-ufs-root.json"))["kernel_out"])')
KPATH="out/$KNAME"
ROOT_DSU="$IOS/root26-darwin-dsu.apfs"
FLASHBOOT="$IOS/flashboot.apfs"
LOADER_EFI="$WORK/loader.efi"

[ -s "$KPATH" ] || { echo "[ERROR] Missing kernel $KPATH"; exit 1; }
[ -s "$FLASHBOOT" ] || { echo "[ERROR] Missing $FLASHBOOT"; exit 1; }
[ -s "$LOADER_EFI" ] || { echo "[ERROR] Missing $LOADER_EFI (run Step 4A first)"; exit 1; }
[ -s "$BOOT_A" ] || { echo "[ERROR] Missing $BOOT_A (run Step 1 first)"; exit 1; }
[ -s "$DTB" ] || { echo "[ERROR] Missing $DTB (run Step 1 first)"; exit 1; }
[ -s "$FD" ] || { echo "[ERROR] Missing $FD"; exit 1; }

echo "[0/5] Rebuilding patched loader.efi (N104AP + no-watchdog + D-cache menu flush)..."
bash ./dualboot_step4a_pack_usb.sh > /dev/null
[ -s "$LOADER_EFI" ] || { echo "[ERROR] Missing $LOADER_EFI"; exit 1; }
[ -s "$ROOT_DSU" ] || { echo "[ERROR] Missing $ROOT_DSU"; exit 1; }

echo "[1/5] Extracting stock AVB vbmeta from boot_a.img..."
python3 - "$BOOT_A" "$WORK/boot_a-vbmeta.bin" <<'PY'
import struct, sys
img = open(sys.argv[1], 'rb').read()
footer = img[-64:]
magic, maj, min_, orig_sz, vb_off, vb_sz = struct.unpack('>4sIIQQQ', footer[:36])
assert magic == b'AVBf', f'boot_a.img has no AVBf footer (got {magic!r})'
vb = img[vb_off:vb_off + vb_sz]
assert vb[:4] == b'AVB0', f'vbmeta at {vb_off} has no AVB0 header'
open(sys.argv[2], 'wb').write(vb)
print(f'      Extracted boot_a-vbmeta.bin ({len(vb)} bytes from offset {vb_off})')
PY

echo "[2/5] Preparing persistent device identity seed..."
SEED_FILE="$WORK/identity.seed"
if [ ! -s "$SEED_FILE" ]; then
  python3 -c 'import secrets; print(secrets.token_hex(8))' > "$SEED_FILE"
fi
SEED=$(tr -d '\r\n' < "$SEED_FILE")
echo "      identity seed saved in $SEED_FILE"

echo "[3/5] Packing HyperOS/iOS boot menu payload (TLMM 0x0f100000, Vol+ GPIO 101, autoboot boot_b, USB fallback)..."
python3 "$REF/arch/arm64/boot/mkpayload.py" -o "$WORK/payload-menu.bin" \
  "loader.efi=$LOADER_EFI" --menu 0f100000:101:5 --autoboot boot_b --usb

python3 "$REF/tools/ios-hyper/mkbase.py" --mu "$MU" --fd "$FD" --dtb "$DTB" \
  --payload "$WORK/payload-menu.bin" -o "$WORK/base-menu.img"

# Daily-driver boot_b cmdline (498 chars <= 500): v48 kernel (5GHz Wi-Fi) + 5G cellular + ADSP dual speakers + Brahma BT + AID8023 haptics + var_flash=ufs (loader_return_after defaults to 0)
CMDLINE="fb_direct=1 bootcpu=1 cpus=7 core0_doze=0 ufs=2 ufs_write=1 var_flash=ufs root_apfs=ufs_darwin untethered=1 gpu=1 gpu8_preempt=0 metal=1 metal_m2v=1 fb_double=1 backlight=2 backlight_dma=1 vbat=1 torch=3 park_small=0 gpu8_speed=10 m2v_block=16 m2v_pools=96 buttons=1 touchscreen=1 scmi_perf=2 island=2622 nw=1 nw_pk=1 nw_pk_cc=0 cell=1 mpss_xo=1 modem_ipa_routes=16 adsp=1 spk=1 adsp_llcc=1 adsp_lnoc=1 adsp_xo=1 bt=2 battmgr=0 haptic=5 identity=$SEED launchd_unsecure_cache=1 thermal=2"
echo "      cmdline length = ${#CMDLINE} chars"
[ "${#CMDLINE}" -le 500 ] || { echo "[ERROR] cmdline too long (${#CMDLINE} > 500)"; exit 1; }

echo "[4/5] Packing boot_b.img via mkrecovery.py (100 MB slot_b)..."
python3 "$REF/tools/ios-hyper/mkrecovery.py" \
  --base "$WORK/base-menu.img" --fd "$FD" --max 100663296 \
  --loader-payload "$WORK/payload-menu.bin" \
  --kernel "$KPATH" --root "$ROOT_DSU" --resident "$FLASHBOOT" \
  --cmdline "$CMDLINE" --label "pudding-ios27 $(date +%Y-%m-%d)" \
  -o "$WORK/boot_b.img"

python3 "$REF/tools/ios-hyper/checkrecovery.py" "$WORK/boot_b.img"

echo "[5/5] Adding AVB footer (boot_b-avb.img) and extracting RAM-testable test-boot.img..."
python3 "$REF/tools/ios-hyper/mkavbfooter.py" "$WORK/boot_b.img" \
  --stock-vbmeta "$WORK/boot_a-vbmeta.bin" --partition-size 100663296 \
  -o "$WORK/boot_b-avb.img"

python3 - "$WORK/boot_b-avb.img" "$WORK/test-boot.img" <<'PY'
import struct, sys
d = open(sys.argv[1], 'rb').read()
ks, rs = struct.unpack_from('<II', d, 8)
up = lambda n: (n + 4095) // 4096 * 4096
open(sys.argv[2], 'wb').write(d[:4096 + up(ks) + up(rs)])
PY

sha256sum "$WORK/boot_b-avb.img" | cut -d' ' -f1 > "$WORK/boot_b-avb.sha256"
cp -f "$WORK/boot_b-avb.img" /mnt/c/Users/Public/boot_b-avb.img
cp -f "$WORK/test-boot.img" /mnt/c/Users/Public/test-boot.img
ls -lh "$WORK/boot_b-avb.img" "$WORK/test-boot.img"
echo "SHA256(boot_b-avb.img) = $(cat "$WORK/boot_b-avb.sha256")"
echo "=== STEP 4B BUILD COMPLETE ==="
echo "Next: 1) Run dualboot_step4b_test_menu_ram.cmd (safe RAM test of menu)"
echo "      2) Run dualboot_step4b_install_boot_b.cmd (backs up slot_b + writes boot_b)"
