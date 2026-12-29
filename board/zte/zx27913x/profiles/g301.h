/* SPDX-License-Identifier: GPL-2.0+ */
/* Decoupled board profile for ZTE ZXHN G301 (zx279132-zte-g301.dts) */
#ifndef _ZWRT_BOARD_PROFILE_G301_H_
#define _ZWRT_BOARD_PROFILE_G301_H_

#define BOARD_SLUG                "g301"
#define BOARD_MODEL               "ZTE ZXHN G301"
#define BOARD_SOC_NAME            "ZX279132"
#define BOARD_IS_GENERIC_PROBE    0
#if defined(CONFIG_ZWRT_PROBE_EDITION)
#define BOARD_BANNER_NAME         "g301 ZX279132 [PROBE-RO]"
#define BOARD_PROMPT              "G301-PROBE> "
#else
#define BOARD_BANNER_NAME         "g301 ZX279132"
#define BOARD_PROMPT              "G301-UBoot> "
#endif
#define BOARD_DTS_SOURCE          "zx279132-zte-g301.dts"
#define BOARD_LAYOUT_NAME         "zwrt-g301-dts"
#define BOARD_IS_ZX279132         1
#define BOARD_MTD1_SIZE           0x00300000U
#define BOARD_STOCK_ENV_SIZE      0x00020000U
#define BOARD_NAND_PAGE_SIZE      2048U
#define BOARD_EXT_PHY_MDIO_BUS    0x0U
#define BOARD_EXT_PHY_ADDR        0x1U
#define BOARD_HAS_EXT_LAN1        1
#define BOARD_HAS_GE_PORT0        0
#define BOARD_GE_PORT0_LAN        1U
#define BOARD_SECMON_START        0xbef80000UL
#define BOARD_DRAM_TOP            0xc0000000UL
#define BOARD_SFC_CS_OFF          0x3cUL
#define BOARD_SFC_CS_MASK         0x20000000U
#define BOARD_HAS_ZX279201        0
#define BOARD_SSP0_CFG_DEFAULT    0x78U
#define BOARD_SSP0_HAS_P1_1       1
#define BOARD_PRIMARY_XMAC        1U
#define BOARD_PRIMARY_HW_PORT     6U
#define BOARD_SERDES_LANE         1U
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
#define BOARD_RESET_KEY_GPIO      (26)
#define BOARD_RESET_KEY_ACT_LOW   1
#define BOARD_FENCE_START         0x01700000U
#define BOARD_FENCE_START_STR     "0x01700000"
#define BOARD_FENCE_MIB           23U
#define BOARD_FENCE_MIB_STR       "23"
#define BOARD_DTS_FENCE_END       0x0ff00000U
#define BOARD_RO_HOLE_START       0x00000000U
#define BOARD_RO_HOLE_END         0x00000000U
#define BOARD_HAS_DTS_TAIL_BBT    1
#define BOARD_DEF_KERN_OFF        0x01700000U
#define BOARD_DEF_KERN_SIZE       0x00c00000U
#define BOARD_DEF_UBI_OFF         0x02400000U
#define BOARD_DEF_UBI_SIZE        0x06800000U
#define BOARD_BOOTMETA_OFF        0x002a0000U
#define BOARD_HAS_DEDICATED_BOOTMETA 0
#define BOARD_PAD_CFG_COUNT       0U
#define BOARD_PAD_CFG_ITEMS       { 0, 0 }
#define BOARD_SR_ROLE_BITS        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
#define BOARD_SR_NAMED_COUNT      0U
#define BOARD_SR_NAMED_ITEMS      { "", 0, -1 }
#define BOARD_GPIO_LED_COUNT      13U
#define BOARD_GPIO_LED_ITEMS      { "power", 50U, 1U, 1U, 0 }, { "system", 23U, 1U, 0U, -1 }, { "pon", 29U, 1U, 0U, 1 }, { "los", 30U, 1U, 0U, 2 }, { "olt", 6U, 1U, 0U, -1 }, { "phone", 13U, 1U, 0U, 7 }, { "mgmt", 38U, 1U, 0U, -1 }, { "wlan", 47U, 1U, 0U, 4 }, { "usb", 65U, 1U, 0U, 6 }, { "lan1", 37U, 1U, 0U, 9 }, { "lan2", 69U, 1U, 0U, 10 }, { "lan3", 70U, 1U, 0U, 11 }, { "lan4", 71U, 1U, 0U, 12 }
#define BOARD_KEY_COUNT           1U
#define BOARD_KEY_ITEMS           { "reset", 26U, 1U }
#define BOARD_USER_PART_COUNT     3U
#define BOARD_USER_PART_ITEMS     { "kernel", 0x01700000U, 0x00c00000U, 0U }, { "rootfs", 0x02400000U, 0x06800000U, 1U }, { "rootfs_data", 0x08c00000U, 0x07300000U, 1U }
#define BOARD_RO_PART_COUNT       7U
#define BOARD_RO_PART_ITEMS       { "u-boot", 0x00000000U, 0x00300000U, 0U }, { "others", 0x00300000U, 0x00200000U, 0U }, { "parameter tags", 0x00500000U, 0x00200000U, 0U }, { "wlan", 0x00700000U, 0x00200000U, 0U }, { "usercfg", 0x00900000U, 0x00800000U, 0U }, { "dbus", 0x01100000U, 0x00600000U, 0U }, { "bbt_reserved", 0x0ff00000U, 0x00100000U, 0U }

#endif /* _ZWRT_BOARD_PROFILE_G301_H_ */
