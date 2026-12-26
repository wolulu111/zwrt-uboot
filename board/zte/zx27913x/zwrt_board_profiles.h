/* SPDX-License-Identifier: GPL-2.0+ */
/* Common board profile types & decoupled per-board include (profiles/<slug>.h) */
#ifndef _ZWRT_BOARD_PROFILES_H_
#define _ZWRT_BOARD_PROFILES_H_

#include <linux/types.h>

enum zx_led_role {
	ZX_LED_POWER = 0,
	ZX_LED_PON = 1,
	ZX_LED_LOS = 2,
	ZX_LED_NET = 3,
	ZX_LED_WLAN = 4,
	ZX_LED_WPS = 5,
	ZX_LED_USB = 6,
	ZX_LED_PHONE = 7,
	ZX_LED_FTTR = 8,
	ZX_LED_LAN1 = 9,
	ZX_LED_LAN2 = 10,
	ZX_LED_LAN3 = 11,
	ZX_LED_LAN4 = 12,
	ZX_LED_ROLE_COUNT = 13,
};

struct zwrt_pad_cfg {
	u16 offset;
	u32 value;
};

struct zwrt_gpio_led_desc {
	char name[16];
	u8 gpio;
	u8 active_low;
	u8 default_on;
	s8 role;
};

struct zwrt_sr_led_desc {
	char name[16];
	u8 bit;
	s8 role;
};

struct zwrt_key_desc {
	char name[12];
	u8 gpio;
	u8 active_low;
};

struct zwrt_part_desc {
	char name[20];
	u32 offset;
	u32 size;
	u8  is_ubi;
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
