/* SPDX-License-Identifier: GPL-2.0+ */
/* Decoupled board profile for Skyworth SK-D849N CM (zx279133-skyworth-d849n-cm.dts) */
#ifndef _ZWRT_BOARD_PROFILE_D849N_CM_H_
#define _ZWRT_BOARD_PROFILE_D849N_CM_H_

#define BOARD_SLUG                "d849n_cm"
#define BOARD_MODEL               "Skyworth SK-D849N CM"
#define BOARD_SOC_NAME            "ZX279133"
#define BOARD_IS_GENERIC_PROBE    0
#if defined(CONFIG_ZWRT_PROBE_EDITION)
#define BOARD_BANNER_NAME         "d849n_cm ZX279133 [PROBE-RO]"
#define BOARD_PROMPT              "D849N-CM-PROBE> "
#else
#define BOARD_BANNER_NAME         "d849n_cm ZX279133"
#define BOARD_PROMPT              "D849N-CM-UBoot> "
#endif
#define BOARD_DTS_SOURCE          "zx279133-skyworth-d849n-cm.dts"
#define BOARD_LAYOUT_NAME         "zwrt-d849n_cm-dts"
#define BOARD_IS_ZX279132         0
#define BOARD_MTD1_SIZE           0x00200000U
#define BOARD_STOCK_ENV_SIZE      0x00020000U
#define BOARD_NAND_PAGE_SIZE      2048U
#define BOARD_EXT_PHY_MDIO_BUS    0x1U
#define BOARD_EXT_PHY_ADDR        0x5U
#define BOARD_HAS_EXT_LAN1        1
#define BOARD_HAS_GE_PORT0        0
#define BOARD_GE_PORT0_LAN        1U
#define BOARD_SECMON_START        0x9ff70000UL
#define BOARD_SFC_CS_OFF          0x2cUL
#define BOARD_SFC_CS_MASK         0x20000000U
#define BOARD_HAS_ZX279201        0
#define BOARD_SSP0_CFG_DEFAULT    0x78U
#define BOARD_SSP0_HAS_P1_1       1
#define BOARD_PRIMARY_XMAC        0U
#define BOARD_PRIMARY_HW_PORT     5U
#define BOARD_SERDES_LANE         0U
#define BOARD_WOE_EXT_32B         0
#define BOARD_GE_PORT1_LAN        2U
#define BOARD_GE_PORT2_LAN        3U
#define BOARD_GE_PORT3_LAN        4U
#define BOARD_PHY_RST_GPIO        (-1)
#define BOARD_PHY_RST_ACTIVE_LOW  1
#define BOARD_PHY_RST_REL_ONLY    1
#define BOARD_LED_IS_SR           0
#define BOARD_SR_DATA_GPIO        23U
#define BOARD_SR_CLK_GPIO         26U
#define BOARD_SR_LATCH_GPIO       27U
#define BOARD_SR_NUM_LEDS         16U
#define BOARD_SR_HAS_MAP          0
#define BOARD_RESET_KEY_GPIO      (0)
#define BOARD_RESET_KEY_ACT_LOW   1
#define BOARD_FENCE_START         0x02200000U
#define BOARD_FENCE_START_STR     "0x02200000"
#define BOARD_FENCE_MIB           34U
#define BOARD_FENCE_MIB_STR       "34"
#define BOARD_DTS_FENCE_END       0x0fc00000U
#define BOARD_RO_HOLE_START       0x04200000U
#define BOARD_RO_HOLE_END         0x09c00000U
#define BOARD_HAS_DTS_TAIL_BBT    0
#define BOARD_DEF_KERN_OFF        0x02200000U
#define BOARD_DEF_KERN_SIZE       0x02000000U
#define BOARD_DEF_UBI_OFF         0x09c00000U
#define BOARD_DEF_UBI_SIZE        0x06000000U
#define BOARD_BOOTMETA_OFF        0x04100000U
#define BOARD_HAS_DEDICATED_BOOTMETA 0
#define BOARD_PAD_CFG_COUNT       1U
#define BOARD_PAD_CFG_ITEMS       { 0x58U, 0x228420a2U }
#define BOARD_SR_ROLE_BITS        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
#define BOARD_SR_NAMED_COUNT      0U
#define BOARD_SR_NAMED_ITEMS      { "", 0, -1 }
#define BOARD_GPIO_LED_COUNT      11U
#define BOARD_GPIO_LED_ITEMS      { "power", 10U, 1U, 1U, 0 }, { "pon", 63U, 1U, 0U, 1 }, { "los", 9U, 1U, 0U, 2 }, { "net", 24U, 1U, 0U, 3 }, { "lan2", 67U, 1U, 0U, 10 }, { "lan3", 68U, 1U, 0U, 11 }, { "lan4", 69U, 1U, 0U, 12 }, { "wlan", 65U, 1U, 0U, 4 }, { "wps", 13U, 1U, 0U, 5 }, { "usb", 21U, 1U, 0U, 6 }, { "phone", 26U, 1U, 0U, 7 }
#define BOARD_KEY_COUNT           1U
#define BOARD_KEY_ITEMS           { "reset", 0U, 1U }
#define BOARD_USER_PART_COUNT     2U
#define BOARD_USER_PART_ITEMS     { "kernel", 0x02200000U, 0x02000000U, 0U }, { "ubi", 0x09c00000U, 0x06000000U, 1U }
#define BOARD_RO_PART_COUNT       12U
#define BOARD_RO_PART_ITEMS       { "u-boot", 0x00000000U, 0x00200000U, 0U }, { "kernel0", 0x00200000U, 0x02000000U, 0U }, { "others", 0x04200000U, 0x00600000U, 0U }, { "parameter tags", 0x04800000U, 0x00400000U, 0U }, { "usercfg", 0x04c00000U, 0x00800000U, 0U }, { "middleware", 0x05400000U, 0x00400000U, 0U }, { "wlan", 0x05800000U, 0x00400000U, 0U }, { "phoneapp0", 0x05c00000U, 0x00200000U, 0U }, { "phoneapp1", 0x05e00000U, 0x00200000U, 0U }, { "osgi0", 0x06000000U, 0x01e00000U, 0U }, { "osgi1", 0x07e00000U, 0x01e00000U, 0U }, { "awifi", 0x0fc00000U, 0x00400000U, 0U }

#endif /* _ZWRT_BOARD_PROFILE_D849N_CM_H_ */
