# SPDX-License-Identifier: GPL-2.0-only
#
# ZWRT Mainline U-Boot v2026.10 Multi-Board Package for ZTE ZX279133 & ZX279132 (26 Targets)
# Automatically builds BOTH the production U-Boot (`u-boot-zte_<slug>`) AND the paired
# 100% Flash-write-locked Per-Board PROBE-RO image (`u-boot-zte_<slug>_probe`) for every
# selected ZWRT ZTE device, plus generic unknown-PCB probes (`zte_zx279133_probe` / `132_probe`).

include $(TOPDIR)/rules.mk
include $(INCLUDE_DIR)/kernel.mk

PKG_NAME:=uboot-zte
PKG_VERSION:=2026.10
PKG_RELEASE:=12

UBOOT_USE_INTREE_DTC:=1

include $(INCLUDE_DIR)/u-boot.mk
include $(INCLUDE_DIR)/package.mk

define U-Boot/Default
  BUILD_TARGET:=zte
  BUILD_SUBTARGET:=zx279133
  UBOOT_IMAGE:=u-boot.uimg
endef

define U-Boot/zte_g7615av5
  NAME:=ZTE ZXHN G7615AV5 (ZX279133)
  UBOOT_CONFIG:=zte_g7615av5
  UBOOT_SHORT_SLUG:=g7615av5
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7615av5
  BUILD_DEVICES:=zte_g7615av5
endef
define U-Boot/zte_g7615av5_probe
  NAME:=ZTE ZXHN G7615AV5 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7615av5_probe
  UBOOT_SHORT_SLUG:=g7615av5-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7615av5-probe
  BUILD_DEVICES:=zte_g7615av5
endef
define U-Boot/zte_g7615v2
  NAME:=ZTE ZXHN G7615V2 (ZX279133)
  UBOOT_CONFIG:=zte_g7615v2
  UBOOT_SHORT_SLUG:=g7615v2
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7615v2
  BUILD_DEVICES:=zte_g7615v2
endef
define U-Boot/zte_g7615v2_probe
  NAME:=ZTE ZXHN G7615V2 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7615v2_probe
  UBOOT_SHORT_SLUG:=g7615v2-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7615v2-probe
  BUILD_DEVICES:=zte_g7615v2
endef
define U-Boot/zte_g7715v5
  NAME:=ZTE ZXHN G7715V5 (ZX279133)
  UBOOT_CONFIG:=zte_g7715v5
  UBOOT_SHORT_SLUG:=g7715v5
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7715v5
  BUILD_DEVICES:=zte_g7715v5
endef
define U-Boot/zte_g7715v5_probe
  NAME:=ZTE ZXHN G7715V5 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7715v5_probe
  UBOOT_SHORT_SLUG:=g7715v5-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7715v5-probe
  BUILD_DEVICES:=zte_g7715v5
endef
define U-Boot/zte_g7606v6
  NAME:=ZTE ZXHN G7606V6 (ZX279133)
  UBOOT_CONFIG:=zte_g7606v6
  UBOOT_SHORT_SLUG:=g7606v6
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7606v6
  BUILD_DEVICES:=zte_g7606v6
endef
define U-Boot/zte_g7606v6_probe
  NAME:=ZTE ZXHN G7606V6 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7606v6_probe
  UBOOT_SHORT_SLUG:=g7606v6-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7606v6-probe
  BUILD_DEVICES:=zte_g7606v6
endef
define U-Boot/zte_g7611v2
  NAME:=ZTE ZXHN G7611V2 (ZX279133)
  UBOOT_CONFIG:=zte_g7611v2
  UBOOT_SHORT_SLUG:=g7611v2
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7611v2
  BUILD_DEVICES:=zte_g7611v2
endef
define U-Boot/zte_g7611v2_probe
  NAME:=ZTE ZXHN G7611V2 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7611v2_probe
  UBOOT_SHORT_SLUG:=g7611v2-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7611v2-probe
  BUILD_DEVICES:=zte_g7611v2
endef
define U-Boot/zte_g100s_17n3
  NAME:=ZTE ZXEN G100S/G100P-17N3 (512M) (ZX279133)
  UBOOT_CONFIG:=zte_g100s_17n3
  UBOOT_SHORT_SLUG:=g100s_17n3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g100s_17n3
  BUILD_DEVICES:=zte_g100s-17n3
endef
define U-Boot/zte_g100s_17n3_probe
  NAME:=ZTE ZXEN G100S/G100P-17N3 (512M) (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g100s_17n3_probe
  UBOOT_SHORT_SLUG:=g100s_17n3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g100s_17n3-probe
  BUILD_DEVICES:=zte_g100s-17n3
endef
define U-Boot/zte_f7005mv3
  NAME:=ZTE ZXHN F7005MV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7005mv3
  UBOOT_SHORT_SLUG:=f7005mv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7005mv3
  BUILD_DEVICES:=zte_f7005mv3
endef
define U-Boot/zte_f7005mv3_probe
  NAME:=ZTE ZXHN F7005MV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7005mv3_probe
  UBOOT_SHORT_SLUG:=f7005mv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7005mv3-probe
  BUILD_DEVICES:=zte_f7005mv3
endef
define U-Boot/zte_f7005tv3
  NAME:=ZTE ZXHN F7005TV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7005tv3
  UBOOT_SHORT_SLUG:=f7005tv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7005tv3
  BUILD_DEVICES:=zte_f7005tv3
endef
define U-Boot/zte_f7005tv3_probe
  NAME:=ZTE ZXHN F7005TV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7005tv3_probe
  UBOOT_SHORT_SLUG:=f7005tv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7005tv3-probe
  BUILD_DEVICES:=zte_f7005tv3
endef
define U-Boot/zte_f7015mv3
  NAME:=ZTE ZXHN F7015MV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7015mv3
  UBOOT_SHORT_SLUG:=f7015mv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7015mv3
  BUILD_DEVICES:=zte_f7015mv3
endef
define U-Boot/zte_f7015mv3_probe
  NAME:=ZTE ZXHN F7015MV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7015mv3_probe
  UBOOT_SHORT_SLUG:=f7015mv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7015mv3-probe
  BUILD_DEVICES:=zte_f7015mv3
endef
define U-Boot/zte_f7015tv3
  NAME:=ZTE ZXHN F7015TV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7015tv3
  UBOOT_SHORT_SLUG:=f7015tv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7015tv3
  BUILD_DEVICES:=zte_f7015tv3
endef
define U-Boot/zte_f7015tv3_probe
  NAME:=ZTE ZXHN F7015TV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7015tv3_probe
  UBOOT_SHORT_SLUG:=f7015tv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7015tv3-probe
  BUILD_DEVICES:=zte_f7015tv3
endef
define U-Boot/zte_f7015uv3b
  NAME:=ZTE ZXHN F7015UV3b (ZX279133)
  UBOOT_CONFIG:=zte_f7015uv3b
  UBOOT_SHORT_SLUG:=f7015uv3b
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7015uv3b
  BUILD_DEVICES:=zte_f7015uv3b
endef
define U-Boot/zte_f7015uv3b_probe
  NAME:=ZTE ZXHN F7015UV3b (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7015uv3b_probe
  UBOOT_SHORT_SLUG:=f7015uv3b-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7015uv3b-probe
  BUILD_DEVICES:=zte_f7015uv3b
endef
define U-Boot/zte_f7615mv3
  NAME:=ZTE ZXHN F7615MV3 (ZX279133)
  UBOOT_CONFIG:=zte_f7615mv3
  UBOOT_SHORT_SLUG:=f7615mv3
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7615mv3
  BUILD_DEVICES:=zte_f7615mv3
endef
define U-Boot/zte_f7615mv3_probe
  NAME:=ZTE ZXHN F7615MV3 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7615mv3_probe
  UBOOT_SHORT_SLUG:=f7615mv3-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7615mv3-probe
  BUILD_DEVICES:=zte_f7615mv3
endef
define U-Boot/zte_f7615mv30
  NAME:=ZTE ZXHN F7615MV30 (ZX279133)
  UBOOT_CONFIG:=zte_f7615mv30
  UBOOT_SHORT_SLUG:=f7615mv30
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7615mv30
  BUILD_DEVICES:=zte_f7615mv30
endef
define U-Boot/zte_f7615mv30_probe
  NAME:=ZTE ZXHN F7615MV30 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7615mv30_probe
  UBOOT_SHORT_SLUG:=f7615mv30-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7615mv30-probe
  BUILD_DEVICES:=zte_f7615mv30
endef
define U-Boot/zte_f7615uv3b
  NAME:=ZTE ZXHN F7615UV3b (ZX279133)
  UBOOT_CONFIG:=zte_f7615uv3b
  UBOOT_SHORT_SLUG:=f7615uv3b
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7615uv3b
  BUILD_DEVICES:=zte_f7615uv3b
endef
define U-Boot/zte_f7615uv3b_probe
  NAME:=ZTE ZXHN F7615UV3b (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_f7615uv3b_probe
  UBOOT_SHORT_SLUG:=f7615uv3b-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-f7615uv3b-probe
  BUILD_DEVICES:=zte_f7615uv3b
endef
define U-Boot/zte_sg350h
  NAME:=STAR SG350H (ZX279133)
  UBOOT_CONFIG:=zte_sg350h
  UBOOT_SHORT_SLUG:=sg350h
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sg350h
  BUILD_DEVICES:=star_sg350h
endef
define U-Boot/zte_sg350h_probe
  NAME:=STAR SG350H (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_sg350h_probe
  UBOOT_SHORT_SLUG:=sg350h-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sg350h-probe
  BUILD_DEVICES:=star_sg350h
endef
define U-Boot/zte_sg651h
  NAME:=STAR SG651H (ZX279133)
  UBOOT_CONFIG:=zte_sg651h
  UBOOT_SHORT_SLUG:=sg651h
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sg651h
  BUILD_DEVICES:=star_sg651h
endef
define U-Boot/zte_sg651h_probe
  NAME:=STAR SG651H (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_sg651h_probe
  UBOOT_SHORT_SLUG:=sg651h-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sg651h-probe
  BUILD_DEVICES:=star_sg651h
endef
define U-Boot/zte_sg659hz
  NAME:=STAR-NET SG659HZ (ZX279133)
  UBOOT_CONFIG:=zte_sg659hz
  UBOOT_SHORT_SLUG:=sg659hz
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sg659hz
  BUILD_DEVICES:=star_sg659hz
endef
define U-Boot/zte_sg659hz_probe
  NAME:=STAR-NET SG659HZ (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_sg659hz_probe
  UBOOT_SHORT_SLUG:=sg659hz-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sg659hz-probe
  BUILD_DEVICES:=star_sg659hz
endef
define U-Boot/zte_fxm6000
  NAME:=CMCC FXM6000 (ZX279133)
  UBOOT_CONFIG:=zte_fxm6000
  UBOOT_SHORT_SLUG:=fxm6000
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-fxm6000
  BUILD_DEVICES:=cmcc_fxm6000
endef
define U-Boot/zte_fxm6000_probe
  NAME:=CMCC FXM6000 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_fxm6000_probe
  UBOOT_SHORT_SLUG:=fxm6000-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-fxm6000-probe
  BUILD_DEVICES:=cmcc_fxm6000
endef
define U-Boot/zte_dcmg150
  NAME:=CMDC DCMG150 (ZX279133)
  UBOOT_CONFIG:=zte_dcmg150
  UBOOT_SHORT_SLUG:=dcmg150
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-dcmg150
  BUILD_DEVICES:=cmdc_dcmg150
endef
define U-Boot/zte_dcmg150_probe
  NAME:=CMDC DCMG150 (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_dcmg150_probe
  UBOOT_SHORT_SLUG:=dcmg150-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-dcmg150-probe
  BUILD_DEVICES:=cmdc_dcmg150
endef
define U-Boot/zte_hx5_9salite
  NAME:=CMDC HX5-9saLite (ZX279133)
  UBOOT_CONFIG:=zte_hx5_9salite
  UBOOT_SHORT_SLUG:=hx5_9salite
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-hx5_9salite
  BUILD_DEVICES:=cmdc_hx5-9salite
endef
define U-Boot/zte_hx5_9salite_probe
  NAME:=CMDC HX5-9saLite (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_hx5_9salite_probe
  UBOOT_SHORT_SLUG:=hx5_9salite-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-hx5_9salite-probe
  BUILD_DEVICES:=cmdc_hx5-9salite
endef
define U-Boot/zte_d849n_cu
  NAME:=Skyworth SK-D849N CU (ZX279133)
  UBOOT_CONFIG:=zte_d849n_cu
  UBOOT_SHORT_SLUG:=d849n_cu
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-d849n_cu
  BUILD_DEVICES:=skyworth_sk-d849n-cu
endef
define U-Boot/zte_d849n_cu_probe
  NAME:=Skyworth SK-D849N CU (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_d849n_cu_probe
  UBOOT_SHORT_SLUG:=d849n_cu-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-d849n_cu-probe
  BUILD_DEVICES:=skyworth_sk-d849n-cu
endef
define U-Boot/zte_d849n_cm
  NAME:=Skyworth SK-D849N CM (ZX279133)
  UBOOT_CONFIG:=zte_d849n_cm
  UBOOT_SHORT_SLUG:=d849n_cm
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-d849n_cm
  BUILD_DEVICES:=skyworth_sk-d849n-cm
endef
define U-Boot/zte_d849n_cm_probe
  NAME:=Skyworth SK-D849N CM (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_d849n_cm_probe
  UBOOT_SHORT_SLUG:=d849n_cm-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-d849n_cm-probe
  BUILD_DEVICES:=skyworth_sk-d849n-cm
endef
define U-Boot/zte_sk_d840l
  NAME:=Skyworth SK-D840L (ZX279133)
  UBOOT_CONFIG:=zte_sk_d840l
  UBOOT_SHORT_SLUG:=sk_d840l
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d840l
  BUILD_DEVICES:=skyworth_sk-d840l
endef
define U-Boot/zte_sk_d840l_probe
  NAME:=Skyworth SK-D840L (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_sk_d840l_probe
  UBOOT_SHORT_SLUG:=sk_d840l-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d840l-probe
  BUILD_DEVICES:=skyworth_sk-d840l
endef
define U-Boot/zte_sk_d840n
  NAME:=Skyworth SK-D840N (ZX279133)
  UBOOT_CONFIG:=zte_sk_d840n
  UBOOT_SHORT_SLUG:=sk_d840n
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d840n
  BUILD_DEVICES:=skyworth_sk-d840n
endef
define U-Boot/zte_sk_d840n_probe
  NAME:=Skyworth SK-D840N (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_sk_d840n_probe
  UBOOT_SHORT_SLUG:=sk_d840n-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d840n-probe
  BUILD_DEVICES:=skyworth_sk-d840n
endef
define U-Boot/zte_sk_d841n
  NAME:=Skyworth SK-D841N (ZX279133)
  UBOOT_CONFIG:=zte_sk_d841n
  UBOOT_SHORT_SLUG:=sk_d841n
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d841n
  BUILD_DEVICES:=skyworth_sk-d841n
endef
define U-Boot/zte_sk_d841n_probe
  NAME:=Skyworth SK-D841N (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_sk_d841n_probe
  UBOOT_SHORT_SLUG:=sk_d841n-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d841n-probe
  BUILD_DEVICES:=skyworth_sk-d841n
endef
define U-Boot/zte_sk_d847n
  NAME:=Skyworth SK-D847N (ZX279133)
  UBOOT_CONFIG:=zte_sk_d847n
  UBOOT_SHORT_SLUG:=sk_d847n
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d847n
  BUILD_DEVICES:=skyworth_sk-d847n
endef
define U-Boot/zte_sk_d847n_probe
  NAME:=Skyworth SK-D847N (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_sk_d847n_probe
  UBOOT_SHORT_SLUG:=sk_d847n-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d847n-probe
  BUILD_DEVICES:=skyworth_sk-d847n
endef
define U-Boot/zte_sk_d849l
  NAME:=Skyworth SK-D849L (ZX279133)
  UBOOT_CONFIG:=zte_sk_d849l
  UBOOT_SHORT_SLUG:=sk_d849l
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d849l
  BUILD_DEVICES:=skyworth_sk-d849l
endef
define U-Boot/zte_sk_d849l_probe
  NAME:=Skyworth SK-D849L (ZX279133) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_sk_d849l_probe
  UBOOT_SHORT_SLUG:=sk_d849l-probe-ro
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-sk_d849l-probe
  BUILD_DEVICES:=skyworth_sk-d849l
endef
define U-Boot/zte_g7615
  NAME:=ZTE ZXHN G7615 (ZX279132)
  UBOOT_CONFIG:=zte_g7615
  UBOOT_SHORT_SLUG:=g7615
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7615
  BUILD_DEVICES:=zte_g7615
endef
define U-Boot/zte_g7615_probe
  NAME:=ZTE ZXHN G7615 (ZX279132) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7615_probe
  UBOOT_SHORT_SLUG:=g7615-probe-ro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7615-probe
  BUILD_DEVICES:=zte_g7615
endef
define U-Boot/zte_g7615a
  NAME:=ZTE ZXHN G7615A (ZX279132)
  UBOOT_CONFIG:=zte_g7615a
  UBOOT_SHORT_SLUG:=g7615a
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7615a
  BUILD_DEVICES:=zte_g7615a
endef
define U-Boot/zte_g7615a_probe
  NAME:=ZTE ZXHN G7615A (ZX279132) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g7615a_probe
  UBOOT_SHORT_SLUG:=g7615a-probe-ro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g7615a-probe
  BUILD_DEVICES:=zte_g7615a
endef
define U-Boot/zte_cmdc_hx5_fm1pro
  NAME:=CMDC HX5-FM1Pro (ZX279132)
  UBOOT_CONFIG:=zte_cmdc_hx5_fm1pro
  UBOOT_SHORT_SLUG:=cmdc_hx5_fm1pro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-cmdc_hx5_fm1pro
  BUILD_DEVICES:=cmdc_hx5-fm1pro
endef
define U-Boot/zte_cmdc_hx5_fm1pro_probe
  NAME:=CMDC HX5-FM1Pro (ZX279132) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_cmdc_hx5_fm1pro_probe
  UBOOT_SHORT_SLUG:=cmdc_hx5_fm1pro-probe-ro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-cmdc_hx5_fm1pro-probe
  BUILD_DEVICES:=cmdc_hx5-fm1pro
endef
define U-Boot/zte_zte_hx5_fm1pro
  NAME:=ZTE ZXHN HX5-FM1Pro (ZX279132)
  UBOOT_CONFIG:=zte_zte_hx5_fm1pro
  UBOOT_SHORT_SLUG:=zte_hx5_fm1pro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-zte_hx5_fm1pro
  BUILD_DEVICES:=zte_hx5_fm1pro
endef
define U-Boot/zte_zte_hx5_fm1pro_probe
  NAME:=ZTE ZXHN HX5-FM1Pro (ZX279132) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_zte_hx5_fm1pro_probe
  UBOOT_SHORT_SLUG:=zte_hx5_fm1pro-probe-ro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-zte_hx5_fm1pro-probe
  BUILD_DEVICES:=zte_hx5_fm1pro
endef
define U-Boot/zte_g301
  NAME:=ZTE ZXHN G301 (ZX279132)
  UBOOT_CONFIG:=zte_g301
  UBOOT_SHORT_SLUG:=g301
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g301
  BUILD_DEVICES:=zte_g301
endef
define U-Boot/zte_g301_probe
  NAME:=ZTE ZXHN G301 (ZX279132) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g301_probe
  UBOOT_SHORT_SLUG:=g301-probe-ro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g301-probe
  BUILD_DEVICES:=zte_g301
endef
define U-Boot/zte_g100
  NAME:=ZTE ZXHN G100 (ZX279132)
  UBOOT_CONFIG:=zte_g100
  UBOOT_SHORT_SLUG:=g100
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g100
  BUILD_DEVICES:=zte_g100
endef
define U-Boot/zte_g100_probe
  NAME:=ZTE ZXHN G100 (ZX279132) [Per-Board PROBE-RO]
  UBOOT_CONFIG:=zte_g100_probe
  UBOOT_SHORT_SLUG:=g100-probe-ro
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-g100-probe
  BUILD_DEVICES:=zte_g100
endef
define U-Boot/zte_zx279133_probe
  NAME:=ZTE ZX279133 Hardware Adaptation Probe (Read-Only)
  UBOOT_CONFIG:=zte_zx279133_probe
  UBOOT_SHORT_SLUG:=zx279133-probe
  UBOOT_SOC:=zx279133
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-zx279133_probe
  DEFAULT:=y if TARGET_zte
endef
define U-Boot/zte_zx279132_probe
  NAME:=ZTE ZX279132 Hardware Adaptation Probe (Read-Only)
  UBOOT_CONFIG:=zte_zx279132_probe
  UBOOT_SHORT_SLUG:=zx279132-probe
  UBOOT_SOC:=zx279132
  UBOOT_MKIMAGE_NAME:=ZWRT-2026.10-zx279132_probe
  DEFAULT:=y if TARGET_zte
endef

UBOOT_TARGETS := \
	zte_g7615av5 \
	zte_g7615av5_probe \
	zte_g7615v2 \
	zte_g7615v2_probe \
	zte_g7715v5 \
	zte_g7715v5_probe \
	zte_g7606v6 \
	zte_g7606v6_probe \
	zte_g7611v2 \
	zte_g7611v2_probe \
	zte_g100s_17n3 \
	zte_g100s_17n3_probe \
	zte_f7005mv3 \
	zte_f7005mv3_probe \
	zte_f7005tv3 \
	zte_f7005tv3_probe \
	zte_f7015mv3 \
	zte_f7015mv3_probe \
	zte_f7015tv3 \
	zte_f7015tv3_probe \
	zte_f7015uv3b \
	zte_f7015uv3b_probe \
	zte_f7615mv3 \
	zte_f7615mv3_probe \
	zte_f7615mv30 \
	zte_f7615mv30_probe \
	zte_f7615uv3b \
	zte_f7615uv3b_probe \
	zte_sg350h \
	zte_sg350h_probe \
	zte_sg651h \
	zte_sg651h_probe \
	zte_sg659hz \
	zte_sg659hz_probe \
	zte_fxm6000 \
	zte_fxm6000_probe \
	zte_dcmg150 \
	zte_dcmg150_probe \
	zte_hx5_9salite \
	zte_hx5_9salite_probe \
	zte_d849n_cu \
	zte_d849n_cu_probe \
	zte_d849n_cm \
	zte_d849n_cm_probe \
	zte_sk_d840l \
	zte_sk_d840l_probe \
	zte_sk_d840n \
	zte_sk_d840n_probe \
	zte_sk_d841n \
	zte_sk_d841n_probe \
	zte_sk_d847n \
	zte_sk_d847n_probe \
	zte_sk_d849l \
	zte_sk_d849l_probe \
	zte_g7615 \
	zte_g7615_probe \
	zte_g7615a \
	zte_g7615a_probe \
	zte_cmdc_hx5_fm1pro \
	zte_cmdc_hx5_fm1pro_probe \
	zte_zte_hx5_fm1pro \
	zte_zte_hx5_fm1pro_probe \
	zte_g301 \
	zte_g301_probe \
	zte_g100 \
	zte_g100_probe \
	zte_zx279133_probe \
	zte_zx279132_probe

UBOOT_ZTE_DTS_DIR := $(TOPDIR)/target/linux/zte/files/arch/arm64/boot/dts/zte
UBOOT_ZTE_IP := $(if $(call qstrip,$(CONFIG_UBOOT_ZTE_DEFAULT_IP)),$(call qstrip,$(CONFIG_UBOOT_ZTE_DEFAULT_IP)),192.168.1.1)
UBOOT_ZTE_EXT_SRC := $(call qstrip,$(CONFIG_UBOOT_ZTE_LOCAL_SRC_DIR))
UBOOT_ZTE_STOCK_MTD1 := $(call qstrip,$(CONFIG_UBOOT_ZTE_STOCK_MTD1_PATH))

UBOOT_MAKE_FLAGS := $(filter-out LOCALVERSION=%,$(UBOOT_MAKE_FLAGS)) LOCALVERSION="-zwrt"

define Package/u-boot-zte_g7615av5/config
	source "$(SOURCE)/Config.in"
endef

define Build/Prepare
	rm -rf $(PKG_BUILD_DIR)
	mkdir -p $(PKG_BUILD_DIR)
	if [ -n "$(UBOOT_ZTE_EXT_SRC)" ] && [ -f "$(UBOOT_ZTE_EXT_SRC)/Makefile" ]; then \
		$(CP) $(UBOOT_ZTE_EXT_SRC)/. $(PKG_BUILD_DIR)/; \
	elif [ -f "./src/Makefile" ]; then \
		$(CP) ./src/. $(PKG_BUILD_DIR)/; \
	else \
		$(call Build/Prepare/Default); \
	fi
endef

define Build/Configure
	if [ -d "$(UBOOT_ZTE_DTS_DIR)" ]; then \
		python3 "$(PKG_BUILD_DIR)/tools/zwrt_zte/zwrt_dts_to_uboot.py" \
			--uboot-root "$(PKG_BUILD_DIR)" \
			--dts-dir "$(UBOOT_ZTE_DTS_DIR)"; \
	else \
		python3 "$(PKG_BUILD_DIR)/tools/zwrt_zte/zwrt_dts_to_uboot.py" \
			--uboot-root "$(PKG_BUILD_DIR)"; \
	fi
	+$(MAKE) $(PKG_JOBS) -C $(PKG_BUILD_DIR) \
		CROSS_COMPILE=$(TARGET_CROSS) \
		$(UBOOT_CONFIGURE_VARS) \
		$(UBOOT_CONFIG)_defconfig
endef

define Build/Compile
	+$(MAKE) $(PKG_JOBS) -C $(PKG_BUILD_DIR) \
		CROSS_COMPILE=$(TARGET_CROSS) \
		$(UBOOT_MAKE_FLAGS) \
		u-boot.bin
	"$(PKG_BUILD_DIR)/tools/mkimage" -A arm64 -O u-boot -T standalone -C none \
		-a 0x81000000 -e 0x81000000 \
		-n "$(UBOOT_MKIMAGE_NAME)" \
		-d "$(PKG_BUILD_DIR)/u-boot.bin" \
		"$(PKG_BUILD_DIR)/u-boot.uimg.raw"
	if [ "$(UBOOT_ZTE_IP)" != "192.168.1.1" ]; then \
		python3 -c 'import sys; sys.path.insert(0, sys.argv[1]); import stitch_zte_mtd1 as s; raw=open(sys.argv[2],"rb").read(); p=s.patch_uimage_ip(raw, sys.argv[3]); open(sys.argv[4],"wb").write(p[:len(raw)])' \
			"$(PKG_BUILD_DIR)/tools/zwrt_zte" \
			"$(PKG_BUILD_DIR)/u-boot.uimg.raw" \
			"$(UBOOT_ZTE_IP)" \
			"$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)"; \
	else \
		$(CP) "$(PKG_BUILD_DIR)/u-boot.uimg.raw" "$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)"; \
	fi
	sz=$$$$(stat -c%s "$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)"); \
	if [ "$$$$sz" -gt 262144 ]; then \
		echo "FATAL ANTI-BRICK GATE: $(VARIANT) u-boot.uimg ($$$$sz B) exceeds 256 KiB (262144 B)!" >&2; \
		exit 1; \
	fi
	$(TARGET_CROSS)objdump -t "$(PKG_BUILD_DIR)/u-boot" > "$(PKG_BUILD_DIR)/u-boot.sym"
	$(TARGET_CC) $(TARGET_CFLAGS) -Os -Wall -Wextra -Werror $(TARGET_LDFLAGS) 		-o "$(PKG_BUILD_DIR)/zwrt-bootctl" "$(PKG_BUILD_DIR)/tools/zwrt_zte/zwrt_bootctl.c"
endef

define Package/u-boot/install
	$(INSTALL_DIR) $(1) $(1)/uboot-tools
	$(INSTALL_DATA) "$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)" "$(1)/$(IMG_PREFIX)-$(VARIANT)-u-boot.uimg"
	$(INSTALL_DATA) "$(PKG_BUILD_DIR)/u-boot.sym" "$(1)/$(IMG_PREFIX)-$(VARIANT)-u-boot.sym"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/tools/zwrt_zte/stitch_zte_mtd1.py" "$(1)/uboot-tools/stitch_zte_mtd1.py"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/tools/zwrt_zte/parse_zwrtprobe_log.py" "$(1)/uboot-tools/parse_zwrtprobe_log.py"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/tools/zwrt_zte/install_via_telnet.py" "$(1)/uboot-tools/install_via_telnet.py"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/zwrt-bootctl" "$(1)/uboot-tools/zwrt-bootctl"
	$(INSTALL_BIN) "$(PKG_BUILD_DIR)/tools/zwrt_zte/zwrt-boot" "$(1)/uboot-tools/zwrt-boot"
	if [ -n "$(UBOOT_ZTE_STOCK_MTD1)" ] && [ -f "$(UBOOT_ZTE_STOCK_MTD1)" ] && [ "$(findstring probe,$(VARIANT))" = "" ]; then \
		python3 "$(PKG_BUILD_DIR)/tools/zwrt_zte/stitch_zte_mtd1.py" \
			--stock "$(UBOOT_ZTE_STOCK_MTD1)" \
			--uimg "$(PKG_BUILD_DIR)/$(UBOOT_IMAGE)" \
			--ip "$(UBOOT_ZTE_IP)" \
			--out "$(1)/$(IMG_PREFIX)-$(VARIANT)-mtd1-stitched.bin"; \
	fi
endef

$(eval $(call BuildPackage/U-Boot))
