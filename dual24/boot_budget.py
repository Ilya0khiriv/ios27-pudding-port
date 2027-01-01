#!/usr/bin/env python3
"""Offline pudding IOSHBOOT preflight. Never opens a device or changes the input."""
import argparse
import hashlib
from pathlib import Path
import struct
import zlib

BASE = 0x800000
LIMIT = 607
SOURCE = "9197b200864a50eaebdac7d09c3e17ff111276ba261c398dae672e1a08b5b552"
KERNEL = "a89b6e120e945343333e4c1ce1be811931c5f68fe32ba425d46a6213f8535225"
HEADER = struct.Struct("<8sIIQQQQQQ64sQ")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def fnv(data):
    h = 0xcbf29ce484222325
    for byte in data:
        h = ((h ^ byte) * 0x100000001b3) & 0xffffffffffffffff
    return h


def entry(name, data):
    return struct.pack("<16sII", name, len(data), 0) + data + bytes(-len(data) % 16)


def entries(data):
    require(data[:8] == struct.pack("<4sI", b"XNUP", len(data)-8), "XNUP length")
    pos = 8
    items = {}
    while pos + 24 <= len(data):
        name, size, reserved = struct.unpack_from("<16sII", data, pos)
        pos += 24
        name = name.rstrip(b"\0")
        require(not reserved and name not in items, "bad XNUP entry")
        if not name:
            require(not size and pos == len(data), "XNUP terminator")
            return items
        require(pos + size <= len(data), "XNUP overrun")
        items[name] = data[pos:pos+size]
        pos += size + (-size % 16)
    raise ValueError("missing XNUP terminator")


def inspect(image):
    require(len(image) == 100663296 and image[:8] == b"ANDROID!", "expected pudding boot_b")
    require(struct.unpack_from("<I", image, 40)[0] == 4, "boot v4")
    ks = struct.unpack_from("<I", image, 8)[0]
    raw = zlib.decompress(image[4096:4096+ks], 31)
    menu = entries(raw[176+0x300000:])
    require(menu[b"autoboot"] == b"boot_b\0", "unexpected autoboot")
    h = list(HEADER.unpack_from(image, BASE))
    require(h[:3] == [b"IOSHBOOT", 1, HEADER.size], "bundle header")
    require(fnv(image[BASE:BASE+128]) == h[-1], "header FNV")
    ro, rs, rf, po, ps, pf = h[3:9]
    require(ro >= 4096 and ro%4096 == po%4096 == 0 and ro+rs <= po and
            0 < ps <= 64*1024**2 and BASE+po+ps <= len(image)-4096, "bundle bounds")
    resident = image[BASE+ro:BASE+ro+rs]
    payload = image[BASE+po:BASE+po+ps]
    require(fnv(resident) == rf and fnv(payload) == pf, "resident or payload FNV")
    run = entries(payload)
    require(list(run) == [b"kernel", b"ramdisk", b"cmdline"], "unexpected payload entries")
    cmd = run[b"cmdline"]
    require(cmd.endswith(b"\0") and cmd.count(b"\0") == 1, "cmdline termination")
    print("image", digest(image), "loader", digest(menu[b"loader.efi"]))
    print("kernel", digest(run[b"kernel"]), "ramdisk", digest(run[b"ramdisk"]), "resident", digest(resident))
    return h, run


def budget(cmd, prefix):
    total = len(cmd)-1 + prefix
    print(f"payload {len(cmd)-1} + assumed loader prefix {prefix} = {total}/{LIMIT} bytes, spare {LIMIT-total}")
    return total <= LIMIT


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--prefix", type=int, default=82, help="loader-added bytes, default from prior pudding logs")
    parser.add_argument("--variant", choices=["off", "history", "one"])
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    require(bool(args.variant) == bool(args.out), "specify --variant and --out together")
    require(args.prefix >= 0 and args.image.is_file(), "expected nonnegative prefix and regular input")
    image = args.image.read_bytes()
    h, run = inspect(image)
    cmd = run[b"cmdline"]
    fits = budget(cmd, args.prefix)
    if not args.variant:
        return 0 if fits else 2

    # Only the exact archived failure may be repacked. Preserve the full Android
    # boot region and footer. Only rebuild the trailing IOSHBOOT data bundle.
    require(digest(image) == SOURCE and digest(run[b"kernel"]) == KERNEL, "wrong dual24 input")
    require(cmd.endswith(b" ims=0 ipa_history=1\0"), "unexpected tail")
    if args.variant == "off":
        new = cmd[:-len(b" ipa_history=1\0")] + b"\0"
    else:
        new = cmd.replace(b" wallpaper_raster=0 ", b" ")
        if args.variant == "one":
            new = new[:-1] + b" wda_dl_one=1\0"
    require(budget(new, args.prefix), "candidate too long")
    start = BASE + h[6]
    old = image[start:start+h[7]]
    tail = entry(b"cmdline", cmd) + bytes(24)
    require(old.endswith(tail), "unexpected final entry")
    body = old[8:-len(tail)] + entry(b"cmdline", new) + bytes(24)
    payload = struct.pack("<4sI", b"XNUP", len(body)) + body
    require(len(payload) <= len(old), "payload grew")
    h[7:9] = len(payload), fnv(payload)
    h[-1] = fnv(HEADER.pack(*h)[:128])
    result = bytearray(image)
    HEADER.pack_into(result, BASE, *h)
    result[start:start+len(old)] = payload.ljust(len(old), b"\0")
    _, check = inspect(result)
    require(check == {**run, b"cmdline": new}, "unexpected payload change")
    require(image[:BASE] == result[:BASE] and image[BASE+136:start] == result[BASE+136:start]
            and image[start+len(old):] == result[start+len(old):], "change outside bundle")
    with args.out.open("xb") as file:
        file.write(result)
    print("Wrote unbooted diagnostic candidate", args.out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
