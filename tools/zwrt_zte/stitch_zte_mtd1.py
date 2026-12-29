#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""
Dynamic-Verifying 3 MiB mtd1 Dual-Slot Chainload Stitcher & Pre-Flash Auditor
for ZWRT ZTE ZX279133 (11 models) & ZX279132 (G7615 V1) Boards.

Anti-Brick Fail-Closed Guarantees:
  1. Dynamically parses Stage-1 (@ 0x000010) and Stage-2 (@ 0x020010 / 0x040010)
     '133s' / '132s' headers and verifies `stage2_end <= 0x1c0000` (SLOT_A_OFF).
  2. Auto-discovers and verifies the exact Little-Endian CRC32 Stage-2 U-Boot
     environment partition (`0x280000` 128 KiB default, or detected 64K/128K/256K).
  3. Verifies `[0x1c0000 .. env_off)` is EITHER pure 0xFF (virgin factory mtd1)
     OR contains ONLY existing 0x27051956 (load=ep=0x81000000) chainload slots at
     0x1c0000 / 0x220000 with clean 0xFF guard bands — refusing immediately if any
     factory code or unknown non-0xFF bytes exist in `[0x1c0000 .. env_off)`.
  4. Supports `--inspect-only` to audit any ZTE factory mtd1 backup before stitching.
"""

import argparse
import hashlib
import struct
import sys
import zlib

MTD1_SIZE   = 0x300000
SLOT_A_OFF  = 0x1c0000
GUARD_1_OFF = 0x200000
SLOT_B_OFF  = 0x220000
GUARD_2_OFF = 0x260000
SLOT_SIZE   = 0x040000

MTD1_PROFILES = {
    0x300000: {
        "name": "3m",
        "slot_a": 0x1c0000,
        "guard1": 0x200000,
        "slot_b": 0x220000,
        "guard2": 0x260000,
        "env_scan_min": 0x260000,
        "cfg_pool_off": 0x2a0000,
        "cfg_pool_size": 0x060000,
    },
    0x200000: {
        "name": "2m",
        "slot_a": 0x100000,
        "guard1": 0x140000,
        "slot_b": 0x140000,
        "guard2": 0x180000,
        "env_scan_min": 0x160000,
        "cfg_pool_off": 0x1a0000,
        "cfg_pool_size": 0x060000,
    },
}

MTD1_PROFILE_2M_512K = {
    "name": "2m-512k",
    "slot_a": 0x0e0000,
    "guard1": 0x120000,
    "slot_b": 0x120000,
    "guard2": 0x160000,
    "env_scan_min": 0x160000,
    "cfg_pool_off": 0x160000,
    "cfg_pool_size": 0x020000,
}

# 2 MiB + 512 KiB Env boards whose factory Stage-2 runs past 0x0e0000 (e.g.
# CMDC HX5-9saLite ends at 0x126660): only the 256 KiB tail window is free, so
# both slots alias 0x140000 and there is no G76P/ZWPT cfg pool.
MTD1_PROFILE_2M_TAIL = {
    "name": "2m-tail",
    "slot_a": 0x140000,
    "guard1": 0x140000,
    "slot_b": 0x140000,
    "guard2": 0x180000,
    "env_scan_min": 0x180000,
    "cfg_pool_off": 0,
    "cfg_pool_size": 0,
}

# Stage-1 K*1024 partial-verify ARM64 instruction signature (from SOBS v1.0 audit)
S1_K1024_INSNS = struct.pack(
    "<6I",
    0x7945ea61, 0x34000061, 0x53165421,
    0x14000002, 0xb940b261, 0xaa1603e0,
)


def make_chainload_vars(profile: dict, use_bootm_go: bool = False) -> dict:
    go_cmd = "bootm go wps" if use_bootm_go else "go 81000000 wps"
    return {
        "ub_ra":   f"nand read 89200000 {profile['slot_a']:x} {SLOT_SIZE:x}",
        "ub_rb":   f"nand read 89200000 {profile['slot_b']:x} {SLOT_SIZE:x}",
        "ub_v":    "bootm start 89200000",
        "ub_l":    "bootm loados",
        "ub_go":   f"dcache flush; icache flush; {go_cmd}",
        "ub_a":    "run ub_ra ub_v ub_l ub_go",
        "ub_b":    "run ub_rb ub_v ub_l ub_go",
        "ub_boot": "run ub_a" if profile["slot_a"] == profile["slot_b"] else "run ub_a; run ub_b",
        "bootcmd": "run ub_boot;run nandboot;zxboot",
    }


UBOOT_CHAINLOAD_VARS = make_chainload_vars(MTD1_PROFILES[0x300000])


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def find_unique_zwrt_ip(buf: bytes, start: int, end: int) -> int:
    hits = []
    for off in range(start, end - 15):
        if (
            buf[off:off + 8] in (b"ZWRTIP0\x00", b"G7615IP\x00")
            and buf[off + 8] == 192
            and buf[off + 9] == 168
            and buf[off + 10] <= 254
            and buf[off + 11] == 1
            and buf[off + 12:off + 16] == b"\x00\x00\x00\x00"
        ):
            hits.append(off)
    if len(hits) != 1:
        raise ValueError(f"Expected exactly 1 ZWRTIP0/G7615IP record, found {len(hits)}")
    return hits[0]


def _is_valid_slot_uimg(chunk: bytes) -> bool:
    if len(chunk) < SLOT_SIZE:
        return False
    mg, _, _, dsz, ld, ep, _ = struct.unpack(">7I", chunk[:28])
    return mg == 0x27051956 and ld == 0x81000000 and ep == 0x81000000 and 0 < dsz <= SLOT_SIZE - 64


def resolve_mtd1_profile(mtd1_len: int, force_size: str = None) -> dict:
    if force_size == "2m":
        target = 0x200000
    elif force_size == "3m":
        target = 0x300000
    elif mtd1_len in MTD1_PROFILES:
        target = mtd1_len
    elif mtd1_len >= 0x2a0000:
        target = 0x300000
    else:
        raise ValueError(f"mtd1 backup size {mtd1_len} B invalid (expected 2 MiB or 3 MiB)")
    if mtd1_len < target - 0x60000 or (mtd1_len & 0x1ffff) != 0:
        raise ValueError(f"mtd1 backup size {mtd1_len} B incompatible with {force_size or hex(target)} profile")
    return MTD1_PROFILES[target]


def inspect_factory_mtd1(mtd1: bytes, force_size: str = None) -> dict:
    prof = resolve_mtd1_profile(len(mtd1), force_size)

    # Auto-detect CRC32-verified Stage-2 U-Boot environment block first so 2 MiB + 512 KiB Env
    # boards (e.g. SG350H) auto-align to [0x0e0000..0x180000) without touching 512 KiB Env.
    env_off, env_sz, env_crc, env_kv = None, None, None, None
    for cand_off in range(prof["env_scan_min"], len(mtd1) - 0x10000 + 1, 0x20000):
        for cand_sz in (0x80000, 0x20000, 0x10000, 0x40000):
            if cand_off + cand_sz > len(mtd1):
                continue
            blob = mtd1[cand_off:cand_off + cand_sz]
            scrc, = struct.unpack("<I", blob[:4])
            ccrc = zlib.crc32(blob[4:]) & 0xffffffff
            if scrc == ccrc and b"=" in blob[4:256]:
                kv = []
                for raw in blob[4:].split(b"\x00"):
                    if not raw or raw[0] == 0xff:
                        break
                    s = raw.decode("latin1")
                    if "=" in s:
                        kv.append(tuple(s.split("=", 1)))
                if any(k in ("bootcmd", "baudrate", "bootdelay") for k, _ in kv):
                    env_off, env_sz, env_crc, env_kv = cand_off, cand_sz, scrc, kv
                    break
        if env_off is not None:
            break

    if prof["name"] == "2m" and env_sz == 0x80000 and env_off == 0x180000:
        prof = MTD1_PROFILE_2M_512K

    slot_a = prof["slot_a"]
    slot_b = prof["slot_b"]

    s1_magic = mtd1[0x10:0x14]
    if s1_magic in (b"133s", b"132s"):
        s1_len, = struct.unpack("<I", mtd1[0x14:0x18])
    elif prof["name"].startswith("2m") and (struct.unpack("<I", mtd1[0x800:0x804])[0] & 0xfc000000) == 0x14000000:
        s1_magic = b"2mBL"
        s1_len = 0x20000
    else:
        raise ValueError(f"Unrecognized Stage-1 magic @ 0x10: {s1_magic!r} (expected b'133s' or b'132s')")

    s2_off = None
    for cand in (0x20000, 0x40000):
        if mtd1[cand + 0x10:cand + 0x14] in (b"133s", b"132s"):
            s2_off = cand
            break
    if s2_off is not None:
        s2_magic = mtd1[s2_off + 0x10:s2_off + 0x14]
        s2_len, = struct.unpack("<I", mtd1[s2_off + 0x14:s2_off + 0x18])
        s2_end = s2_off + 0x200 + s2_len
    elif prof["name"].startswith("2m"):
        s2_off = 0x20000
        s2_magic = b"raw2"
        s2_end = 0x20000
        s2_len = 0
    else:
        raise ValueError("Could not locate Stage-2 '133s'/'132s' header @ 0x20010 or 0x40010!")

    # 2m+512K with factory Stage-2 beyond 2m-512k Slot A -> tail-slot profile
    if prof["name"] == "2m-512k" and env_sz == 0x80000 and env_off == 0x180000:
        tail_a = MTD1_PROFILE_2M_TAIL["slot_a"]
        # Classic 2m-512k slots already populated stay 2m-512k even when a short
        # payload leaves the tail window all-FF.
        classic_slots = (_is_valid_slot_uimg(mtd1[MTD1_PROFILE_2M_512K["slot_a"]:MTD1_PROFILE_2M_512K["slot_a"] + SLOT_SIZE]) or
                         _is_valid_slot_uimg(mtd1[MTD1_PROFILE_2M_512K["slot_b"]:MTD1_PROFILE_2M_512K["slot_b"] + SLOT_SIZE]))
        tail_end = s2_off
        for pos in range(tail_a - 1, s2_off - 1, -1):
            if mtd1[pos] != 0xff:
                tail_end = pos + 1
                break
        tail_chunk = mtd1[tail_a:tail_a + SLOT_SIZE]
        ext = mtd1[MTD1_PROFILE_2M_512K["slot_a"]:tail_end]
        dense = bool(ext) and (sum(1 for b in ext if b != 0xff) * 100 >= len(ext) * 80)
        if (not classic_slots and MTD1_PROFILE_2M_512K["slot_b"] < tail_end <= tail_a and dense and
                (all(b == 0xff for b in tail_chunk) or _is_valid_slot_uimg(tail_chunk))):
            prof = MTD1_PROFILE_2M_TAIL
            slot_a = prof["slot_a"]
            slot_b = prof["slot_b"]

    # Last non-0xFF byte before slot_a
    last_factory_used = s2_off
    for pos in range(slot_a - 1, s2_off, -1):
        if mtd1[pos] != 0xff:
            last_factory_used = pos + 1
            break
    if s2_magic == b"raw2":
        s2_end = last_factory_used
        s2_len = max(0, s2_end - s2_off)

    if s2_end > slot_a or last_factory_used > slot_a:
        raise ValueError(
            f"FAIL-CLOSED: Factory Stage-2/Aux extends to 0x{max(s2_end, last_factory_used):06x} (> 0x{slot_a:06x})!"
        )

    # Audit Stage-1 K*1024 partial-verify capability, Stage-2 bootzpon, and stock `go` command
    s1_k1024 = S1_K1024_INSNS in mtd1[0x800:min(0x20000, len(mtd1))]
    s2_blob = mtd1[s2_off:slot_a]
    has_bootzpon = b"bootzpon\x00" in s2_blob
    s2_plaintext = (b"bootm\x00" in s2_blob) or (b"U-Boot " in s2_blob)
    has_go_cmd = (not s2_plaintext) or (b"start application at address" in s2_blob) or (b"\x00go\x00" in s2_blob)

    guard1 = prof["guard1"]
    guard2 = prof["guard2"]
    min_env = guard2 + (0x20000 if prof["name"] == "3m" else 0)
    if env_off is None or env_off < min_env:
        raise ValueError(
            f"FAIL-CLOSED: No valid CRC32-verified Stage-2 U-Boot environment found at >= 0x{min_env:06x}!"
        )

    # Verify [slot_a .. env_off) is clean 0xFF or prior valid 0x81000000 chainload slots / cfg pool
    slot_region_state = "virgin-0xff"
    if any(b != 0xff for b in mtd1[slot_a:env_off]):
        for g_s, g_e in ((guard1, slot_b), (guard2, env_off)):
            if g_e > g_s and any(b != 0xff for b in mtd1[g_s:g_e]):
                if prof["name"] == "2m-512k" and g_s == prof["cfg_pool_off"] and mtd1[g_s:g_s + 4] in (b"G76P", b"ZWPT"):
                    continue
                raise ValueError(
                    f"FAIL-CLOSED: Non-0xFF factory data detected in guard band [0x{g_s:06x}..0x{g_e:06x})!"
                )
        for s_off in (slot_a, slot_b):
            chunk = mtd1[s_off:s_off + SLOT_SIZE]
            if all(b == 0xff for b in chunk):
                continue
            if not _is_valid_slot_uimg(chunk):
                mg, = struct.unpack(">I", chunk[:4])
                raise ValueError(
                    f"FAIL-CLOSED: Unknown non-0xFF data @ 0x{s_off:06x} (magic=0x{mg:08x}) — refusing to overwrite!"
                )
        slot_region_state = "existing-chainload-slots"

    return {
        "mtd1_size": len(mtd1),
        "profile": prof,
        "s1_magic": s1_magic.decode("latin1"),
        "s1_len": s1_len,
        "s1_k1024_partial_verify": s1_k1024,
        "has_bootzpon": has_bootzpon,
        "has_go_cmd": has_go_cmd,
        "s2_off": s2_off,
        "s2_magic": s2_magic.decode("latin1"),
        "s2_len": s2_len,
        "s2_end": s2_end,
        "last_factory_used": last_factory_used,
        "slot_region_state": slot_region_state,
        "env_off": env_off,
        "env_size": env_sz,
        "env_crc": env_crc,
        "env_kv": env_kv,
    }


def patch_uimage_ip(uimg: bytes, ip_str: str) -> bytes:
    parts = [int(x) for x in ip_str.split(".")]
    if len(parts) != 4 or parts[0] != 192 or parts[1] != 168 or not (0 <= parts[2] <= 254) or parts[3] != 1:
        raise ValueError(f"Invalid LAN IP {ip_str!r}: must be 192.168.<0..254>.1")
    magic, hcrc, ts, dsize, load, ep, dcrc, os_t, arch, img_t, comp = struct.unpack(">7I4B", uimg[:32])
    if magic != 0x27051956 or load != 0x81000000 or ep != 0x81000000:
        raise ValueError("Invalid ARM64 standalone uImage header (want load=ep=0x81000000)")
    if 64 + dsize > len(uimg) or 64 + dsize > SLOT_SIZE:
        raise ValueError(f"uImage size {64 + dsize} exceeds 256 KiB slot")

    buf = bytearray(uimg[:64 + dsize])
    hit_off = find_unique_zwrt_ip(buf, 64, 64 + dsize)
    buf[hit_off + 10] = parts[2]

    new_dcrc = zlib.crc32(buf[64:64 + dsize]) & 0xffffffff
    struct.pack_into(">I", buf, 24, new_dcrc)
    struct.pack_into(">I", buf, 4, 0)
    new_hcrc = zlib.crc32(buf[:64]) & 0xffffffff
    struct.pack_into(">I", buf, 4, new_hcrc)
    return bytes(buf) + b"\xff" * (SLOT_SIZE - len(buf))


def build_env_blob(kv_orig: list, env_size: int, chain_vars: dict = None) -> bytes:
    cv = chain_vars if chain_vars is not None else UBOOT_CHAINLOAD_VARS
    kept = [(k, v) for (k, v) in kv_orig if k not in cv]
    for k, v in cv.items():
        kept.append((k, v))
    body = b"\x00".join(f"{k}={v}".encode("latin1") for k, v in kept) + b"\x00\x00"
    if 4 + len(body) > env_size:
        raise ValueError("Env overflow")
    payload = body + b"\x00" * (env_size - 4 - len(body))
    crc = zlib.crc32(payload) & 0xffffffff
    return struct.pack("<I", crc) + payload


def verify_slot_uimage(slot_256k: bytes) -> dict:
    assert len(slot_256k) == SLOT_SIZE
    magic, hcrc, ts, dsize, load, ep, dcrc, os_t, arch, img_t, comp = struct.unpack(">7I4B", slot_256k[:32])
    assert (magic, load, ep, arch, img_t, comp) == (0x27051956, 0x81000000, 0x81000000, 22, 1, 0)
    uimg_len = 64 + dsize
    assert uimg_len <= SLOT_SIZE
    hdr0 = bytearray(slot_256k[:64])
    hdr0[4:8] = b"\x00\x00\x00\x00"
    assert (zlib.crc32(hdr0) & 0xffffffff) == hcrc
    assert (zlib.crc32(slot_256k[64:uimg_len]) & 0xffffffff) == dcrc
    assert all(b == 0xff for b in slot_256k[uimg_len:])
    first_insn, = struct.unpack("<I", slot_256k[64:68])
    assert (first_insn >> 26) == 0x05
    ip_off = find_unique_zwrt_ip(slot_256k, 64, uimg_len)
    ip_str = ".".join(str(x) for x in slot_256k[ip_off + 8:ip_off + 12])
    name = slot_256k[32:64].split(b"\x00", 1)[0].decode("latin1")
    return {
        "name": name,
        "uimg_len": uimg_len,
        "pad_ff_len": SLOT_SIZE - uimg_len,
        "hcrc": hcrc,
        "dcrc": dcrc,
        "ip_off": ip_off,
        "ip_str": ip_str,
        "first_insn": first_insn,
        "slot_sha256": sha256_hex(slot_256k),
    }


def stitch_mtd1(stock_mtd1: bytes, uimg: bytes, ip_str: str, force_size: str = None, use_bootm_go: bool = False):
    meta = inspect_factory_mtd1(stock_mtd1, force_size=force_size)
    prof = meta["profile"]
    slot_a = prof["slot_a"]
    guard1 = prof["guard1"]
    slot_b = prof["slot_b"]
    guard2 = prof["guard2"]
    env_off = meta["env_off"]
    env_sz  = meta["env_size"]
    tail_off = env_off + env_sz

    slot_blob = patch_uimage_ip(uimg, ip_str)
    effective_bootm_go = use_bootm_go or (prof["name"] in ("2m-512k", "2m-tail") and not meta["has_go_cmd"])
    chain_vars = make_chainload_vars(prof, use_bootm_go=effective_bootm_go)
    new_env   = build_env_blob(meta["env_kv"], env_sz, chain_vars=chain_vars)

    out = bytearray(stock_mtd1)
    for start, end in ((slot_a, guard1), (guard1, slot_b), (slot_b, guard2)):
        if end > start:
            out[start:end] = b"\xff" * (end - start)
    if not (prof["name"] == "2m-512k" and guard2 == prof["cfg_pool_off"] and
            stock_mtd1[guard2:guard2 + 4] in (b"G76P", b"ZWPT")):
        out[guard2:env_off] = b"\xff" * (env_off - guard2)

    out[slot_a:slot_a + SLOT_SIZE] = slot_blob
    out[slot_b:slot_b + SLOT_SIZE] = slot_blob
    out[env_off:tail_off] = new_env

    assert out[:slot_a] == stock_mtd1[:slot_a], "Immutable factory Stage-1/2 prefix modified!"
    assert all(b == 0xff for b in out[guard1:slot_b]), "Guard band 1 dirty!"
    if not (prof["name"] == "2m-512k" and guard2 == prof["cfg_pool_off"] and
            stock_mtd1[guard2:guard2 + 4] in (b"G76P", b"ZWPT")):
        assert all(b == 0xff for b in out[guard2:env_off]), "Guard band 2 dirty!"
    assert out[tail_off:] == stock_mtd1[tail_off:], "Factory tail modified!"

    sa = verify_slot_uimage(bytes(out[slot_a:slot_a + SLOT_SIZE]))
    sb = verify_slot_uimage(bytes(out[slot_b:slot_b + SLOT_SIZE]))
    assert sa == sb
    return bytes(out), meta, sa


def main():
    ap = argparse.ArgumentParser(description="Dynamic-verifying ZTE ZX27913x mtd1 dual-slot stitcher & auditor (2 MiB / 3 MiB)")
    ap.add_argument("--stock", "--stock-mtd1", dest="stock", required=True, help="Factory mtd1 / u-boot.bin backup")
    ap.add_argument("--mtd1-size", choices=("2m", "3m"), default=None, help="Force 2 MiB or 3 MiB mtd1 slot profile (auto by default)")
    ap.add_argument("--ub-go-bootm", action="store_true", help="Use 'bootm go wps' instead of default 'go 81000000 wps'")
    ap.add_argument("--inspect-only", action="store_true", help="Inspect & verify factory mtd1 layout without writing")
    ap.add_argument("--uimg", "--payload", dest="uimg", default=None, help="Target board .uimg (<= 256 KiB)")
    ap.add_argument("--ip", default="192.168.1.1", help="Recovery LAN IP (192.168.<0..254>.1)")
    ap.add_argument("--out", "--out-mtd1", dest="out", default=None, help="Output stitched mtd1 binary")
    ap.add_argument("--out-env", dest="out_env", default=None, help="Optional standalone CRC32-signed env binary")
    args = ap.parse_args()

    stock_bytes = open(args.stock, "rb").read()
    meta = inspect_factory_mtd1(stock_bytes, force_size=args.mtd1_size)
    prof = meta["profile"]
    print(
        f"[mtd1-inspect] PASS: profile={prof['name']} size=0x{meta['mtd1_size']:x} | "
        f"Stage1='{meta['s1_magic']}'(0x{meta['s1_len']:x}, k1024={meta['s1_k1024_partial_verify']}) | "
        f"Stage2@0x{meta['s2_off']:x}='{meta['s2_magic']}'(end=0x{meta['s2_end']:x}, last_used=0x{meta['last_factory_used']:x} <= 0x{prof['slot_a']:x}, bootzpon={meta['has_bootzpon']}) | "
        f"slots={meta['slot_region_state']} | env@0x{meta['env_off']:x}(0x{meta['env_size']:x} B, CRC32=0x{meta['env_crc']:08x}, {len(meta['env_kv'])} vars)"
    )
    if args.inspect_only:
        return

    if not args.uimg or not args.out:
        ap.error("--uimg and --out are required unless --inspect-only is set")

    uimg_bytes = open(args.uimg, "rb").read()
    out_bytes, meta, sa = stitch_mtd1(stock_bytes, uimg_bytes, args.ip, force_size=args.mtd1_size, use_bootm_go=args.ub_go_bootm)
    open(args.out, "wb").write(out_bytes)
    if args.out_env:
        eo, es = meta["env_off"], meta["env_size"]
        open(args.out_env, "wb").write(out_bytes[eo:eo + es])
    print(
        f"[mtd1-stitch]  OK: {sa['name']} ({sa['uimg_len']:,} B, HCRC=0x{sa['hcrc']:08x}, DCRC=0x{sa['dcrc']:08x}, IP={sa['ip_str']}) "
        f"-> {args.out} (SHA256={sha256_hex(out_bytes)})"
    )


if __name__ == "__main__":
    main()
