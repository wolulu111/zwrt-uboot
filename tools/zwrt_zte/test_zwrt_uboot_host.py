#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""Host regression tests for ZWRT ZX27913x U-Boot 2026.10 (3 MiB & 2 MiB profiles)."""

import os
import struct
import sys
import zlib

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import stitch_zte_mtd1 as st


def make_env(kv: list, size: int = 0x20000) -> bytes:
    body = b"\x00".join(f"{k}={v}".encode("latin1") for k, v in kv) + b"\x00\x00"
    payload = body + b"\x00" * (size - 4 - len(body))
    crc = zlib.crc32(payload) & 0xffffffff
    return struct.pack("<I", crc) + payload


def make_dummy_uimg(payload_len: int = 1024) -> bytes:
    body = bytearray(payload_len)
    struct.pack_into("<I", body, 0, 0x14000001)  # ARM64 branch
    body[64:80] = b"ZWRTIP0\x00" + bytes([192, 168, 1, 1, 0, 0, 0, 0])
    dcrc = zlib.crc32(body) & 0xffffffff
    hdr = bytearray(struct.pack(
        ">7I4B32s",
        0x27051956, 0, 0, len(body), 0x81000000, 0x81000000, dcrc,
        17, 22, 1, 0, b"zwrt-test".ljust(32, b"\x00"),
    ))
    hcrc = zlib.crc32(hdr) & 0xffffffff
    struct.pack_into(">I", hdr, 4, hcrc)
    return bytes(hdr) + bytes(body)


def make_stock_mtd1(size: int, magic: bytes, with_k1024: bool = False, with_bootzpon: bool = False) -> bytes:
    buf = bytearray(b"\xff" * size)
    if size == 0x300000:
        buf[0x10:0x14] = magic
        struct.pack_into("<I", buf, 0x14, 0x12000)
        buf[0x20010:0x20014] = magic
        struct.pack_into("<I", buf, 0x20014, 0xe0000)
        buf[0x20200:0x20210] = b"STAGE2_BODY_DATA"
        if with_k1024:
            buf[0x1000:0x1000 + len(st.S1_K1024_INSNS)] = st.S1_K1024_INSNS
        if with_bootzpon:
            buf[0x50000:0x50009] = b"bootzpon\x00"
        env_off = 0x280000
    else:
        struct.pack_into("<I", buf, 0x800, 0x14000010)
        buf[0x20000:0xc8000] = b"\x55" * 0xa8000
        env_off = 0x180000
    buf[env_off:env_off + 0x20000] = make_env([
        ("baudrate", "115200"),
        ("bootdelay", "2"),
        ("bootcmd", "run nandboot;zxboot"),
    ])
    return bytes(buf)


def run_tests(uimg_paths: list):
    uimg = make_dummy_uimg()

    # 1. 3 MiB ZX279133 virgin stitch + go 81000000 wps + idempotent re-stitch
    stock3 = make_stock_mtd1(0x300000, b"133s", with_k1024=True, with_bootzpon=True)
    out3, meta3, sa3 = st.stitch_mtd1(stock3, uimg, "192.168.113.1")
    assert meta3["profile"]["name"] == "3m"
    assert meta3["s1_k1024_partial_verify"] is True
    assert meta3["has_bootzpon"] is True
    assert sa3["ip_str"] == "192.168.113.1"
    assert b"ub_go=dcache flush; icache flush; go 81000000 wps\x00" in out3[0x280000:0x2a0000]
    meta3_re = st.inspect_factory_mtd1(out3)
    assert meta3_re["slot_region_state"] == "existing-chainload-slots"

    # 2. 2 MiB plaintext boot dump stitch (0x100000/0x140000 slots, 0x180000 env, 0x1a0000..0x200000 tail intact)
    stock2 = make_stock_mtd1(0x200000, b"raw2")
    out2, meta2, sa2 = st.stitch_mtd1(stock2, uimg, "192.168.1.1")
    assert meta2["profile"]["name"] == "2m"
    assert meta2["env_off"] == 0x180000
    assert out2[:0x100000] == stock2[:0x100000]
    assert out2[0x1a0000:] == stock2[0x1a0000:]
    assert b"ub_ra=nand read 89200000 100000 40000\x00" in out2[0x180000:0x1a0000]
    assert b"ub_rb=nand read 89200000 140000 40000\x00" in out2[0x180000:0x1a0000]
    meta2_re = st.inspect_factory_mtd1(out2)
    assert meta2_re["slot_region_state"] == "existing-chainload-slots"

    # 3. Fail-closed foreign-data protection in slot & guard band
    bad_guard = bytearray(out3)
    bad_guard[0x200100] = 0xaa
    try:
        st.inspect_factory_mtd1(bytes(bad_guard))
        raise AssertionError("expected guard-band foreign-data refusal")
    except ValueError:
        pass

    bad_s2 = bytearray(stock2)
    bad_s2[0x100000] = 0xde
    try:
        st.inspect_factory_mtd1(bytes(bad_s2))
        raise AssertionError("expected slot-region foreign-data refusal")
    except ValueError:
        pass

    # 3b. Synthetic 2 MiB + 512 KiB Env (SG350H layout: Slot A 0x0e0000, Slot B 0x120000, CfgPool 0x160000, Env 0x180000..0x200000)
    stock2_512 = bytearray(b"\xff" * 0x200000)
    stock2_512[0x10:0x14] = b"133s"
    struct.pack_into("<I", stock2_512, 0x14, 0xa000)
    struct.pack_into("<I", stock2_512, 0x20000, 0x1400000a)
    stock2_512[0x30000:0x30010] = b"bootm\x00zxboot\x00\x00\x00\x00"
    env512 = st.build_env_blob([("baudrate", "115200"), ("bootcmd", "zxboot")], 0x80000, chain_vars={})
    stock2_512[0x180000:0x200000] = env512
    out2_512, meta2_512, _ = st.stitch_mtd1(bytes(stock2_512), uimg, "192.168.1.1")
    assert meta2_512["profile"]["name"] == "2m-512k"
    assert meta2_512["env_off"] == 0x180000 and meta2_512["env_size"] == 0x80000
    assert not meta2_512["has_go_cmd"]
    meta2_512_re = st.inspect_factory_mtd1(out2_512)
    assert meta2_512_re["profile"]["name"] == "2m-512k"  # slot B payload @0x140000 must not be mistaken for a tail slot
    kv2_512 = dict(meta2_512_re["env_kv"])
    assert kv2_512["ub_ra"] == "nand read 89200000 e0000 40000"
    assert kv2_512["ub_rb"] == "nand read 89200000 120000 40000"
    assert kv2_512["ub_go"] == "dcache flush; icache flush; bootm go wps"
    assert all(b == 0xff for b in out2_512[0x160000:0x180000])
    # Idempotent re-stitch preserving valid G76P cfg pool @ 0x160000
    with_cfg = bytearray(out2_512)
    with_cfg[0x160000:0x160004] = b"G76P"
    out2_512_re, _, _ = st.stitch_mtd1(bytes(with_cfg), uimg, "192.168.1.1")
    assert out2_512_re[0x160000:0x160004] == b"G76P"

    # 3c. Synthetic 2 MiB tail-slot layout (HX5-9saLite: raw2 Stage-2 ends 0x126660 > 0x0e0000)
    stock2_tail = bytearray(b"\xff" * 0x200000)
    stock2_tail[0x10:0x14] = b"133s"
    struct.pack_into("<I", stock2_tail, 0x14, 0xa000)
    stock2_tail[0x20000:0x126660] = b"\x55" * (0x126660 - 0x20000)
    stock2_tail[0x30000:0x30006] = b"bootm\x00"
    stock2_tail[0x180000:0x200000] = st.build_env_blob(
        [("baudrate", "115200"), ("bootcmd", "zxboot"), ("bootdelay", "1")], 0x80000, chain_vars={})
    meta_tail = st.inspect_factory_mtd1(bytes(stock2_tail))
    assert meta_tail["profile"]["name"] == "2m-tail"
    assert meta_tail["s2_magic"] == "raw2" and meta_tail["s2_end"] == 0x126660
    assert meta_tail["last_factory_used"] == 0x126660
    assert meta_tail["env_off"] == 0x180000 and meta_tail["env_size"] == 0x80000
    assert not meta_tail["has_go_cmd"]
    out_tail, meta_tail2, _ = st.stitch_mtd1(bytes(stock2_tail), uimg, "192.168.1.1")
    assert meta_tail2["profile"]["name"] == "2m-tail"
    assert out_tail[:0x140000] == bytes(stock2_tail[:0x140000])
    mt_re = st.inspect_factory_mtd1(out_tail)
    assert mt_re["profile"]["name"] == "2m-tail" and mt_re["slot_region_state"] == "existing-chainload-slots"
    kv_tail = dict(mt_re["env_kv"])
    assert kv_tail["ub_ra"] == "nand read 89200000 140000 40000"
    assert kv_tail["ub_rb"] == "nand read 89200000 140000 40000"
    assert kv_tail["ub_boot"] == "run ub_a"
    assert kv_tail["ub_go"] == "dcache flush; icache flush; bootm go wps"
    assert st.verify_slot_uimage(out_tail[0x140000:0x180000])["ip_str"] == "192.168.1.1"
    # Idempotent re-stitch
    out_tail2, _, _ = st.stitch_mtd1(out_tail, uimg, "192.168.1.1")
    assert out_tail2 == out_tail
    # Non-uImage garbage in the tail window must fail closed
    bad_tail = bytearray(stock2_tail)
    bad_tail[0x140000:0x140004] = b"JUNK"
    try:
        st.inspect_factory_mtd1(bytes(bad_tail))
        raise AssertionError("expected tail-slot garbage refusal")
    except ValueError:
        pass

    # 4. Validate real built .uimg artifacts if provided on argv
    for p in uimg_paths:
        raw = open(p, "rb").read()
        assert len(raw) <= 262144, f"{p} exceeds 256 KiB ({len(raw)} B)"
        if "sg350h" in os.path.basename(p):
            stitched, meta_s, info = st.stitch_mtd1(bytes(stock2_512), raw, "192.168.1.1")
            assert len(stitched) == 0x200000 and meta_s["profile"]["name"] == "2m-512k"
        else:
            stitched, _, info = st.stitch_mtd1(stock3, raw, "192.168.1.1")
            assert len(stitched) == 0x300000
        print(f"  [PASS] real uImage {os.path.basename(p)}: {info['uimg_len']} B (headroom {262144 - info['uimg_len']} B)")

    # 5. End-to-end simulation of the C single-binary installer (3m, 2m-512k, G76P guard, uninstall, rollback, foreign-data refusal)
    import subprocess
    import tempfile

    sg_uimg = next((p for p in uimg_paths if os.path.basename(p) == "u-boot-zwrt-sg350h.uimg"), None)
    g2_uimg = next((p for p in uimg_paths if os.path.basename(p) == "u-boot-zwrt-g7615v2.uimg"), None)
    g1_uimg = next((p for p in uimg_paths if os.path.basename(p) == "u-boot-zwrt-g7615.uimg"), None)
    builder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "build_installer.sh")

    if sg_uimg and os.path.isfile(builder):
        with tempfile.TemporaryDirectory(prefix="zwrt_inst_test_") as td:
            inst_sg = os.path.join(td, "inst-sg350h")
            subprocess.run([builder, "--host", sg_uimg, inst_sg], check=True, stdout=subprocess.DEVNULL)

            # 5a. 2m-512k install -> reflash w/ IP + G76P pool -> uninstall -> rollback
            f_orig = os.path.join(td, "orig_2m512.bin")
            f_out1 = os.path.join(td, "out1.bin")
            f_out2 = os.path.join(td, "out2.bin")
            f_un   = os.path.join(td, "un.bin")
            f_rb   = os.path.join(td, "rb.bin")
            open(f_orig, "wb").write(stock2_512)

            subprocess.run([inst_sg, "--sim-file", f_orig, "--check"], check=True, stdout=subprocess.DEVNULL)
            subprocess.run([inst_sg, "--sim-file", f_orig, "--flash", "--sim-out", f_out1], check=True, stdout=subprocess.DEVNULL)
            d1 = open(f_out1, "rb").read()
            m1 = st.inspect_factory_mtd1(d1)
            kv1 = dict(m1["env_kv"])
            assert m1["profile"]["name"] == "2m-512k"
            assert kv1["ub_go"] == "dcache flush; icache flush; bootm go wps"
            assert kv1["bootcmd"] == "run ub_boot;zxboot"
            assert kv1["ub_orig_bootcmd"] == "zxboot"
            assert d1[:0x0e0000] == bytes(stock2_512[:0x0e0000])

            # Inject G76P cfg pool @ 0x160000 and verify preservation + IP override
            d1_cfg = bytearray(d1)
            d1_cfg[0x160000:0x160004] = b"G76P"
            open(f_out1, "wb").write(d1_cfg)
            subprocess.run([inst_sg, "--sim-file", f_out1, "--flash", "--ip", "192.168.77.1", "--sim-out", f_out2], check=True, stdout=subprocess.DEVNULL)
            d2 = open(f_out2, "rb").read()
            assert d2[0x160000:0x160004] == b"G76P"
            assert st.verify_slot_uimage(d2[0x0e0000:0x120000])["ip_str"] == "192.168.77.1"

            # Uninstall restores original bootcmd and clears slots to 0xFF while preserving G76P
            subprocess.run([inst_sg, "--sim-file", f_out2, "--uninstall", "--sim-out", f_un], check=True, stdout=subprocess.DEVNULL)
            du = open(f_un, "rb").read()
            mu = st.inspect_factory_mtd1(du)
            assert dict(mu["env_kv"])["bootcmd"] == "zxboot"
            assert all(b == 0xff for b in du[0x0e0000:0x160000])
            assert du[0x160000:0x160004] == b"G76P"

            # Rollback restores exact original slots & env
            subprocess.run([inst_sg, "--sim-file", f_out2, "--rollback", f_orig, "--sim-out", f_rb], check=True, stdout=subprocess.DEVNULL)
            dr = open(f_rb, "rb").read()
            assert dr[:0x160000] == bytes(stock2_512[:0x160000])
            assert dr[0x180000:] == bytes(stock2_512[0x180000:])
            assert dr[0x160000:0x160004] == b"G76P"  # cfg pool untouched by rollback

            # Negative: foreign data in Slot A must fail closed
            f_bad = os.path.join(td, "bad.bin")
            bad = bytearray(stock2_512)
            bad[0x0e0000:0x0e0004] = b"JUNK"
            open(f_bad, "wb").write(bad)
            r_bad = subprocess.run([inst_sg, "--sim-file", f_bad, "--check"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            assert r_bad.returncode != 0, "installer failed to reject foreign data in Slot A"

            # 5b. 3m layout (G7615V2) + Cross-SoC refusal (G7615 132 on 133s)
            if g2_uimg:
                inst_g2 = os.path.join(td, "inst-g7615v2")
                subprocess.run([builder, "--host", g2_uimg, inst_g2], check=True, stdout=subprocess.DEVNULL)
                f_3m = os.path.join(td, "orig_3m.bin")
                f_3m_out = os.path.join(td, "out_3m.bin")
                open(f_3m, "wb").write(stock3)
                # stock3 intentionally contains 'bootzpon': must fail closed without --force-bootzpon
                r_bz = subprocess.run([inst_g2, "--sim-file", f_3m, "--flash", "--sim-out", f_3m_out], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                assert r_bz.returncode != 0, "installer failed to guard bootzpon"
                subprocess.run([inst_g2, "--sim-file", f_3m, "--flash", "--force-bootzpon", "--sim-out", f_3m_out], check=True, stdout=subprocess.DEVNULL)
                m3 = st.inspect_factory_mtd1(open(f_3m_out, "rb").read())
                assert m3["profile"]["name"] == "3m"
                assert dict(m3["env_kv"])["ub_ra"] == "nand read 89200000 1c0000 40000"
            if g1_uimg:
                inst_g1 = os.path.join(td, "inst-g7615")
                subprocess.run([builder, "--host", g1_uimg, inst_g1], check=True, stdout=subprocess.DEVNULL)
                r_soc = subprocess.run([inst_g1, "--sim-file", f_orig, "--check"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                assert r_soc.returncode != 0, "installer failed to reject 132 payload on 133s dump"
            print("  [PASS] C single-binary installer host E2E tests (2m-512k/3m/G76P/uninstall/rollback/guards)")

    # 5c. C installer HX5-9saLite tail-slot E2E (check / flash / re-flash / uninstall / rollback / guard)
    hx5_uimg = next((p for p in uimg_paths if "hx5_9salite" in os.path.basename(p)), None)
    if hx5_uimg and os.path.isfile(builder):
        with tempfile.TemporaryDirectory(prefix="zwrt_inst_hx5_") as td:
            inst_hx5 = os.path.join(td, "inst-hx5_9salite")
            subprocess.run([builder, "--host", "--board", "hx5_9salite", hx5_uimg, inst_hx5],
                           check=True, stdout=subprocess.DEVNULL)
            f_orig = os.path.join(td, "stock_tail.bin")
            f_out = os.path.join(td, "out_tail.bin")
            f_out2 = os.path.join(td, "out_tail2.bin")
            f_un = os.path.join(td, "un_tail.bin")
            f_rb = os.path.join(td, "rb_tail.bin")
            open(f_orig, "wb").write(bytes(stock2_tail))
            subprocess.run([inst_hx5, "--sim-file", f_orig, "--check"], check=True, stdout=subprocess.DEVNULL)
            subprocess.run([inst_hx5, "--sim-file", f_orig, "--flash", "--sim-out", f_out],
                           check=True, stdout=subprocess.DEVNULL)
            dt = open(f_out, "rb").read()
            assert dt[:0x140000] == bytes(stock2_tail[:0x140000])
            assert dt[0x140000:0x180000] != b"\xff" * 0x40000
            mt = st.inspect_factory_mtd1(dt)
            assert mt["profile"]["name"] == "2m-tail"
            kv = dict(mt["env_kv"])
            assert kv["ub_ra"] == "nand read 89200000 140000 40000"
            assert kv["ub_boot"] == "run ub_a" and kv["bootcmd"] == "run ub_boot;zxboot"
            # Re-flash with IP override: tail slot carries new IP, chainload env stays stable
            subprocess.run([inst_hx5, "--sim-file", f_out, "--flash", "--ip", "192.168.77.1",
                            "--sim-out", f_out2], check=True, stdout=subprocess.DEVNULL)
            d2 = open(f_out2, "rb").read()
            assert st.verify_slot_uimage(d2[0x140000:0x180000])["ip_str"] == "192.168.77.1"
            # Uninstall clears the tail slot and restores stock bootcmd, factory prefix intact
            subprocess.run([inst_hx5, "--sim-file", f_out2, "--uninstall", "--sim-out", f_un],
                           check=True, stdout=subprocess.DEVNULL)
            du = open(f_un, "rb").read()
            assert du[:0x140000] == bytes(stock2_tail[:0x140000])
            assert all(b == 0xff for b in du[0x140000:0x180000])
            assert dict(st.inspect_factory_mtd1(du)["env_kv"])["bootcmd"] == "zxboot"
            # Rollback restores the exact original stock image
            subprocess.run([inst_hx5, "--sim-file", f_out, "--rollback", f_orig, "--sim-out", f_rb],
                           check=True, stdout=subprocess.DEVNULL)
            assert open(f_rb, "rb").read() == bytes(stock2_tail)
            # Non-uImage garbage in tail window must fail closed
            bad = bytearray(stock2_tail)
            bad[0x140000:0x140004] = b"JUNK"
            f_bad = os.path.join(td, "bad_tail.bin")
            open(f_bad, "wb").write(bad)
            r_bad = subprocess.run([inst_hx5, "--sim-file", f_bad, "--check"],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            assert r_bad.returncode != 0, "installer failed to reject non-uImage garbage in tail slot"
            # Forged uImage header with uint32_t dsize wraparound (64 + 0xffffffe0) must also fail closed
            ovf = bytearray(stock2_tail)
            struct.pack_into(">7I", ovf, 0x140000, 0x27051956, 0, 0, 0xffffffe0, 0x81000000, 0x81000000, 0)
            f_ovf = os.path.join(td, "ovf_tail.bin")
            open(f_ovf, "wb").write(ovf)
            r_ovf = subprocess.run([inst_hx5, "--sim-file", f_ovf, "--check"],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            assert r_ovf.returncode != 0, "installer failed to reject u32-overflow uImage dsize in tail slot"
            print("  [PASS] C installer HX5-9saLite tail-slot E2E tests (check/flash/uninstall/rollback/guard)")

            # 5d. C installer PROBE-RO notice & action-gating E2E
            f_probe_uimg = os.path.join(td, "g7615-zx279132-probe-ro.uimg")
            open(f_probe_uimg, "wb").write(uimg)
            inst_probe = os.path.join(td, "inst-g7615-probe")
            subprocess.run([builder, "--host", "--board", "g7615_probe", "--soc", "zx279132",
                            f_probe_uimg, inst_probe], check=True, stdout=subprocess.DEVNULL)
            f_p3 = os.path.join(td, "probe_3m.bin")
            f_p3_out = os.path.join(td, "probe_3m_out.bin")
            f_p3_un = os.path.join(td, "probe_3m_un.bin")
            stock3_clean = make_stock_mtd1(0x300000, b"132s", with_k1024=True, with_bootzpon=False)
            open(f_p3, "wb").write(stock3_clean)
            r_pchk = subprocess.run([inst_probe, "--sim-file", f_p3, "--check"],
                                    check=True, capture_output=True, text=True)
            assert "PROBE-RO read-only diagnostic image" in r_pchk.stdout, "missing PROBE-RO banner on --check"
            assert "only run" in r_pchk.stdout.lower(), "missing PROBE-RO warning on --check readiness line"
            r_pfl = subprocess.run([inst_probe, "--sim-file", f_p3, "--flash", "--sim-out", f_p3_out],
                                   check=True, capture_output=True, text=True)
            assert "PROBE-RO read-only diagnostic image" in r_pfl.stdout, "missing PROBE-RO banner on --flash"
            r_pun = subprocess.run([inst_probe, "--sim-file", f_p3_out, "--uninstall", "--sim-out", f_p3_un],
                                   check=True, capture_output=True, text=True)
            assert "PROBE-RO read-only diagnostic image" not in r_pun.stdout, "PROBE-RO flash notice leaked into --uninstall"
            print("  [PASS] C installer PROBE-RO banner & action-gating E2E tests")

            # 5e. C installer SR1010 1 MiB mtd0 (1m-sr1010) E2E tests
            f_sr_uimg = os.path.join(td, "sr1010.uimg")
            open(f_sr_uimg, "wb").write(uimg)
            inst_sr = os.path.join(td, "inst-sr1010")
            subprocess.run([builder, "--host", "--board", "sr1010", "--soc", "zx279133",
                            "--compat", "zte,sr1010", f_sr_uimg, inst_sr],
                           check=True, stdout=subprocess.DEVNULL)
            stock1_sr = bytearray(b"\xff" * 0x100000)
            stock1_sr[0x00:0x04] = bytes.fromhex("fe0100ea")
            stock1_sr[0x10:0x14] = b"132s"
            struct.pack_into("<I", stock1_sr, 0x14, 0x0000a000)
            stock1_sr[0x9000:0x40000] = b"\x00" * (0x40000 - 0x9000)
            sr_bc = "setenv bootargs console=ttyAMA0,115200n8 root=/dev/mtdblock7 ro rootfstype=squashfs  mem=$(memsize);"
            sr_env_body = f"bootcmd={sr_bc}\x00bootdelay=2\x00memsize=512M\x00\x00".encode().ljust(0x20000 - 4, b"\x00")
            struct.pack_into("<I", stock1_sr, 0x80000, zlib.crc32(sr_env_body) & 0xffffffff)
            stock1_sr[0x80004:0xa0000] = sr_env_body
            f_sr_in = os.path.join(td, "sr1010_mtd0.bin")
            f_sr_out1 = os.path.join(td, "sr1010_out1.bin")
            f_sr_out2 = os.path.join(td, "sr1010_out2.bin")
            f_sr_un = os.path.join(td, "sr1010_un.bin")
            open(f_sr_in, "wb").write(stock1_sr)
            r_sr_chk = subprocess.run([inst_sr, "--sim-file", f_sr_in, "--check"],
                                      check=True, capture_output=True, text=True)
            assert "1m-sr1010" in r_sr_chk.stdout
            subprocess.run([inst_sr, "--sim-file", f_sr_in, "--flash", "--sim-out", f_sr_out1],
                           check=True, stdout=subprocess.DEVNULL)
            sr_d1 = open(f_sr_out1, "rb").read()
            assert sr_d1[:0x40000] == bytes(stock1_sr[:0x40000])
            assert sr_d1[0x40000:0x40000 + len(uimg)] == uimg
            assert all(b == 0xff for b in sr_d1[0xa0000:])
            sr_kvs = dict(item.decode().split("=", 1) for item in sr_d1[0x80004:0xa0000].split(b"\x00") if item and b"=" in item)
            assert sr_kvs["bootcmd"] == sr_bc + " run ub_boot; setenv bootargs ${bootargs} ;"
            assert sr_kvs["ub_boot"] == "run ub_a" and "bootm go wps" in sr_kvs["ub_go"]
            subprocess.run([inst_sr, "--sim-file", f_sr_out1, "--flash", "--sim-out", f_sr_out2],
                           check=True, stdout=subprocess.DEVNULL)
            assert open(f_sr_out2, "rb").read() == sr_d1, "SR1010 re-flash not idempotent"
            subprocess.run([inst_sr, "--sim-file", f_sr_out1, "--uninstall", "--sim-out", f_sr_un],
                           check=True, stdout=subprocess.DEVNULL)
            sr_du = open(f_sr_un, "rb").read()
            assert all(b == 0xff for b in sr_du[0x40000:0x80000])
            sr_ukvs = dict(item.decode().split("=", 1) for item in sr_du[0x80004:0xa0000].split(b"\x00") if item and b"=" in item)
            assert sr_ukvs["bootcmd"] == sr_bc and "ub_boot" not in sr_ukvs
            print("  [PASS] C installer SR1010 1 MiB (1m-sr1010) E2E tests (check/flash/idempotent/uninstall)")

    # 6. WebUI LZMA1 source-to-header sync & FE->BE route contract check
    gen_web = os.path.join(os.path.dirname(__file__), "gen_web_ui.py")
    subprocess.run([sys.executable, gen_web, "--check"], check=True, stdout=subprocess.DEVNULL)
    repo_root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
    html_txt = open(os.path.join(repo_root, "tools/zwrt_zte/web_ui.html"), encoding="utf-8").read()
    httpd_txt = open(os.path.join(repo_root, "board/zte/zx27913x/httpd_recovery.c"), encoding="utf-8").read()
    import re as _re
    be_r = set(_re.findall(r'route_is\(is_(?:get|post),\s*path,\s*"([^"]+)"\)', httpd_txt)) | {"/", "/index.html", "/upload"}
    fe_r = set(_re.findall(r'(?:api\(|href=|open\([^,]+,)[\'"`](/[a-z0-9_/-]+)', html_txt))
    assert not (fe_r - be_r), f"WebUI calls missing backend routes: {sorted(fe_r - be_r)}"
    assert "confirm_sha8=" not in html_txt, "WebUI must use confirm=<sha8>, not confirm_sha8="
    assert "zwrt-dts" not in html_txt, "WebUI must use valid zwpt_apply_preset name (default)"
    assert "policy==='RW'" not in html_txt, "WebUI must match /flash policy === 'WRITABLE'"
    assert "confirm=ERASE" in html_txt and "confirm=UBI" in html_txt and "'FORMAT'" in html_txt
    print(f"  [PASS] WebUI LZMA1 sync & FE->BE route/param contract ({len(fe_r)} routes)")

    # 7. NAND controller Kconfig gating isolation (strictly scoped to fxm6000/dcmg150 prod & sr1010)
    cfg_dir = os.path.join(repo_root, "configs")
    defconfigs = sorted(f for f in os.listdir(cfg_dir) if f.startswith("zte_") and f.endswith("_defconfig"))
    spifc_off = []
    denali_off = []
    for df in defconfigs:
        txt = open(os.path.join(cfg_dir, df), encoding="utf-8").read()
        if "# CONFIG_ZTE_ZX27913X_SPIFC_NAND is not set" in txt:
            spifc_off.append(df)
        if "# CONFIG_ZTE_ZX27913X_DENALI_NAND is not set" in txt:
            denali_off.append(df)
    assert spifc_off == ["zte_dcmg150_defconfig", "zte_fxm6000_defconfig"], (
        f"Unexpected SPIFC_NAND=n defconfigs: {spifc_off}"
    )
    assert denali_off == ["zte_sr1010_defconfig"], (
        f"Unexpected DENALI_NAND=n defconfigs: {denali_off}"
    )
    kcfg_txt = open(os.path.join(repo_root, "board/zte/zx27913x/Kconfig"), encoding="utf-8").read()
    gen_txt = open(os.path.join(repo_root, "tools/zwrt_zte/zwrt_dts_to_uboot.py"), encoding="utf-8").read()
    spifc_rule = "default y if (!ZWRT_BOARD_FXM6000 && !ZWRT_BOARD_DCMG150) || ZWRT_PROBE_EDITION"
    assert spifc_rule in kcfg_txt and spifc_rule in gen_txt, "Kconfig/generator SPIFC default mismatch"
    print(f"  [PASS] NAND Kconfig gating matrix ({len(defconfigs)} defconfigs: SPIFC=n only fxm6000/dcmg150 prod, DENALI=n only sr1010)")

    print("ALL ZWRT U-BOOT HOST REGRESSION TESTS PASSED!")


if __name__ == "__main__":
    run_tests(sys.argv[1:])
