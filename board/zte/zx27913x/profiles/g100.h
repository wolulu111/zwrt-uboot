/* SPDX-License-Identifier: GPL-2.0+ */
/* Decoupled board profile for ZTE ZXHN G100 (zx279132-zte-g100.dts) */
#ifndef _ZWRT_BOARD_PROFILE_G100_H_
#define _ZWRT_BOARD_PROFILE_G100_H_

#define BOARD_SLUG                "g100"
#define BOARD_MODEL               "ZTE ZXHN G100"
#define BOARD_SOC_NAME            "ZX279132"
#define BOARD_IS_GENERIC_PROBE    0
#if defined(CONFIG_ZWRT_PROBE_EDITION)
#define BOARD_BANNER_NAME         "g100 ZX279132 [PROBE-RO]"
#define BOARD_PROMPT              "G100-PROBE> "
#else
#define BOARD_BANNER_NAME         "g100 ZX279132"
#define BOARD_PROMPT              "G100-UBoot> "
#endif
#define BOARD_DTS_SOURCE          "zx279132-zte-g100.dts"
#define BOARD_LAYOUT_NAME         "zwrt-g100-dts"
#define BOARD_IS_ZX279132         1
#define BOARD_MTD1_SIZE           0x00300000U
#define BOARD_STOCK_ENV_SIZE      0x00040000U
#define BOARD_NAND_PAGE_SIZE      4096U
#define BOARD_EXT_PHY_MDIO_BUS    0x0U
#define BOARD_EXT_PHY_ADDR        0x1U
#define BOARD_HAS_EXT_LAN1        1
#define BOARD_HAS_GE_PORT0        1
#define BOARD_GE_PORT0_LAN        3U
#define BOARD_SECMON_START        0xbef80000UL
#define BOARD_DRAM_TOP            0xc0000000UL
#define BOARD_LAN1_MUX_OE_GPIO    (29)
#define BOARD_LAN1_MUX_SEL_GPIO   (30)
#define BOARD_LAN1_MUX_SEL_VAL    0
#define BOARD_SFC_CS_OFF          0x3cUL
#define BOARD_SFC_CS_MASK         0x20000000U
#define BOARD_HAS_ZX279201        0
#define BOARD_SSP0_CFG_DEFAULT    0x78U
#define BOARD_SSP0_HAS_P1_1       1
#define BOARD_PRIMARY_XMAC        1U
#define BOARD_PRIMARY_HW_PORT     6U
#define BOARD_SERDES_LANE         1U
#define BOARD_WOE_EXT_32B         0
#define BOARD_GE_PORT1_LAN        4U
#define BOARD_GE_PORT2_LAN        1U
#define BOARD_GE_PORT3_LAN        2U
#define BOARD_PHY_RST_GPIO        (36)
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
#define BOARD_DTS_FENCE_END       0x1fc00000U
#define BOARD_RO_HOLE_START       0x00000000U
#define BOARD_RO_HOLE_END         0x00000000U
#define BOARD_HAS_DTS_TAIL_BBT    1
#define BOARD_DEF_KERN_OFF        0x01700000U
#define BOARD_DEF_KERN_SIZE       0x01000000U
#define BOARD_DEF_UBI_OFF         0x02700000U
#define BOARD_DEF_UBI_SIZE        0x1d500000U
#define BOARD_BOOTMETA_OFF        0x002c0000U
#define BOARD_HAS_DEDICATED_BOOTMETA 0
#define BOARD_PAD_CFG_COUNT       4U
#define BOARD_PAD_CFG_ITEMS       { 0x50U, 0x0148912aU }, { 0x54U, 0x04224521U }, { 0x64U, 0x01288522U }, { 0x68U, 0x0448910aU }
#define BOARD_SR_ROLE_BITS        -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
#define BOARD_SR_NAMED_COUNT      0U
#define BOARD_SR_NAMED_ITEMS      { "", 0, -1 }
#define BOARD_GPIO_LED_COUNT      0U
#define BOARD_GPIO_LED_ITEMS      { "", 0, 1, 0, -1 }
#define BOARD_KEY_COUNT           3U
#define BOARD_KEY_ITEMS           { "reset", 26U, 1U }, { "wlan", 1U, 1U }, { "led", 6U, 1U }
#define BOARD_USER_PART_COUNT     2U
#define BOARD_USER_PART_ITEMS     { "kernel", 0x01700000U, 0x01000000U, 0U }, { "ubi", 0x02700000U, 0x1d500000U, 1U }
#define BOARD_RO_PART_COUNT       7U
#define BOARD_RO_PART_ITEMS       { "u-boot", 0x00000000U, 0x00300000U, 0U }, { "others", 0x00300000U, 0x00200000U, 0U }, { "parameter tags", 0x00500000U, 0x00200000U, 0U }, { "wlan", 0x00700000U, 0x00200000U, 0U }, { "usercfg", 0x00900000U, 0x00800000U, 0U }, { "dbus", 0x01100000U, 0x00600000U, 0U }, { "bbt_reserved", 0x1fc00000U, 0x00400000U, 0U }

#endif /* _ZWRT_BOARD_PROFILE_G100_H_ */
