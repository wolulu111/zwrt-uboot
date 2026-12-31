#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0+
"""
ZWRT Device-Tree -> DENX Mainline U-Boot v2026.10 Multi-Board Auto-Generator
Compiles real ZWRT .dts files via `cpp` + `dtc -I dts -O dtb`, parses the
resulting binary Flattened Device Tree (FDT) directly, and generates:
  1. board/zte/zx27913x/zwrt_board_profiles.h
  2. board/zte/zx27913x/Kconfig
  3. arch/arm/dts/<soc>-zte-<slug>-uboot.dts & arch/arm/dts/Makefile
  4. configs/zte_<slug>_defconfig (production) AND configs/zte_<slug>_probe_defconfig
     (per-board 100% Flash-write-locked PROBE-RO) for EVERY board + 2 generic SoC probes (26 total)
  5. tools/zwrt_zte/zwrt_boards_manifest.json
"""

import argparse
import hashlib
import json
import os
import re
import struct
import subprocess
import sys

LED_ROLE_ENUM = [
    ("ZX_LED_POWER", 0),
    ("ZX_LED_PON",   1),
    ("ZX_LED_LOS",   2),
    ("ZX_LED_NET",   3),
    ("ZX_LED_WLAN",  4),
    ("ZX_LED_WPS",   5),
    ("ZX_LED_USB",   6),
    ("ZX_LED_PHONE", 7),
    ("ZX_LED_FTTR",  8),
    ("ZX_LED_LAN1",  9),
    ("ZX_LED_LAN2",  10),
    ("ZX_LED_LAN3",  11),
    ("ZX_LED_LAN4",  12),
]

USER_PART_LABELS = {"kernel", "ubi", "rootfs", "rootfs_data"}
CONCAT_UBI_LABELS = {"ubiconcat0", "ubiconcat1", "ubiconcat2", "ubi-part0", "ubi-part1"}

BOARD_ORDER = [
    # Hardware-verified & primary ZTE 3m ZX279133 boards
    "g7615av5",
    "g7615v2",
    "g7715v5",
    "g7606v6",
    "g7611v2",
    "g100s_17n3",
    "f7005mv3",
    "f7005tv3",
    "f7015mv3",
    "f7015tv3",
    "f7015uv3b",
    "f7615mv3",
    "f7615mv30",
    "f7615uv3b",
    "f7615tv3_4m",
    # Star-net 2m ZX279133 boards
    "sg350h",
    "sg651h",
    "sg659hz",
    # CMCC / CMDC 2m ZX279133 boards
    "fxm6000",
    "dcmg150",
    "hx5_9salite",
    # Skyworth 2m ZX279133 boards
    "d849n_cu",
    "d849n_cm",
    "sk_d840l",
    "sk_d840n",
    "sk_d841n",
    "sk_d847n",
    "sk_d849l",
    # ZX279132 3m boards
    "g7615",
    "g7615a",
    "cmdc_hx5_fm1pro",
    "zte_hx5_fm1pro",
    "g301",
    # ZX279132 1 GiB DDR / 512 MiB 4K-page SPI-NAND
    "g100",
    # ZTE 3m ZX279133 boards with custom virgin tail slot window
    "g7716v6",
]


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def parse_dtb(dtb_bytes: bytes):
    magic, totalsize, off_struct, off_strings, off_rsv, ver, lver, boot_cpu, sz_strings, sz_struct = struct.unpack(
        ">10I", dtb_bytes[:40]
    )
    if magic != 0xd00dfeed:
        raise ValueError(f"Bad FDT magic 0x{magic:08x}")

    def cstr(buf: bytes, off: int) -> str:
        return buf[off:buf.index(0, off)].decode("utf-8", errors="replace")

    pos = off_struct
    root = {"name": "/", "props": {}, "children": {}, "path": "/"}
    stack = [root]
    phandles = {}
    while pos < off_struct + sz_struct:
        tok, = struct.unpack(">I", dtb_bytes[pos:pos + 4])
        pos += 4
        if tok == 1:  # FDT_BEGIN_NODE
            end = dtb_bytes.index(0, pos)
            name = dtb_bytes[pos:end].decode("utf-8", errors="replace")
            pos = (end + 4) & ~3
            if name == "" and len(stack) == 1 and not stack[0]["props"] and not stack[0]["children"]:
                continue
            parent = stack[-1]
            node = {
                "name": name,
                "props": {},
                "children": {},
                "path": parent["path"].rstrip("/") + "/" + name,
            }
            parent["children"][name] = node
            stack.append(node)
        elif tok == 2:  # FDT_END_NODE
            node = stack[-1]
            for pk in ("phandle", "linux,phandle"):
                if pk in node["props"] and len(node["props"][pk]) == 4:
                    ph, = struct.unpack(">I", node["props"][pk])
                    phandles[ph] = node
            if len(stack) > 1:
                stack.pop()
        elif tok == 3:  # FDT_PROP
            plen, noff = struct.unpack(">2I", dtb_bytes[pos:pos + 8])
            pos += 8
            pval = dtb_bytes[pos:pos + plen]
            pos = (pos + plen + 3) & ~3
            stack[-1]["props"][cstr(dtb_bytes, off_strings + noff)] = pval
        elif tok == 4:  # FDT_NOP
            continue
        elif tok == 9:  # FDT_END
            break
    return root, phandles


def find_nodes_by_compat(node, substr: str):
    out = []
    if substr.encode("utf-8") in node["props"].get("compatible", b""):
        out.append(node)
    for ch in node["children"].values():
        out.extend(find_nodes_by_compat(ch, substr))
    return out


def resolve_gpio(phs, raw: bytes):
    if not raw or len(raw) < 12:
        return None
    ph, line, flg = struct.unpack(">3I", raw[:12])
    gnode = phs.get(ph)
    if not gnode or "reg" not in gnode["props"]:
        return None
    reg_raw = gnode["props"]["reg"]
    reg_lo = struct.unpack(">4I", reg_raw[:16])[1] if len(reg_raw) >= 16 else struct.unpack(">I", reg_raw[:4])[0]
    if not (0x10d10000 <= reg_lo < 0x10d11000) or line >= 16:
        return None
    bank = (reg_lo - 0x10d10000) >> 6
    gpio_num = int(bank * 16 + line)
    if not (0 <= gpio_num < 128):
        return None
    return gpio_num, bool(flg & 1)


def classify_led_role(token: str) -> int:
    t = token.lower()
    if "lan1" in t:
        return 9
    if "lan2" in t:
        return 10
    if "lan3" in t:
        return 11
    if "lan4" in t:
        return 12
    if "power" in t or "pwr" in t:
        return 0
    if "pon" in t:
        return 1
    if "los" in t:
        return 2
    if "fttr" in t:
        return 8
    if "wps" in t:
        return 5
    if "wlan" in t or "wifi" in t:
        return 4
    if "usb" in t:
        return 6
    if "phone" in t or "pots" in t or "voip" in t:
        return 7
    if "net" in t or "wan" in t or "internet" in t:
        return 3
    return -1


def classify_key_name(node_name: str, knode) -> str:
    lbl = knode["props"].get("label", node_name.encode()).rstrip(b"\x00").decode().lower()
    code = struct.unpack(">I", knode["props"]["linux,code"])[0] if "linux,code" in knode["props"] else 0
    if "reset" in lbl or "restore" in lbl or "reset" in node_name.lower() or code == 0x198:
        return "reset"
    if "wps" in lbl or "wps" in node_name.lower() or code == 0x211:
        return "wps"
    if "wlan" in lbl or "wifi" in lbl or "rfkill" in lbl or "wlan" in node_name.lower() or code in (0xf7, 0xee):
        return "wlan"
    return lbl or node_name


def is_node_okay(node, default_ok: bool = True) -> bool:
    if not node:
        return False
    st = node["props"].get("status")
    if st is None:
        return default_ok
    return st.rstrip(b"\x00") == b"okay"


def parse_one_board(dts_path: str, include_dirs: list, colliding_models: set, overrides_dir: str):
    fn = os.path.basename(dts_path)
    m = re.match(r"^(zx27913[23])-([a-z0-9]+)-([a-z0-9-]+)\.dts$", fn)
    if not m:
        return None
    soc_tag, vendor, raw_model = m.group(1), m.group(2), m.group(3)
    if vendor == "sr1010":
        return None
    model_slug = raw_model.replace("-", "_")
    slug = f"{vendor}_{model_slug}" if model_slug in colliding_models else model_slug
    is_132 = 1 if soc_tag == "zx279132" else 0

    ovr = {}
    if overrides_dir:
        ovr_p = os.path.join(overrides_dir, f"{slug}.json")
        if os.path.isfile(ovr_p):
            ovr = json.loads(open(ovr_p, "r", encoding="utf-8").read())

    cpp_bin = os.environ.get("CPP")
    cpp_cmd = (cpp_bin.split() if cpp_bin else ["cc", "-E", "-Wno-comment"]) + ["-nostdinc"]
    for inc in include_dirs:
        cpp_cmd.append(f"-I{inc}")
    cpp_cmd.extend(["-undef", "-x", "assembler-with-cpp", dts_path])
    pre = subprocess.check_output(cpp_cmd)
    dtb = subprocess.check_output(["dtc", "-I", "dts", "-O", "dtb", "-q"], input=pre)
    root, phs = parse_dtb(dtb)

    model = root["props"]["model"].rstrip(b"\x00").decode("utf-8")
    compat_list = [x.decode("utf-8") for x in root["props"]["compatible"].rstrip(b"\x00").split(b"\x00") if x]
    soc_upper = "ZX279132" if is_132 else "ZX279133"

    # Physical DRAM top from /memory@80000000 (default 512 MiB = 0xa0000000; 1 GiB = 0xc0000000)
    dram_top = 0xa0000000
    mem_node = root["children"].get("memory@80000000") or root["children"].get("memory")
    if mem_node and "reg" in mem_node["props"] and len(mem_node["props"]["reg"]) >= 16:
        _, m_base, _, m_sz = struct.unpack(">4I", mem_node["props"]["reg"][:16])
        if m_base == 0x80000000 and m_sz >= 0x20000000:
            dram_top = m_base + m_sz
    if "dram_top" in ovr:
        dram_top = int(str(ovr["dram_top"]), 0)

    # Reserved memory: detect lowest EL3 TrustZone / PSCI monitor carveout in top 32 MiB
    secmon_win = dram_top - 0x02000000
    secmon_start = (dram_top - 0x01080000) if is_132 else (dram_top - 0x00090000)
    if "reserved-memory" in root["children"]:
        for rn, rnode in root["children"]["reserved-memory"]["children"].items():
            if "reg" in rnode["props"] and len(rnode["props"]["reg"]) >= 16:
                _, r_lo, _, r_sz = struct.unpack(">4I", rnode["props"]["reg"][:16])
                if secmon_win <= r_lo < secmon_start:
                    secmon_start = r_lo
    if "secmon_start" in ovr:
        secmon_start = int(str(ovr["secmon_start"]), 0)

    soc = root["children"]["soc"]
    bds = find_nodes_by_compat(root, "zx-board")
    vid = struct.unpack(">I", bds[0]["props"]["board_info_id"])[0] if (bds and "board_info_id" in bds[0]["props"]) else -1

    # Physical NAND Fixed Partitions (SPIFC or Denali; never virtual mtd-concat)
    spifc = soc["children"].get("spi@10d0f000")
    denali = soc["children"].get("nand-controller@1000000") or soc["children"].get("nand@1000000")
    has_spifc = 1 if is_node_okay(spifc, False) else 0
    has_denali = 1 if is_node_okay(denali, False) else 0
    parts_children = None
    if is_node_okay(spifc, False) and "flash@0" in spifc["children"] and "partitions" in spifc["children"]["flash@0"]["children"]:
        parts_children = spifc["children"]["flash@0"]["children"]["partitions"]["children"]
    elif is_node_okay(denali, False):
        if "partitions" in denali["children"]:
            parts_children = denali["children"]["partitions"]["children"]
        elif "nand@0" in denali["children"] and "partitions" in denali["children"]["nand@0"]["children"]:
            parts_children = denali["children"]["nand@0"]["children"]["partitions"]["children"]
    if not parts_children:
        return None

    raw_parts = []
    for pn, pnode in parts_children.items():
        if "reg" not in pnode["props"] or "label" not in pnode["props"]:
            continue
        off, sz = struct.unpack(">2I", pnode["props"]["reg"][:8])
        lbl = pnode["props"]["label"].rstrip(b"\x00").decode()
        ro = "read-only" in pnode["props"]
        is_ubi = b"linux,ubi" in pnode["props"].get("compatible", b"")
        raw_parts.append({
            "name": lbl,
            "dts_label": lbl,
            "offset": int(off),
            "size": int(sz),
            "dts_read_only": bool(ro),
            "is_ubi": bool(is_ubi or lbl in ("ubi", "rootfs", "rootfs_data") or lbl in CONCAT_UBI_LABELS),
        })
    raw_parts.sort(key=lambda x: x["offset"])
    if not raw_parts or raw_parts[0]["offset"] != 0 or raw_parts[0]["size"] not in (0x00200000, 0x00300000):
        # Skip 1 MiB bootloader non-ONU routers (e.g. sr1010, sr1010-max, sr7420)
        return None
    mtd1_size = int(ovr.get("mtd1_size", raw_parts[0]["size"]))
    stock_env_size = int(ovr.get("stock_env_size", 0x00020000))

    # Pinctrl pad-cfg & ssp0_pins
    pctl = soc["children"]["pinctrl@10e20000"]
    pad_raw = pctl["props"].get("zte,pad-cfg", b"")
    pad_words = list(struct.unpack(f">{len(pad_raw) // 4}I", pad_raw)) if pad_raw else []
    pad_pairs = []
    for i in range(0, len(pad_words), 2):
        off, val = pad_words[i], pad_words[i + 1]
        if 0x50 <= off <= 0x7c and (off & 3) == 0:
            pad_pairs.append((off, val))

    ssp0_pins = [
        x.decode() for x in pctl["children"]["ssp0-pins"]["props"]["pins"].rstrip(b"\x00").split(b"\x00") if x
    ]
    ssp0_has_p1_1 = "p1-1" in ssp0_pins

    # SPIFC chip-select syscon offset & mask
    cs_raw = spifc["props"].get("zte,spi-chipselect", b"") if spifc else b""
    if len(cs_raw) >= 12:
        _, sfc_cs_off, sfc_cs_mask = struct.unpack(">3I", cs_raw[:12])
    else:
        sfc_cs_off, sfc_cs_mask = (0x3c if is_132 else 0x2c), 0x20000000

    # SSP0 & ZX279201 companion switch
    ssp0 = soc["children"]["spi@14f05000"]
    ssp0_ok = is_node_okay(ssp0, False)
    zx201_nodes = find_nodes_by_compat(ssp0, "zte,zx279201") if ssp0_ok else []
    has_zx279201 = 1 if (ssp0_ok and len(zx201_nodes) > 0) else 0
    ssp_ff = struct.unpack(">I", ssp0["props"]["zte,frame-format"])[0] if "zte,frame-format" in ssp0["props"] else 0
    ssp0_cfg_default = 0x7a if ssp_ff == 2 else 0x78

    # Detect external 2.5G PHY across MDIO0 (0x14f01000) & MDIO1 (0x14f02000)
    mdio0 = soc["children"].get("mdio@14f01000")
    mdio1 = soc["children"].get("mdio@14f02000")
    ext_phy_mdio_bus = 0
    ext_phy_addr = 0xFF
    ext_phy_node = None
    has_ext_lan1 = 1
    for bus_idx, mnode in ((1, mdio1), (0, mdio0)):
        if not is_node_okay(mnode, False):
            continue
        for cn, cnode in sorted(mnode["children"].items()):
            if "reg" not in cnode["props"] or not (cn.startswith("ethernet-phy") or cn.startswith("phy")):
                continue
            reg_val = struct.unpack(">I", cnode["props"]["reg"][:4])[0]
            if bus_idx == 0 and reg_val in (0x0A, 0x0B, 0x0C, 0x0D):
                continue
            ext_phy_mdio_bus = bus_idx
            ext_phy_addr = int(reg_val)
            ext_phy_node = cnode
            break
        if ext_phy_addr != 0xFF:
            break

    # Check if ZX279201 is internal FTTR-only with no external 2.5G RJ45 (e.g. G7611V2)
    if ext_phy_addr == 0xFF and has_zx279201:
        zx201 = zx201_nodes[0]
        ports_node = zx201["children"].get("ports")
        has_rj45_201 = False
        if ports_node:
            for pn, pnode in ports_node["children"].items():
                if not is_node_okay(pnode, True):
                    continue
                lbl = pnode["props"].get("label", b"").rstrip(b"\x00").decode()
                if lbl.startswith("lan") or "phy-handle" in pnode["props"]:
                    has_rj45_201 = True
        if not has_rj45_201:
            has_ext_lan1 = 0
            ext_phy_mdio_bus = 0xFF

    ext_phy_mdio_bus = int(ovr.get("ext_phy_mdio_bus", ext_phy_mdio_bus))
    ext_phy_addr = int(ovr.get("ext_phy_addr", ext_phy_addr))
    has_ext_lan1 = int(ovr.get("has_ext_lan1", has_ext_lan1))

    active_mdio = mdio1 if ext_phy_mdio_bus == 1 else (mdio0 if ext_phy_mdio_bus == 0 else None)
    phy_rst = resolve_gpio(phs, active_mdio["props"].get("reset-gpios")) if active_mdio else None
    if not phy_rst and ext_phy_node:
        phy_rst = resolve_gpio(phs, ext_phy_node["props"].get("reset-gpios"))
    if not phy_rst and mdio0:
        phy_rst = resolve_gpio(phs, mdio0["props"].get("reset-gpios"))
    phy_rst_release_only = int(ovr.get("phy_rst_release_only", 0))
    if "phy_rst_gpio" in ovr:
        phy_rst_gpio = int(ovr["phy_rst_gpio"])
        phy_rst_al = int(ovr.get("phy_rst_active_low", 1))
    elif phy_rst:
        phy_rst_gpio, phy_rst_al = int(phy_rst[0]), int(phy_rst[1])
    else:
        phy_rst_gpio, phy_rst_al = -1, 1
        phy_rst_release_only = 1

    # NPPT & UNI_SERDES
    nppt = soc["children"]["ethernet@19000000"]
    primary_xmac = struct.unpack(">I", nppt["props"]["zte,primary-xmac"])[0] if "zte,primary-xmac" in nppt["props"] else 0
    primary_hw_port = struct.unpack(">I", nppt["props"]["zte,primary-hw-port"])[0] if "zte,primary-hw-port" in nppt["props"] else 5
    woe_ext_32b = 1 if "zte,woe-ext-desc-32b" in nppt["props"] else 0

    uni_serdes = soc["children"]["phy@16100000"]
    if "zte,serdes-lane" in uni_serdes["props"]:
        serdes_lane = struct.unpack(">I", uni_serdes["props"]["zte,serdes-lane"])[0]
    else:
        serdes_lane = 0
        uni_ph = struct.unpack(">I", uni_serdes["props"]["phandle"])[0] if "phandle" in uni_serdes["props"] else 0
        uni_cells = struct.unpack(">I", uni_serdes["props"].get("#phy-cells", b"\x00\x00\x00\x00"))[0]
        phys_raw = nppt["props"].get("phys", b"")
        if uni_ph and uni_cells == 1 and len(phys_raw) >= 8 and (len(phys_raw) % 4) == 0:
            cells = struct.unpack(f">{len(phys_raw)//4}I", phys_raw)
            ci = 0
            while ci < len(cells):
                ph = cells[ci]
                pnode = phs.get(ph)
                nc = struct.unpack(">I", pnode["props"].get("#phy-cells", b"\x00\x00\x00\x00"))[0] if pnode else 0
                if ph == uni_ph and nc == 1 and ci + 1 < len(cells):
                    serdes_lane = cells[ci + 1]
                    break
                ci += 1 + nc

    ge_children = nppt["children"]["ge-ports"]["children"]
    has_ge_port0 = 1 if ("port@0" in ge_children and is_node_okay(ge_children["port@0"], True)) else 0
    ge0_silk_lan = 1
    if has_ge_port0:
        lbl0 = ge_children["port@0"]["props"].get("label", b"lan1").rstrip(b"\x00").decode()
        m0 = re.match(r"^lan([1-5])$", lbl0)
        ge0_silk_lan = int(m0.group(1)) if m0 else (2 if has_ext_lan1 else 1)
    ge_silk_lan = []
    for pidx in (1, 2, 3):
        def_lbl = f"lan{pidx + (2 if (has_ge_port0 and has_ext_lan1) else 1)}"
        pnode = ge_children.get(f"port@{pidx}", {"props": {}})
        lbl = pnode["props"].get("label", def_lbl.encode()).rstrip(b"\x00").decode()
        m_lan = re.match(r"^lan([1-5])$", lbl)
        ge_silk_lan.append(int(m_lan.group(1)) if m_lan else (pidx + 1))

    # LEDs (Shift-Register vs Direct GPIO)
    sr_nodes = find_nodes_by_compat(root, "zte,zx279133-led-sr")
    gl_nodes = find_nodes_by_compat(root, "gpio-leds")
    led_is_sr = 0
    sr_data_gpio, sr_clk_gpio, sr_latch_gpio, sr_num_leds = 23, 26, 27, 16
    sr_role_bits = [-1] * len(LED_ROLE_ENUM)
    sr_named_leds = []
    gpio_leds = []

    if sr_nodes:
        sr = sr_nodes[0]
        led_is_sr = 1
        sr_data_gpio = resolve_gpio(phs, sr["props"]["data-gpios"])[0]
        sr_clk_gpio = resolve_gpio(phs, sr["props"]["clock-gpios"])[0]
        sr_latch_gpio = resolve_gpio(phs, sr["props"]["latch-gpios"])[0]
        sr_num_leds = struct.unpack(">I", sr["props"]["num-leds"])[0] if "num-leds" in sr["props"] else 16
        for ln, lnode in sorted(sr["children"].items(), key=lambda kv: struct.unpack(">I", kv[1]["props"]["reg"])[0]):
            bit = struct.unpack(">I", lnode["props"]["reg"])[0]
            raw_lbl = lnode["props"].get("label", lnode["props"].get("function", ln.encode())).rstrip(b"\x00").decode()
            short_nm = raw_lbl.split(":")[-1]
            role = classify_led_role(short_nm)
            if 0 <= role < len(sr_role_bits) and sr_role_bits[role] < 0:
                sr_role_bits[role] = int(bit)
            sr_named_leds.append({"name": short_nm, "bit": int(bit), "role": role})
    elif gl_nodes:
        for gl in gl_nodes:
            for ln, lnode in gl["children"].items():
                res = resolve_gpio(phs, lnode["props"].get("gpios"))
                if not res:
                    continue
                g, al = res
                raw_fn = lnode["props"].get("function", lnode["props"].get("label", ln.encode())).rstrip(b"\x00").decode()
                short_nm = raw_fn.split(":")[-1].replace("led-", "")
                # Disambiguate duplicate function="usb" on dual-USB boards (f7005mv3, f7615mv30)
                if any(x["name"] == short_nm for x in gpio_leds):
                    short_nm = ln.replace("led-", "").replace("led_", "")
                def_on = lnode["props"].get("default-state", b"").rstrip(b"\x00") == b"on"
                role = classify_led_role(short_nm)
                gpio_leds.append({
                    "name": short_nm,
                    "gpio": int(g),
                    "active_low": 1 if al else 0,
                    "default_on": 1 if def_on else 0,
                    "role": role,
                })

    # Buttons / Keys
    key_nodes = find_nodes_by_compat(root, "gpio-keys")
    keys = []
    for kr in key_nodes:
        for kn, knode in kr["children"].items():
            res = resolve_gpio(phs, knode["props"].get("gpios"))
            if not res:
                continue
            kname = classify_key_name(kn, knode)
            keys.append({
                "name": kname,
                "gpio": int(res[0]),
                "active_low": 1 if res[1] else 0,
                "source": "zwrt-dts",
            })


    reset_key_gpio = -1
    reset_key_al = 1
    for k in keys:
        if k["name"] == "reset":
            reset_key_gpio = k["gpio"]
            reset_key_al = k["active_low"]
            break

    # Normalize user vs hardware-RO partitions (supporting mtd-concat & Stage-1 OEM RO boards)
    all_parts = []
    has_explicit_kernel = any(p["dts_label"] == "kernel" for p in raw_parts)
    has_concat_or_std = any(
        (not p["dts_read_only"]) or (p["dts_label"] in USER_PART_LABELS) or (p["dts_label"] in CONCAT_UBI_LABELS)
        for p in raw_parts
    )
    for p in raw_parts:
        lbl = p["dts_label"]
        is_user = (not p["dts_read_only"]) or (lbl in USER_PART_LABELS) or (lbl in CONCAT_UBI_LABELS)
        norm_name = lbl
        if lbl == "kernel1" and not has_explicit_kernel and (not p["dts_read_only"] or not has_concat_or_std):
            is_user = True
            norm_name = "kernel"
        entry = {
            "name": norm_name,
            "offset": p["offset"],
            "size": p["size"],
            "dts_read_only": p["dts_read_only"],
            "is_ubi": p["is_ubi"],
        }
        all_parts.append((entry, is_user))

    user_parts = [e for e, u in all_parts if u]
    ro_parts_list = [e for e, u in all_parts if not u]
    if not user_parts:
        raise ValueError(f"{fn}: no user firmware partitions found!")

    # Match SG350H canonical order: keep "kernel" first in BOARD_USER_PART_ITEMS when present
    user_parts.sort(key=lambda p: (0 if p["name"] == "kernel" else 1, p["offset"]))

    fence_start = min(p["offset"] for p in user_parts)
    fence_end = max(p["offset"] + p["size"] for p in user_parts)
    max_part_end = max(p["offset"] + p["size"] for p, _ in all_parts)
    flash_total_est = 0x20000000 if max_part_end > 0x10000000 else 0x10000000
    nand_page_size = int(ovr.get("nand_page_size", 4096 if flash_total_est > 0x10000000 else 2048))

    # Merge contiguous mid-flash RO partitions into intervals; all individual RO parts
    # are also emitted into BOARD_RO_PART_ITEMS and enforced by zx27913x_spifc_nand.c.
    mid_ro = sorted(
        [p for p in ro_parts_list if fence_start < p["offset"] < fence_end],
        key=lambda x: x["offset"],
    )
    ro_intervals = []
    for p in mid_ro:
        p_end = p["offset"] + p["size"]
        if ro_intervals and ro_intervals[-1][1] == p["offset"]:
            ro_intervals[-1][1] = p_end
        else:
            ro_intervals.append([p["offset"], p_end])
    ro_hole_start = ro_intervals[0][0] if ro_intervals else 0
    ro_hole_end = ro_intervals[0][1] if ro_intervals else 0

    tail_ro_parts = [p for p in ro_parts_list if p["offset"] >= fence_end]
    has_explicit_bbt = any("bbt" in p["name"].lower() for p, _ in all_parts)
    has_unmapped_tail_bbt = (fence_end < flash_total_est) and (len(tail_ro_parts) == 0)
    has_dts_tail_bbt = int(ovr.get("has_dts_tail_bbt", 1 if (has_explicit_bbt or has_unmapped_tail_bbt) else 0))

    if slug == "g7615":
        # Unify ZWRT U-Boot default layout for G7615 to 2-partition kernel(12M) + ubi(229M)
        # [0x00d00000..0x01900000) + [0x01a00000..fence_end) without touching Linux A/B DTS.
        user_parts = [
            {
                "name": "kernel",
                "dts_label": "kernel",
                "offset": 0x00d00000,
                "size": 0x00c00000,
                "dts_read_only": False,
                "is_ubi": False,
            },
            {
                "name": "ubi",
                "dts_label": "ubi",
                "offset": 0x01a00000,
                "size": fence_end - 0x01a00000,
                "dts_read_only": False,
                "is_ubi": True,
            },
        ]

    kern_part = next((p for p in user_parts if p["name"] == "kernel"), user_parts[0])
    ubi_cands = [p for p in user_parts if p["name"] in ("ubi", "rootfs") or p["name"] in CONCAT_UBI_LABELS]
    ubi_part = ubi_cands[-1] if ubi_cands else user_parts[-1]
    ded_bm = next((p for p, _ in all_parts if p["name"] == "bootmeta" and p["size"] >= 0x00100000), None)
    if is_132:
        # B-rev1 / M6.18 absorption: ZX279132 uses mtd1 tail 3-block reverse zero-wear pool
        # [0x002a0000..0x00300000) (Blk 23->22->21), freeing legacy 0x01900000..0x01a00000 RO hole.
        ro_hole_start = 0
        ro_hole_end = 0
        has_dedicated_bootmeta = 0
        bootmeta_off = 0x002c0000 if int(ovr.get("nand_page_size", 2048)) == 4096 else 0x002a0000
        ro_parts_list = [p for p in ro_parts_list if p["name"] != "bootmeta"]
    elif ded_bm:
        has_dedicated_bootmeta = 1
        bootmeta_off = ded_bm["offset"]
    else:
        has_dedicated_bootmeta = 0
        bootmeta_off = kern_part["offset"] + kern_part["size"] - 0x00100000

    prompt_upper = slug.upper().replace("_", "-")
    if "_" not in slug or vendor == "zte":
        prompt_upper = slug.upper()
    banner_name = f"{slug} {soc_upper}"
    covers_variants = ovr.get("covers_variants", [model])
    if vendor == "skyworth" and raw_model == "d849n-cu":
        openwrt_dev = "skyworth_sk-d849n-cu"
    elif vendor == "zte" and raw_model == "hx5-fm1pro":
        openwrt_dev = "zte_hx5_fm1pro"
    else:
        openwrt_dev = f"{vendor}_{raw_model}"
    openwrt_dev = ovr.get("openwrt_device", openwrt_dev)

    return {
        "slug": slug,
        "vendor": vendor,
        "raw_model": raw_model,
        "openwrt_device": openwrt_dev,
        "is_probe_edition": 0,
        "is_generic_probe": 0,
        "target_name": f"zte_{slug}",
        "probe_target_name": f"zte_{slug}_probe",
        "prod_defconfig": f"zte_{slug}_defconfig",
        "probe_defconfig": f"zte_{slug}_probe_defconfig",
        "prod_uimg_stem": f"{slug}-{soc_tag}",
        "probe_uimg_stem": f"{slug}-{soc_tag}-probe-ro",
        "probe_banner_name": f"{slug} {soc_upper} [PROBE-RO]",
        "probe_prompt": f"{prompt_upper}-PROBE> ",
        "covers_variants": covers_variants,
        "kconfig_sym": f"ZWRT_BOARD_{slug.upper()}",
        "dts_file": fn,
        "dts_sha256": sha256_file(dts_path),
        "uboot_dts_stem": f"{soc_tag}-{vendor}-{raw_model}-uboot",
        "model": model,
        "compatibles": compat_list,
        "soc": soc_upper,
        "soc_tag": soc_tag,
        "is_zx279132": is_132,
        "mtd1_size": mtd1_size,
        "stock_env_size": stock_env_size,
        "nand_page_size": nand_page_size,
        "has_spifc": has_spifc,
        "has_denali": has_denali,
        "ext_phy_mdio_bus": ext_phy_mdio_bus,
        "ext_phy_addr": ext_phy_addr,
        "has_ext_lan1": has_ext_lan1,
        "has_ge_port0": has_ge_port0,
        "ge0_silk_lan": ge0_silk_lan,
        "bdinfo_vid": vid,
        "banner_name": banner_name,
        "prompt": f"{prompt_upper}-UBoot> ",
        "secmon_start": secmon_start,
        "dram_top": dram_top,
        "lan1_mux_oe_gpio": int(ovr.get("lan1_mux_oe_gpio", -1)),
        "lan1_mux_sel_gpio": int(ovr.get("lan1_mux_sel_gpio", -1)),
        "lan1_mux_sel_val": int(ovr.get("lan1_mux_sel_val", 0)),
        "recovery_reset_only": 1 if ovr.get("recovery_reset_only") else 0,
        "gephy_led_polar_inv": 1 if ovr.get("gephy_led_polar_inv") else 0,
        "sfc_cs_off": sfc_cs_off,
        "sfc_cs_mask": sfc_cs_mask,
        "has_zx279201": has_zx279201,
        "ssp0_cfg_default": ssp0_cfg_default,
        "ssp0_has_p1_1": 1 if ssp0_has_p1_1 else 0,
        "primary_xmac": primary_xmac,
        "primary_hw_port": primary_hw_port,
        "serdes_lane": serdes_lane,
        "woe_ext_32b": woe_ext_32b,
        "ge_silk_lan": ge_silk_lan,
        "phy_rst_gpio": phy_rst_gpio,
        "phy_rst_active_low": phy_rst_al,
        "phy_rst_release_only": phy_rst_release_only,
        "pad_cfg": pad_pairs,
        "led_is_sr": led_is_sr,
        "sr_data_gpio": sr_data_gpio,
        "sr_clk_gpio": sr_clk_gpio,
        "sr_latch_gpio": sr_latch_gpio,
        "sr_num_leds": sr_num_leds,
        "sr_has_map": 1 if (led_is_sr and len(sr_named_leds) > 0) else 0,
        "sr_role_bits": sr_role_bits,
        "sr_named_leds": sr_named_leds,
        "gpio_leds": gpio_leds,
        "keys": keys,
        "reset_key_gpio": reset_key_gpio,
        "reset_key_active_low": reset_key_al,
        "fence_start": fence_start,
        "fence_end": fence_end,
        "ro_hole_start": ro_hole_start,
        "ro_hole_end": ro_hole_end,
        "ro_hole_count": len(ro_intervals),
        "has_dts_tail_bbt": has_dts_tail_bbt,
        "def_kern_off": kern_part["offset"],
        "def_kern_size": kern_part["size"],
        "def_ubi_off": ubi_part["offset"],
        "def_ubi_size": ubi_part["size"],
        "bootmeta_off": bootmeta_off,
        "has_dedicated_bootmeta": has_dedicated_bootmeta,
        "layout_name": f"zwrt-{slug}-dts",
        "user_parts": user_parts,
        "ro_parts": ro_parts_list,
    }



def make_probe_board(is_132: int) -> dict:
    soc_tag = "zx279132" if is_132 else "zx279133"
    soc_upper = "ZX279132" if is_132 else "ZX279133"
    slug = f"{soc_tag}_probe"
    return {
        "slug": slug,
        "is_probe_edition": 1,
        "is_generic_probe": 1,
        "target_name": f"zte_{slug}",
        "prod_defconfig": None,
        "probe_defconfig": f"zte_{slug}_defconfig",
        "probe_uimg_stem": f"{soc_tag}-probe",
        "probe_banner_name": f"{soc_tag}-probe {soc_upper} [PROBE-RO]",
        "probe_prompt": f"ZWRT-{'132' if is_132 else '133'}-PROBE> ",
        "kconfig_sym": f"ZWRT_BOARD_{slug.upper()}",
        "dts_file": f"{soc_tag}.dtsi (probe-ro)",
        "dts_sha256": "probe-ro-generic",
        "uboot_dts_stem": f"{soc_tag}-zte-probe-uboot",
        "model": f"ZTE {soc_upper} Hardware Adaptation Probe (Read-Only)",
        "compatibles": [f"zte,{soc_tag}-probe", f"zte,{soc_tag}"],
        "soc": soc_upper,
        "soc_tag": soc_tag,
        "is_zx279132": is_132,
        "mtd1_size": 0x00300000,
        "stock_env_size": 0x00020000,
        "nand_page_size": 2048,
        "ext_phy_mdio_bus": 0,
        "ext_phy_addr": 0xFF,
        "has_ext_lan1": 1,
        "has_ge_port0": 0,
        "ge0_silk_lan": 1,
        "bdinfo_vid": -1,
        "banner_name": f"{soc_tag}-probe {soc_upper} [PROBE-RO]",
        "prompt": f"ZWRT-{'132' if is_132 else '133'}-PROBE> ",
        "secmon_start": 0x9ef80000 if is_132 else 0x9ff70000,
        "dram_top": 0xa0000000,
        "lan1_mux_oe_gpio": -1,
        "lan1_mux_sel_gpio": -1,
        "lan1_mux_sel_val": 0,
        "recovery_reset_only": 0,
        "gephy_led_polar_inv": 0,
        "sfc_cs_off": 0x3c if is_132 else 0x2c,
        "sfc_cs_mask": 0x20000000,
        "has_zx279201": 0 if is_132 else 1,
        "ssp0_cfg_default": 0x78,
        "ssp0_has_p1_1": 1,
        "primary_xmac": 1 if is_132 else 0,
        "primary_hw_port": 6 if is_132 else 5,
        "serdes_lane": 1 if is_132 else 0,
        "woe_ext_32b": 0,
        "ge_silk_lan": [2, 3, 4],
        "phy_rst_gpio": -1,
        "phy_rst_active_low": 1,
        "phy_rst_release_only": 1,
        "pad_cfg": [],
        "led_is_sr": 0,
        "sr_data_gpio": 23,
        "sr_clk_gpio": 26,
        "sr_latch_gpio": 27,
        "sr_num_leds": 16,
        "sr_has_map": 0,
        "sr_role_bits": [-1] * len(LED_ROLE_ENUM),
        "sr_named_leds": [],
        "gpio_leds": [],
        "keys": [],
        "reset_key_gpio": -1,
        "reset_key_active_low": 1,
        "fence_start": 0x0ff00000,
        "fence_end": 0x0ff00000,
        "ro_hole_start": 0,
        "ro_hole_end": 0,
        "has_dts_tail_bbt": 1,
        "def_kern_off": 0x01700000,
        "def_kern_size": 0x01000000,
        "def_ubi_off": 0x02700000,
        "def_ubi_size": 0x0d800000,
        "bootmeta_off": 0x02600000,
        "has_dedicated_bootmeta": 0,
        "layout_name": f"probe-ro-{soc_tag}",
        "user_parts": [
            {"name": "kernel", "offset": 0x01700000, "size": 0x01000000, "dts_read_only": True, "is_ubi": False},
            {"name": "ubi", "offset": 0x02700000, "size": 0x0d800000, "dts_read_only": True, "is_ubi": True},
        ],
        "ro_parts": [
            {"name": "u-boot", "offset": 0x00000000, "size": 0x00300000, "dts_read_only": True, "is_ubi": False},
        ],
    }

def emit_uboot_dts(b: dict) -> str:
    c_str = ", ".join(f'"{c}"' for c in b["compatibles"])
    nppt_compat = '"zte,zx279132-nppt", "zte,zx279133-nppt"' if b["is_zx279132"] else '"zte,zx279133-nppt"'
    return f"""// SPDX-License-Identifier: GPL-2.0+
/* Auto-generated by tools/zwrt_zte/zwrt_dts_to_uboot.py from {b['dts_file']} */
/dts-v1/;

/ {{
\tmodel = "{b['banner_name']} ({b['model']})";
\tcompatible = {c_str};
\t#address-cells = <2>;
\t#size-cells = <2>;

\tchosen {{
\t\tstdout-path = "/soc/serial@10d0d000";
\t}};

\taliases {{
\t\tserial0 = "/soc/serial@10d0d000";
\t\tethernet0 = "/soc/ethernet@19000000";
\t}};

\tmemory@80000000 {{
\t\tdevice_type = "memory";
\t\treg = <0x0 0x80000000 0x0 0x1e000000>;
\t}};

\tsoc {{
\t\tcompatible = "simple-bus";
\t\t#address-cells = <2>;
\t\t#size-cells = <2>;
\t\tranges;
\t\tbootph-all;

\t\tserial@10d0d000 {{
\t\t\tcompatible = "zte,zx279133-uart";
\t\t\treg = <0x0 0x10d0d000 0x0 0x1000>;
\t\t\tstatus = "okay";
\t\t\tbootph-all;
\t\t}};

\t\tethernet@19000000 {{
\t\t\tcompatible = {nppt_compat};
\t\t\treg = <0x0 0x19000000 0x0 0x1000000>;
\t\t\tstatus = "okay";
\t\t}};
\t}};
}};
"""


def emit_defconfig(b: dict, force_probe: bool = False) -> str:
    dts_name = b["uboot_dts_stem"]
    is_probe = bool(force_probe or b.get("is_probe_edition"))
    prompt = b.get("probe_prompt", b["prompt"]) if is_probe else b["prompt"]
    lan1_line = (
        "CONFIG_ZTE_ZX27913X_LAN1_2G5=y"
        if b.get("has_ext_lan1", 1)
        else "# CONFIG_ZTE_ZX27913X_LAN1_2G5 is not set"
    )
    has_denali = bool(
        is_probe
        or b.get("has_denali", b["slug"] in ("fxm6000", "dcmg150", "sg350h", "hx5_9salite"))
    )
    has_spifc = bool(
        is_probe
        or b.get("has_spifc", b["slug"] not in ("fxm6000", "dcmg150"))
    )
    nand_lines = (
        ("CONFIG_ZTE_ZX27913X_DENALI_NAND=y" if has_denali else "# CONFIG_ZTE_ZX27913X_DENALI_NAND is not set")
        + "\n"
        + ("CONFIG_ZTE_ZX27913X_SPIFC_NAND=y" if has_spifc else "# CONFIG_ZTE_ZX27913X_SPIFC_NAND is not set")
    )
    probe_lines = (
        "CONFIG_ZWRT_PROBE_EDITION=y\nCONFIG_ZWRT_WEB_RECOVERY=y"
        if is_probe
        else "# CONFIG_ZWRT_PROBE_EDITION is not set\nCONFIG_ZWRT_WEB_RECOVERY=y"
    )
    bootdelay = -2 if is_probe else 1
    return f"""# Auto-generated by tools/zwrt_zte/zwrt_dts_to_uboot.py from {b['dts_file']}
# Target: DENX Mainline U-Boot v2026.10 for {b['model']} ({b['soc']})
CONFIG_ARM=y
CONFIG_ARM64=y
# CONFIG_ARM64_SUPPORT_AARCH32 is not set
CONFIG_TARGET_ZTE_ZX27913X=y
CONFIG_{b['kconfig_sym']}=y
CONFIG_POSITION_INDEPENDENT=y
CONFIG_COUNTER_FREQUENCY=25000000
CONFIG_TEXT_BASE=0x81000000
CONFIG_SYS_LOAD_ADDR=0x88000000
CONFIG_SYS_MALLOC_LEN=0x400000
CONFIG_NR_DRAM_BANKS=1
CONFIG_DEFAULT_DEVICE_TREE="{dts_name}"
CONFIG_OF_CONTROL=y
CONFIG_OF_SEPARATE=y
CONFIG_SYS_DTC_PAD_BYTES=0
CONFIG_BOARD_LATE_INIT=y
# CONFIG_DISPLAY_CPUINFO is not set
# CONFIG_DISPLAY_BOARDINFO is not set
CONFIG_CONSOLE_RECORD=y
# CONFIG_CONSOLE_RECORD_INIT_F is not set
CONFIG_CONSOLE_RECORD_OUT_SIZE=0x8000
CONFIG_CONSOLE_RECORD_IN_SIZE=0x100
CONFIG_DM=y
# CONFIG_DM_DEVICE_REMOVE is not set
CONFIG_DM_SERIAL=y
CONFIG_ZTE_ZX27913X_SERIAL=y
CONFIG_NET=y
CONFIG_DM_ETH=y
CONFIG_ZTE_ZX27913X_ETH=y
{lan1_line}
{nand_lines}
{probe_lines}
CONFIG_CC_OPTIMIZE_FOR_SIZE=y
CONFIG_LTO=y
# CONFIG_PSCI_RESET is not set
# CONFIG_ARM_PSCI_FW is not set
# CONFIG_FIRMWARE is not set
# CONFIG_EFI_LOADER is not set
# CONFIG_BOOTSTD is not set
# CONFIG_LMB is not set
# CONFIG_MMC is not set
# CONFIG_BLK is not set
# CONFIG_BLOCK_CACHE is not set
# CONFIG_GPIO is not set
# CONFIG_I2C is not set
# CONFIG_INPUT is not set
# CONFIG_POWER is not set
# CONFIG_SYS_LONGHELP is not set
# CONFIG_SYS_XTRACE is not set
# CONFIG_CMDLINE_EDITING is not set
# CONFIG_AUTO_COMPLETE is not set
# CONFIG_CONSOLE_FLUSH_SUPPORT is not set
# CONFIG_REGEX is not set
# CONFIG_LZ4 is not set
# CONFIG_FIT is not set
# CONFIG_HASH is not set
# CONFIG_CRC8 is not set
# CONFIG_CRC16 is not set
# CONFIG_SHA1 is not set
# CONFIG_SHA1_LEGACY is not set
# CONFIG_MD5 is not set
# CONFIG_MD5_LEGACY is not set
# CONFIG_BOOTM_NETBSD is not set
# CONFIG_BOOTM_PLAN9 is not set
# CONFIG_BOOTM_RTEMS is not set
# CONFIG_BOOTM_VXWORKS is not set
# CONFIG_BOOTM_ELF is not set
# CONFIG_CMD_ELF is not set
# CONFIG_CMD_BOOTD is not set
# CONFIG_CMD_IMI is not set
# CONFIG_CMD_XIMG is not set
# CONFIG_CMD_LOADB is not set
# CONFIG_CMD_LOADS is not set
# CONFIG_CMD_EDITENV is not set
# CONFIG_CMD_EXPORTENV is not set
# CONFIG_CMD_IMPORTENV is not set
# CONFIG_CMD_SAVEENV is not set
# CONFIG_CMD_BOOTP is not set
# CONFIG_CMD_LZMADEC is not set
# CONFIG_CMD_UNLZ4 is not set
# CONFIG_CMD_UNZIP is not set
# CONFIG_CMD_BDI is not set
# CONFIG_CMD_CONSOLE is not set
# CONFIG_CMD_SOURCE is not set
# CONFIG_LEGACY_IMAGE_FORMAT is not set
CONFIG_GZIP=y
CONFIG_LZMA=y
CONFIG_CRC32=y
CONFIG_SHA256=y
CONFIG_BOOTDELAY={bootdelay}
CONFIG_SYS_PROMPT="{prompt}"
# CONFIG_CMD_BOOTM is not set
# CONFIG_CMD_BOOTI is not set
# CONFIG_CMD_FDT is not set
# CONFIG_CMD_ITEST is not set
# CONFIG_CMD_SETEXPR is not set
# CONFIG_CMD_MEMORY is not set
# CONFIG_CMD_CRC32 is not set
CONFIG_CMD_NET=y
CONFIG_CMD_PING=y
CONFIG_CMD_TFTPBOOT=y
# CONFIG_CMD_GO is not set
# CONFIG_CMD_RUN is not set
# CONFIG_CMD_CACHE is not set
# CONFIG_CMD_ECHO is not set
# CONFIG_CMD_SLEEP is not set
# CONFIG_LEGACY_CRYPTO is not set
CONFIG_OF_LIBFDT=y
CONFIG_OF_LIBFDT_ASSUME_MASK=0x3c
CONFIG_SYS_MALLOC_DEFAULT_TO_INIT=y
# CONFIG_SYS_MALLOC_CLEAR_ON_INIT is not set
# CONFIG_NET_TFTP_VARS is not set
# CONFIG_OF_TRANSLATE is not set
# CONFIG_DM_SEQ_ALIAS is not set
# CONFIG_CMD_ENV_EXISTS is not set
CONFIG_LOGLEVEL=0
# CONFIG_SUPPORT_ACPI is not set
# CONFIG_BOOTM_LINUX is not set
# CONFIG_CMD_MEMINFO is not set
# CONFIG_CMD_PANIC is not set
CONFIG_LOCALVERSION=""
# CONFIG_LOCALVERSION_AUTO is not set
"""


def emit_kconfig_boards(boards: list) -> str:
    choices = [
        "# SPDX-License-Identifier: GPL-2.0+",
        "# Auto-generated per-board Kconfig menu — add new DTS to tools/zwrt_zte/dts/ or add entry here",
        "",
        "choice",
        '\tprompt "ZWRT ZX279133 / ZX279132 Target Board Profile"',
        "\tdefault ZWRT_BOARD_G7615AV5",
        "",
    ]
    for b in boards:
        choices.append(
            f"""config {b['kconfig_sym']}
\tbool "{b['model']} ({b['soc']}, {b['dts_file']})"
"""
        )
    choices.append('source "board/zte/zx27913x/Kconfig.boards.standalone"\n')
    choices.append("endchoice\n")
    return "\n".join(choices)


def emit_kconfig_main() -> str:
    return """if TARGET_ZTE_ZX27913X

config SYS_BOARD
\tdefault "zx27913x"

config SYS_VENDOR
\tdefault "zte"

config SYS_CONFIG_NAME
\tdefault "zte_zx27913x"

source "board/zte/zx27913x/Kconfig.boards"

config ZWRT_PROBE_EDITION
\tbool "Hardware Adaptation Read-Only Probe Edition (100% Flash-write-locked)"
\tdefault y if ZWRT_BOARD_ZX279133_PROBE || ZWRT_BOARD_ZX279132_PROBE

config ZWRT_WEB_RECOVERY
\tbool "Compile pure-RAM Web/Telnet/DNS/UDP:37541 recovery suite (`httpd`)"
\tdefault y

config ZTE_ZX27913X_DENALI_NAND
\tbool "Compile Denali parallel NAND fallback driver (ZX279133/ZX279131)"
\tdefault y if !ZWRT_BOARD_SR1010
\thelp
\t  Enables runtime Denali parallel-NAND controller support for ZX279133
\t  and ZX279131 boards. Disable on pure SPI-NAND targets with tight
\t  256 KiB single-slot budgets (such as ZXSLC SR1010).

config ZTE_ZX27913X_SPIFC_NAND
\tbool "Compile SPIFC SPI-NAND controller driver"
\tdefault y if (!ZWRT_BOARD_FXM6000 && !ZWRT_BOARD_DCMG150) || ZWRT_PROBE_EDITION
\thelp
\t  Enables runtime SPIFC SPI-NAND controller support and the SPI-NAND
\t  chip ID table. Disabled by default on pure Denali parallel-NAND
\t  256 KiB tight-budget production targets (CMCC FXM6000, CMDC DCMG150)
\t  while remaining enabled on all SPI-NAND, dual-NAND, and PROBE-RO builds.

config ZTE_ZX27913X_LAN1_2G5
\tbool "Enable lan1 2.5G RJ45 port in U-Boot recovery (ZX279201 10GBASE-R or Direct-SoC XMAC0/XMAC1)"
\tdefault y
\tdepends on ZTE_ZX27913X_ETH
\thelp
\t  Brings up the board's 2.5G RJ45 port in U-Boot recovery/TFTP/httpd mode
\t  using either SSP0 + ZX279201 10GBASE-R + UNI57 (Tier 1A) or Direct-SoC
\t  XMAC0/XPCS0/UNI_SERDES Lane 0 (Tier 1B ZX279133) / XMAC1/XPCS1/UNI_SERDES
\t  Lane 1 (Tier 2 ZX279132) with Realtek RTL8221B/8226B, MxL GPY211C,
\t  Motorcomm YT8821 & ZTE ZX279051 PHYs.

endif
"""


def emit_one_profile_header(b: dict) -> str:
    guard = f"_ZWRT_BOARD_PROFILE_{b['slug'].upper()}_H_"
    fence_mib = b["fence_start"] >> 20
    out = [
        "/* SPDX-License-Identifier: GPL-2.0+ */",
        f"/* Decoupled board profile for {b['model']} ({b['dts_file']}) */",
        f"#ifndef {guard}",
        f"#define {guard}",
        "",
        f'#define BOARD_SLUG                "{b["slug"]}"',
        f'#define BOARD_MODEL               "{b["model"]}"',
        f'#define BOARD_SOC_NAME            "{b["soc"]}"',
        f'#define BOARD_IS_GENERIC_PROBE    {b.get("is_generic_probe", 0)}',
    ]
    if not b.get("is_generic_probe", 0):
        out.append("#if defined(CONFIG_ZWRT_PROBE_EDITION)")
        out.append(f'#define BOARD_BANNER_NAME         "{b["probe_banner_name"]}"')
        out.append(f'#define BOARD_PROMPT              "{b["probe_prompt"]}"')
        out.append("#else")
        out.append(f'#define BOARD_BANNER_NAME         "{b["banner_name"]}"')
        out.append(f'#define BOARD_PROMPT              "{b["prompt"]}"')
        out.append("#endif")
    else:
        out.append(f'#define BOARD_BANNER_NAME         "{b["banner_name"]}"')
        out.append(f'#define BOARD_PROMPT              "{b["prompt"]}"')

    out.extend([
        f'#define BOARD_DTS_SOURCE          "{b["dts_file"]}"',
        f'#define BOARD_LAYOUT_NAME         "{b["layout_name"]}"',
        f'#define BOARD_IS_ZX279132         {b["is_zx279132"]}',
        f'#define BOARD_MTD1_SIZE           0x{b["mtd1_size"]:08x}U',
        f'#define BOARD_STOCK_ENV_SIZE      0x{b["stock_env_size"]:08x}U',
        f'#define BOARD_NAND_PAGE_SIZE      {b["nand_page_size"]}U',
        f'#define BOARD_EXT_PHY_MDIO_BUS    0x{b["ext_phy_mdio_bus"]:x}U',
        f'#define BOARD_EXT_PHY_ADDR        0x{b["ext_phy_addr"]:x}U',
        f'#define BOARD_HAS_EXT_LAN1        {b["has_ext_lan1"]}',
        f'#define BOARD_HAS_GE_PORT0        {b["has_ge_port0"]}',
        f'#define BOARD_GE_PORT0_LAN        {b["ge0_silk_lan"]}U',
        f'#define BOARD_SECMON_START        0x{b["secmon_start"]:08x}UL',
    ])
    if b.get("dram_top", 0xa0000000) != 0xa0000000:
        out.append(f'#define BOARD_DRAM_TOP            0x{b["dram_top"]:08x}UL')
    if b.get("lan1_mux_oe_gpio", -1) >= 0:
        out.append(f'#define BOARD_LAN1_MUX_OE_GPIO    ({b["lan1_mux_oe_gpio"]})')
    if b.get("lan1_mux_sel_gpio", -1) >= 0:
        out.append(f'#define BOARD_LAN1_MUX_SEL_GPIO   ({b["lan1_mux_sel_gpio"]})')
        out.append(f'#define BOARD_LAN1_MUX_SEL_VAL    {b.get("lan1_mux_sel_val", 0)}')
    if b.get("recovery_reset_only", 0):
        out.append("#define BOARD_RECOVERY_RESET_ONLY 1")
    if b.get("gephy_led_polar_inv", 0):
        out.append("#define BOARD_GEPHY_LED_POLAR_INV 1")
    out.extend([
        f'#define BOARD_SFC_CS_OFF          0x{b["sfc_cs_off"]:02x}UL',
        f'#define BOARD_SFC_CS_MASK         0x{b["sfc_cs_mask"]:08x}U',
        f'#define BOARD_HAS_ZX279201        {b["has_zx279201"]}',
        f'#define BOARD_SSP0_CFG_DEFAULT    0x{b["ssp0_cfg_default"]:02x}U',
        f'#define BOARD_SSP0_HAS_P1_1       {b["ssp0_has_p1_1"]}',
        f'#define BOARD_PRIMARY_XMAC        {b["primary_xmac"]}U',
        f'#define BOARD_PRIMARY_HW_PORT     {b["primary_hw_port"]}U',
        f'#define BOARD_SERDES_LANE         {b["serdes_lane"]}U',
        f'#define BOARD_WOE_EXT_32B         {b["woe_ext_32b"]}',
        f'#define BOARD_GE_PORT1_LAN        {b["ge_silk_lan"][0]}U',
        f'#define BOARD_GE_PORT2_LAN        {b["ge_silk_lan"][1]}U',
        f'#define BOARD_GE_PORT3_LAN        {b["ge_silk_lan"][2]}U',
        f'#define BOARD_PHY_RST_GPIO        ({b["phy_rst_gpio"]})',
        f'#define BOARD_PHY_RST_ACTIVE_LOW  {b["phy_rst_active_low"]}',
        f'#define BOARD_PHY_RST_REL_ONLY    {b["phy_rst_release_only"]}',
        f'#define BOARD_LED_IS_SR           {b["led_is_sr"]}',
        f'#define BOARD_SR_DATA_GPIO        {b["sr_data_gpio"]}U',
        f'#define BOARD_SR_CLK_GPIO         {b["sr_clk_gpio"]}U',
        f'#define BOARD_SR_LATCH_GPIO       {b["sr_latch_gpio"]}U',
        f'#define BOARD_SR_NUM_LEDS         {b["sr_num_leds"]}U',
        f'#define BOARD_SR_HAS_MAP          {b["sr_has_map"]}',
        f'#define BOARD_RESET_KEY_GPIO      ({b["reset_key_gpio"]})',
        f'#define BOARD_RESET_KEY_ACT_LOW   {b["reset_key_active_low"]}',
        f'#define BOARD_FENCE_START         0x{b["fence_start"]:08x}U',
        f'#define BOARD_FENCE_START_STR     "0x{b["fence_start"]:08x}"',
        f'#define BOARD_FENCE_MIB           {fence_mib}U',
        f'#define BOARD_FENCE_MIB_STR       "{fence_mib}"',
        f'#define BOARD_DTS_FENCE_END       0x{b["fence_end"]:08x}U',
        f'#define BOARD_RO_HOLE_START       0x{b["ro_hole_start"]:08x}U',
        f'#define BOARD_RO_HOLE_END         0x{b["ro_hole_end"]:08x}U',
        f'#define BOARD_HAS_DTS_TAIL_BBT    {b["has_dts_tail_bbt"]}',
        f'#define BOARD_DEF_KERN_OFF        0x{b["def_kern_off"]:08x}U',
        f'#define BOARD_DEF_KERN_SIZE       0x{b["def_kern_size"]:08x}U',
        f'#define BOARD_DEF_UBI_OFF         0x{b["def_ubi_off"]:08x}U',
        f'#define BOARD_DEF_UBI_SIZE        0x{b["def_ubi_size"]:08x}U',
        f'#define BOARD_BOOTMETA_OFF        0x{b["bootmeta_off"]:08x}U',
        f'#define BOARD_HAS_DEDICATED_BOOTMETA {b.get("has_dedicated_bootmeta", 0)}',
    ])

    if b["pad_cfg"]:
        pads_s = ", ".join(f"{{ 0x{o:02x}U, 0x{v:08x}U }}" for o, v in b["pad_cfg"])
        out.append(f"#define BOARD_PAD_CFG_COUNT       {len(b['pad_cfg'])}U")
        out.append(f"#define BOARD_PAD_CFG_ITEMS       {pads_s}")
    else:
        out.append("#define BOARD_PAD_CFG_COUNT       0U")
        out.append("#define BOARD_PAD_CFG_ITEMS       { 0, 0 }")

    sr_bits_s = ", ".join(str(x) for x in b["sr_role_bits"])
    out.append(f"#define BOARD_SR_ROLE_BITS        {sr_bits_s}")
    if b["sr_named_leds"]:
        srl_s = ", ".join(f'{{ "{x["name"]}", {x["bit"]}U, {x["role"]} }}' for x in b["sr_named_leds"])
        out.append(f"#define BOARD_SR_NAMED_COUNT      {len(b['sr_named_leds'])}U")
        out.append(f"#define BOARD_SR_NAMED_ITEMS      {srl_s}")
    else:
        out.append("#define BOARD_SR_NAMED_COUNT      0U")
        out.append('#define BOARD_SR_NAMED_ITEMS      { "", 0, -1 }')

    if b["gpio_leds"]:
        gleds_s = ", ".join(
            f'{{ "{x["name"]}", {x["gpio"]}U, {x["active_low"]}U, {x["default_on"]}U, {x["role"]} }}'
            for x in b["gpio_leds"]
        )
        out.append(f"#define BOARD_GPIO_LED_COUNT      {len(b['gpio_leds'])}U")
        out.append(f"#define BOARD_GPIO_LED_ITEMS      {gleds_s}")
    else:
        out.append("#define BOARD_GPIO_LED_COUNT      0U")
        out.append('#define BOARD_GPIO_LED_ITEMS      { "", 0, 1, 0, -1 }')

    if b["keys"]:
        keys_s = ", ".join(f'{{ "{x["name"]}", {x["gpio"]}U, {x["active_low"]}U }}' for x in b["keys"])
        out.append(f"#define BOARD_KEY_COUNT           {len(b['keys'])}U")
        out.append(f"#define BOARD_KEY_ITEMS           {keys_s}")
    else:
        out.append("#define BOARD_KEY_COUNT           0U")
        out.append('#define BOARD_KEY_ITEMS           { "", 0, 1 }')

    parts_s = ", ".join(
        f'{{ "{p["name"]}", 0x{p["offset"]:08x}U, 0x{p["size"]:08x}U, {1 if p["is_ubi"] else 0}U }}'
        for p in b["user_parts"]
    )
    out.append(f"#define BOARD_USER_PART_COUNT     {len(b['user_parts'])}U")
    out.append(f"#define BOARD_USER_PART_ITEMS     {parts_s}")

    if b["ro_parts"]:
        ro_s = ", ".join(
            f'{{ "{p["name"]}", 0x{p["offset"]:08x}U, 0x{p["size"]:08x}U, 0U }}'
            for p in b["ro_parts"]
        )
        out.append(f"#define BOARD_RO_PART_COUNT       {len(b['ro_parts'])}U")
        out.append(f"#define BOARD_RO_PART_ITEMS       {ro_s}")
    else:
        out.append("#define BOARD_RO_PART_COUNT       0U")
        out.append('#define BOARD_RO_PART_ITEMS       { "", 0U, 0U, 0U }')

    # Per-board dual-slot offset override inside the 3 MiB boot partition.
    # G7716V6 carries two 384 KiB signed OEM blobs @0x140000 and @0x1a0000,
    # so Slot A/B move into the virgin [0x200000, 0x280000) window.
    board_slot_overrides = {
        "g7716v6": (0x00200000, 0x00240000),
    }
    if b["slug"] in board_slot_overrides:
        sa, sb = board_slot_overrides[b["slug"]]
        out.append("")
        out.append("/* Stock factory boot data leaves a board-specific virgin tail window */")
        out.append(f"#define BOARD_UBOOT_SLOT_A_OFF    0x{sa:08x}U")
        out.append(f"#define BOARD_UBOOT_SLOT_B_OFF    0x{sb:08x}U")

    out.append("")
    out.append(f"#endif /* {guard} */")
    out.append("")
    return "\n".join(out)


def emit_profiles_select(boards: list) -> str:
    out = [
        "/* SPDX-License-Identifier: GPL-2.0+ */",
        "/* Auto-generated board profile selector — each board lives in profiles/<slug>.h */",
        "#ifndef _ZWRT_BOARD_PROFILES_SELECT_H_",
        "#define _ZWRT_BOARD_PROFILES_SELECT_H_",
        "",
        '#include "select_standalone.h"',
        "",
        "#ifndef _ZWRT_STANDALONE_PROFILE_SELECTED_",
    ]
    non_def = [b for b in boards if b["slug"] != "g7615av5"]
    for idx, b in enumerate(non_def):
        kw = "#if" if idx == 0 else "#elif"
        out.append(f'{kw} defined(CONFIG_{b["kconfig_sym"]})')
        out.append(f'#include "{b["slug"]}.h"')
    out.append("#else")
    out.append('#include "g7615av5.h"')
    out.append("#endif")
    out.append("#endif /* _ZWRT_STANDALONE_PROFILE_SELECTED_ */")
    out.append("")
    out.append("#endif /* _ZWRT_BOARD_PROFILES_SELECT_H_ */")
    out.append("")
    return "\n".join(out)


def emit_profiles_common() -> str:
    out = [
        "/* SPDX-License-Identifier: GPL-2.0+ */",
        "/* Common board profile types & decoupled per-board include (profiles/<slug>.h) */",
        "#ifndef _ZWRT_BOARD_PROFILES_H_",
        "#define _ZWRT_BOARD_PROFILES_H_",
        "",
        "#include <linux/types.h>",
        "",
        "enum zx_led_role {",
    ]
    for ename, eval_i in LED_ROLE_ENUM:
        out.append(f"\t{ename} = {eval_i},")
    out.append("\tZX_LED_ROLE_COUNT = 13,")
    out.append("};")
    out.append("")
    out.append("""struct zwrt_pad_cfg {
\tu16 offset;
\tu32 value;
};

struct zwrt_gpio_led_desc {
\tchar name[16];
\tu8 gpio;
\tu8 active_low;
\tu8 default_on;
\ts8 role;
};

struct zwrt_sr_led_desc {
\tchar name[16];
\tu8 bit;
\ts8 role;
};

struct zwrt_key_desc {
\tchar name[12];
\tu8 gpio;
\tu8 active_low;
};

struct zwrt_part_desc {
\tchar name[20];
\tu32 offset;
\tu32 size;
\tu8  is_ubi;
};

#include "profiles/select.h"

/* Safe fallback defaults for minimal hand-authored profiles/<new_board>.h */
#ifndef BOARD_MTD1_SIZE
#define BOARD_MTD1_SIZE           0x00300000U
#endif
#ifndef BOARD_STOCK_ENV_SIZE
#define BOARD_STOCK_ENV_SIZE      0x00020000U
#endif
#ifndef BOARD_NAND_PAGE_SIZE
#define BOARD_NAND_PAGE_SIZE      2048U
#endif
#ifndef BOARD_EXT_PHY_MDIO_BUS
#define BOARD_EXT_PHY_MDIO_BUS    0U
#endif
#ifndef BOARD_EXT_PHY_ADDR
#define BOARD_EXT_PHY_ADDR        0xffU
#endif
#ifndef BOARD_HAS_EXT_LAN1
#define BOARD_HAS_EXT_LAN1        1
#endif
#ifndef BOARD_HAS_GE_PORT0
#define BOARD_HAS_GE_PORT0        0
#endif
#ifndef BOARD_GE_PORT0_LAN
#define BOARD_GE_PORT0_LAN        1U
#endif
#ifndef BOARD_DRAM_TOP
#define BOARD_DRAM_TOP            0xa0000000UL
#endif
#ifndef BOARD_DRAM_TOP_RSV
#define BOARD_DRAM_TOP_RSV        (BOARD_DRAM_TOP - 0x02000000UL)
#endif
#ifndef BOARD_LAN1_MUX_OE_GPIO
#define BOARD_LAN1_MUX_OE_GPIO    (-1)
#endif
#ifndef BOARD_LAN1_MUX_SEL_GPIO
#define BOARD_LAN1_MUX_SEL_GPIO   (-1)
#endif
#ifndef BOARD_LAN1_MUX_SEL_VAL
#define BOARD_LAN1_MUX_SEL_VAL    0
#endif
#ifndef BOARD_RECOVERY_RESET_ONLY
#define BOARD_RECOVERY_RESET_ONLY 0
#endif
#ifndef BOARD_GEPHY_LED_POLAR_INV
#define BOARD_GEPHY_LED_POLAR_INV 0
#endif

#endif /* _ZWRT_BOARD_PROFILES_H_ */
""")
    return "\n".join(out)


def sync_openwrt_integration(uboot_root: str, boards: list, probe_boards: list) -> None:
    integ_dir = os.path.join(uboot_root, "tools/zwrt_zte/zwrt_integration")
    if not os.path.isdir(integ_dir):
        return

    zz_p = os.path.join(integ_dir, "target/linux/zte/image/boards/zz-uboot-zte.mk")
    if os.path.isdir(os.path.dirname(zz_p)):
        zz_lines = [
            "# SPDX-License-Identifier: GPL-2.0-only",
            "# Auto-generated by tools/zwrt_zte/zwrt_dts_to_uboot.py.",
            "# Attaches BOTH production U-Boot and paired per-board PROBE-RO image to every supported PON ONU.",
            "",
            "define ZteAttachUbootPkg",
            "ifneq ($$(origin Device/$(1)),undefined)",
            "Device/$(1) += $$(newline)  DEVICE_PACKAGES += u-boot-$(2) u-boot-$(2)_probe zwrt-bootctl$$(newline)",
            "endif",
            "endef",
            "",
        ]
        for b in boards:
            zz_lines.append(f"$(eval $(call ZteAttachUbootPkg,{b['openwrt_device']},{b['target_name']}))")
        zz_lines.append("")
        open(zz_p, "w", encoding="utf-8").write("\n".join(zz_lines))

    ub_mk_p = os.path.join(integ_dir, "package/boot/uboot-zte/Makefile")
    if os.path.isfile(ub_mk_p):
        orig_mk = open(ub_mk_p, "r", encoding="utf-8").read()
        anchor = "UBOOT_ZTE_DTS_DIR :="
        header_end = "define U-Boot/Default\n  BUILD_TARGET:=zte\n  BUILD_SUBTARGET:=zx279133\n  UBOOT_IMAGE:=u-boot.uimg\nendef\n"
        if header_end in orig_mk and anchor in orig_mk:
            prefix = orig_mk.split(header_end, 1)[0] + header_end + "\n"
            suffix = anchor + orig_mk.split(anchor, 1)[1]
            defs = []
            tlist = []
            for b in boards:
                soc_low = b["soc"].lower()
                defs.append(
                    f"""define U-Boot/{b['target_name']}
  NAME:={b['model']} ({b['soc']})
  UBOOT_CONFIG:={b['target_name']}
  UBOOT_SHORT_SLUG:={b['slug']}
  UBOOT_SOC:={soc_low}
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-{b['slug']}
  BUILD_DEVICES:={b['openwrt_device']}
endef
define U-Boot/{b['probe_target_name']}
  NAME:={b['model']} ({b['soc']}) [Per-Board PROBE-RO]
  UBOOT_CONFIG:={b['probe_target_name']}
  UBOOT_SHORT_SLUG:={b['slug']}-probe-ro
  UBOOT_SOC:={soc_low}
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-{b['slug']}-probe
  BUILD_DEVICES:={b['openwrt_device']}
endef"""
                )
                tlist.extend([b["target_name"], b["probe_target_name"]])
            for pb in probe_boards:
                soc_low = pb["soc"].lower()
                defs.append(
                    f"""define U-Boot/{pb['target_name']}
  NAME:={pb['model']}
  UBOOT_CONFIG:={pb['target_name']}
  UBOOT_SHORT_SLUG:={pb['probe_uimg_stem']}
  UBOOT_SOC:={soc_low}
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-{pb['slug']}
  DEFAULT:=y if TARGET_zte
endef"""
                )
                tlist.append(pb["target_name"])
            targets_block = "UBOOT_TARGETS := \\\n\t" + " \\\n\t".join(tlist) + "\n\n"
            open(ub_mk_p, "w", encoding="utf-8").write(prefix + "\n".join(defs) + "\n\n" + targets_block + suffix)


def main():
    ap = argparse.ArgumentParser(description="Auto-generate decoupled U-Boot v2026.10 board profiles from ZWRT DTS")
    ap.add_argument("--uboot-root", default=".", help="Path to U-Boot v2026.10 source root")
    ap.add_argument("--dts-dir", default=None, help="Directory containing ZWRT .dts/.dtsi files")
    ap.add_argument("--overrides-dir", default=None, help="Directory containing optional <slug>.json overrides")
    args = ap.parse_args()

    uboot_root = os.path.abspath(args.uboot_root)
    dts_dir = os.path.abspath(args.dts_dir or os.path.join(uboot_root, "tools/zwrt_zte/dts"))
    overrides_dir = os.path.abspath(args.overrides_dir or os.path.join(uboot_root, "tools/zwrt_zte/overrides"))
    inc_dirs = [
        dts_dir,
        os.path.join(uboot_root, "tools/zwrt_zte/include"),
        os.path.join(uboot_root, "dts/upstream/include"),
    ]

    # Pre-scan model names to disambiguate multi-vendor model collisions (e.g. cmdc vs zte hx5-fm1pro)
    model_vendors = {}
    dts_files = sorted(fn for fn in os.listdir(dts_dir) if fn.endswith(".dts"))
    for fn in dts_files:
        m = re.match(r"^(zx27913[23])-([a-z0-9]+)-([a-z0-9-]+)\.dts$", fn)
        if m and m.group(2) != "sr1010":
            mslug = m.group(3).replace("-", "_")
            model_vendors.setdefault(mslug, set()).add(m.group(2))
    colliding_models = {ms for ms, vs in model_vendors.items() if len(vs) > 1}

    parsed_by_slug = {}
    skipped_dts = []
    for fn in dts_files:
        info = parse_one_board(os.path.join(dts_dir, fn), inc_dirs, colliding_models, overrides_dir)
        if info is None:
            skipped_dts.append(fn)
            continue
        parsed_by_slug[info["slug"]] = info

    boards = []
    for slug in BOARD_ORDER:
        if slug in parsed_by_slug:
            boards.append(parsed_by_slug.pop(slug))
    for slug in sorted(parsed_by_slug):
        boards.append(parsed_by_slug[slug])

    probe_boards = [make_probe_board(0), make_probe_board(1)]
    all_targets = boards + probe_boards
    if not boards:
        print("ERROR: No ZWRT PON ONU .dts files found in", dts_dir, file=sys.stderr)
        sys.exit(1)

    # 1. Write decoupled per-board profiles/<slug>.h + profiles/select.h + common zwrt_board_profiles.h + Kconfig.boards
    prof_dir = os.path.join(uboot_root, "board/zte/zx27913x/profiles")
    os.makedirs(prof_dir, exist_ok=True)
    for b in all_targets:
        open(os.path.join(prof_dir, f"{b['slug']}.h"), "w", encoding="utf-8").write(emit_one_profile_header(b))
    open(os.path.join(prof_dir, "select.h"), "w", encoding="utf-8").write(emit_profiles_select(all_targets))
    open(os.path.join(uboot_root, "board/zte/zx27913x/zwrt_board_profiles.h"), "w", encoding="utf-8").write(
        emit_profiles_common()
    )
    open(os.path.join(uboot_root, "board/zte/zx27913x/Kconfig.boards"), "w", encoding="utf-8").write(
        emit_kconfig_boards(all_targets)
    )
    open(os.path.join(uboot_root, "board/zte/zx27913x/Kconfig"), "w", encoding="utf-8").write(emit_kconfig_main())

    # 2. Write U-Boot DTS files & update arch/arm/dts/Makefile (cleaning obsolete CONFIG_TARGET_ZTE_G7615AV5)
    dtb_names = []
    for b in all_targets:
        ub_dts_p = os.path.join(uboot_root, "arch/arm/dts", f"{b['uboot_dts_stem']}.dts")
        open(ub_dts_p, "w", encoding="utf-8").write(emit_uboot_dts(b))
        dtb_names.append(f"{b['uboot_dts_stem']}.dtb")

    mk_p = os.path.join(uboot_root, "arch/arm/dts/Makefile")
    mk_txt = open(mk_p, "r", encoding="utf-8").read()
    mk_txt = re.sub(
        r"\ndtb-\$\(CONFIG_TARGET_ZTE_G7615AV5\)\s*\+=[^\n]*(?:\n\s+[^\n]*\.dtb)*\n?",
        "\n",
        mk_txt,
    )
    mk_lines = [
        ln
        for ln in mk_txt.splitlines()
        if "CONFIG_TARGET_ZTE_ZX27913X" not in ln and "CONFIG_TARGET_ZTE_G7615AV5" not in ln
    ]
    while mk_lines and mk_lines[-1] == "":
        mk_lines.pop()
    mk_lines.append("")
    for dn in dtb_names:
        mk_lines.append(f"dtb-$(CONFIG_TARGET_ZTE_ZX27913X) += {dn}")
    open(mk_p, "w", encoding="utf-8").write("\n".join(mk_lines) + "\n")

    # 3. Write all configs/zte_*_defconfig files (production + per-board PROBE-RO + 2 generic PROBE-RO)
    for b in boards:
        prod_p = os.path.join(uboot_root, "configs", f"zte_{b['slug']}_defconfig")
        prb_p = os.path.join(uboot_root, "configs", f"zte_{b['slug']}_probe_defconfig")
        open(prod_p, "w", encoding="utf-8").write(emit_defconfig(b, force_probe=False))
        open(prb_p, "w", encoding="utf-8").write(emit_defconfig(b, force_probe=True))
    for pb in probe_boards:
        cfg_p = os.path.join(uboot_root, "configs", f"zte_{pb['slug']}_defconfig")
        open(cfg_p, "w", encoding="utf-8").write(emit_defconfig(pb, force_probe=True))

    # 4. Write machine-readable JSON manifest & sync OpenWrt integration Makefiles
    per_board_probes = [
        {
            "slug": f"{b['slug']}_probe",
            "board_slug": b["slug"],
            "target_name": b["probe_target_name"],
            "defconfig": b["probe_defconfig"],
            "uimg_stem": b["probe_uimg_stem"],
            "soc": b["soc"],
            "is_zx279132": b["is_zx279132"],
            "is_generic_probe": 0,
            "model": f"{b['model']} [Per-Board PROBE-RO]",
        }
        for b in boards
    ]
    man_p = os.path.join(uboot_root, "tools/zwrt_zte/zwrt_boards_manifest.json")
    os.makedirs(os.path.dirname(man_p), exist_ok=True)
    open(man_p, "w", encoding="utf-8").write(
        json.dumps(
            {
                "boards": boards,
                "per_board_probe_targets": per_board_probes,
                "generic_probe_targets": probe_boards,
                "probe_targets": per_board_probes + probe_boards,
                "skipped_non_onu_routers": skipped_dts,
            },
            indent=2,
            ensure_ascii=False,
        )
        + "\n"
    )
    sync_openwrt_integration(uboot_root, boards, probe_boards)

    print(
        f"[zwrt_dts_to_uboot] Generated {len(boards)} decoupled board profiles in board/zte/zx27913x/profiles/ "
        f"({len(boards)} production + {len(boards)} per-board PROBE-RO + {len(probe_boards)} generic PROBE-RO = "
        f"{len(boards) * 2 + len(probe_boards)} defconfigs; skipped non-ONU 1M routers: {skipped_dts}):"
    )
    for b in boards:
        tier = (
            "Tier2-132-XMAC1"
            if b["is_zx279132"]
            else ("Tier1C-133-4xGE" if not b["has_ext_lan1"] else ("Tier1A-133+ZX201" if b["has_zx279201"] else "Tier1B-133-Direct"))
        )
        print(
            f"  - {b['target_name']:20s} | {tier:17s} | boot={b['mtd1_size']>>20}M pg={b['nand_page_size']} "
            f"mdio={b['ext_phy_mdio_bus']}@{b['ext_phy_addr']:x} ge0={b['has_ge_port0']} | "
            f"fence=[0x{b['fence_start']:08x}..0x{b['fence_end']:08x}) holes={b['ro_hole_count']} bbt={b['has_dts_tail_bbt']} | "
            f"rst={b['phy_rst_gpio']} | leds={'SR' if b['led_is_sr'] else len(b['gpio_leds'])} | keys={len(b['keys'])}"
        )


if __name__ == "__main__":
    main()
