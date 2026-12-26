// SPDX-License-Identifier: GPL-2.0+
/*
 * ZWRT-DTS-Driven ZTE ZX279133 (11 models) & ZX279132 (G7615 V1) Board Support
 *   - Bit-exact ZWRT 110-pinctrl-zx279133.patch pinmux engine (70-pin ZX279133 non-linear
 *     gpio-ranges & 72-pin ZX279132 1:1 gpio-ranges) with hard-locks on SPIFC pins 52..57
 *     and ZX279132 CPU Buck PWM pins 9..10 (p0-9/p0-10)
 *   - Per-board DTS zte,pad-cfg programming, Shift-Register LED vs Direct GPIO LED engine,
 *     DTS/Stock-FDT button engine, and CRC32-sealed TTL hardware adaptation harvester `zwrtprobe`
 */

#include <command.h>
#include <console.h>
#include <env.h>
#include <errno.h>
#include <init.h>
#include <net.h>
#include <time.h>
#include <version.h>
#include <linux/delay.h>
#include <linux/libfdt.h>
#include <linux/string.h>
#include <asm/io.h>
#include <asm/global_data.h>
#include <asm/armv8/mmu.h>
#include <asm/system.h>
#include <stdarg.h>
#include <u-boot/crc.h>
#include <timestamp.h>
#include "zx27913x.h"

DECLARE_GLOBAL_DATA_PTR;

struct zwrt_ip_record __used __aligned(8) g_ip_cfg = {
	.magic    = { 'Z', 'W', 'R', 'T', 'I', 'P', '0', '\0' },
	.ip       = { 192, 168, 1, 1 },
	.reserved = 0,
};

struct zwrt_pre_snap {
	bool valid;
	bool gpio0_strapped_low;
	u16  gpio_di[5];
	u16  gpio_dir[5];
	u16  gpio_do[5];
	u32  pinctrl_mux[6];
	u32  pad_6c;
	u32  pad_7c;
	u32  lsp0_30;
	u32  lsp1_14;
	u32  top_0c;
	u32  top_38;
	u32  top_44;
	u32  top_48;
	u32  top_70;
	u32  idm_cci_0;
	u32  idm_cci_4;
};

static struct zwrt_pre_snap g_pre_snap;
static const void *g_stock_fdt;
static int  g_key_gpio = BOARD_RESET_KEY_GPIO;
static bool g_key_active_low = (BOARD_RESET_KEY_ACT_LOW != 0);
static bool g_key_from_fdt;
static bool g_fdt_scanned;
static bool g_phy_rst_just_released;

bool zx_board_phy_rst_just_released(void)
{
	return g_phy_rst_just_released;
}

u32 zx_board_stock_lsp1_14(void)
{
	u32 base = g_pre_snap.valid ? g_pre_snap.lsp1_14 :
		   readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));

	/* Cold-boot G7615AV5 md.l truth: 0x14f00014 = 0x3010081b (div=1, mux=0, BIT(3)=1, 0x1b) */
	return (base & ~0x0003fa1fU) | 0x0000081bU;
}

u32 zx_board_stock_pinctrl_mux(unsigned int idx)
{
	if (idx >= 6U)
		return 0U;
	return g_pre_snap.valid ? g_pre_snap.pinctrl_mux[idx] :
	       readl((void __iomem *)(ZX_PINCTRL_BASE + idx * 4UL));
}

noinline void zx_board_restore_pre_linux_clocks(void)
{
	u32 lsp1_14;
	unsigned int i;

	if (!g_pre_snap.valid)
		return;
#if !BOARD_IS_ZX279131
	writel(g_pre_snap.idm_cci_0, (void __iomem *)(ZX_IDM_CCI_BASE + 0x00));
	writel(g_pre_snap.idm_cci_4, (void __iomem *)(ZX_IDM_CCI_BASE + 0x04));
#endif
	for (i = 0; i < 6U; i++)
		writel(g_pre_snap.pinctrl_mux[i], (void __iomem *)(ZX_PINCTRL_BASE + i * 4UL));
#if !BOARD_IS_GENERIC_PROBE && (BOARD_PHY_RST_GPIO >= 0)
	(void)zx_pinctrl_mux_gpio((unsigned int)BOARD_PHY_RST_GPIO);
#endif
	(void)lsp1_14;
#if !BOARD_IS_ZX279132 && !BOARD_IS_ZX279131
	writel(g_pre_snap.top_0c, (void __iomem *)(ZX_TOPCRM_BASE + 0x0c));
	writel((readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x54)) & 1U) ? (g_pre_snap.top_70 | 0x30U) : g_pre_snap.top_70,
	       (void __iomem *)ZX_UNI_SERDES_RST_REG);
#endif
	writel(g_pre_snap.top_38, (void __iomem *)(ZX_TOPCRM_BASE + 0x38));
	dsb();
}

static struct mm_region zx27913x_mem_map[] = {
	{
		.virt  = 0x00000000UL,
		.phys  = 0x00000000UL,
		.size  = 0x40000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) | PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN,
	},
	{
		.virt  = 0x80000000UL,
		.phys  = 0x80000000UL,
		.size  = 0x0d000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_INNER_SHARE,
	},
	{
		/* 64 MiB Non-Cached: 0x8d000000 SE_HASH + 0x8e000000 BMU + 0x90000000 IDM DMA */
		.virt  = 0x8d000000UL,
		.phys  = 0x8d000000UL,
		.size  = 0x04000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL_NC) | PTE_BLOCK_NON_SHARE,
	},
	{
		/* Normal cached RAM below top-DRAM TrustZone/PSCI carveout (0x9e000000 < 0x9ef80000) */
		.virt  = 0x91000000UL,
		.phys  = 0x91000000UL,
		.size  = 0x0d000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_INNER_SHARE,
	},
	{
		/* Top carveout [0x9e000000..BOARD_DRAM_TOP) mapped XN + Non-Cached to prevent
		 * EL2/EL3 prefetch into secmon while allowing safe PSCI/FDT/cookie inspection
		 * on both 512 MiB (0xa0000000) and 1 GiB (0xc0000000) boards.
		 */
		.virt  = 0x9e000000UL,
		.phys  = 0x9e000000UL,
		.size  = BOARD_DRAM_TOP - 0x9e000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL_NC) | PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN,
	},
	{ 0 }
};

struct mm_region *mem_map = zx27913x_mem_map;

/* --- Exact ZWRT 110-pinctrl-zx279133.patch Pinmux & GPIO-Range Engine --- */
struct zx_pin_desc {
	u8 offset;
	u8 shift;
	u8 width;
	u8 gpio_mux;
};

struct zx_mux_range {
	u8 count;
	u8 width;
};

struct zx_gpio_mux_range {
	u8 start;
	u8 count;
	u8 value;
};

#if BOARD_IS_ZX279132
#define ZX_SOC_NUM_PINS 72U
static const struct zx_mux_range g_soc_mux_ranges[6][8] = {
	{ { 1, 1 }, { 1, 2 }, { 4, 3 }, { 1, 2 }, { 2, 1 }, { 2, 2 }, { 2, 1 }, { 2, 2 } },
	{ { 8, 3 }, { 2, 2 } },
	{ { 2, 2 }, { 5, 1 }, { 1, 2 }, { 8, 1 }, { 1, 2 }, { 1, 3 } },
	{ { 6, 3 }, { 7, 2 } },
	{ { 2, 2 }, { 10, 1 } },
	{ { 4, 2 } },
};
static const u8 g_soc_mux_range_cnts[6] = { 8, 2, 6, 2, 2, 1 };
static const struct zx_gpio_mux_range g_soc_gpio_mux_ranges[] = {
	{ 0, 1, 1 }, { 1, 5, 3 }, { 6, 3, 1 }, { 9, 2, 2 },
	{ 11, 2, 1 }, { 13, 4, 3 }, { 17, 2, 1 }, { 19, 4, 3 },
	{ 23, 1, 1 }, { 24, 1, 2 }, { 25, 2, 3 }, { 27, 14, 1 },
	{ 41, 1, 2 }, { 42, 7, 3 }, { 49, 2, 2 }, { 51, 1, 1 },
	{ 52, 6, 2 }, { 58, 10, 1 }, { 68, 1, 3 }, { 69, 1, 2 },
	{ 70, 2, 3 },
};
static inline int zx_gpio_to_pin(unsigned int gpio)
{
	return (gpio < 72U) ? (int)gpio : -1;
}
#else
#define ZX_SOC_NUM_PINS 70U
static const struct zx_mux_range g_soc_mux_ranges[6][8] = {
	{ { 5, 3 }, { 1, 2 }, { 2, 1 }, { 2, 2 }, { 2, 1 }, { 3, 2 } },
	{ { 2, 3 }, { 3, 2 }, { 3, 3 }, { 2, 2 } },
	{ { 2, 2 }, { 7, 1 }, { 2, 2 }, { 1, 3 }, { 6, 1 } },
	{ { 6, 3 }, { 7, 2 } },
	{ { 2, 2 }, { 8, 1 } },
	{ { 4, 2 } },
};
static const u8 g_soc_mux_range_cnts[6] = { 6, 4, 5, 2, 2, 1 };
static const struct zx_gpio_mux_range g_soc_gpio_mux_ranges[] = {
	{ 0, 5, 3 }, { 5, 3, 1 }, { 8, 2, 3 }, { 10, 2, 1 },
	{ 12, 2, 3 }, { 14, 1, 1 }, { 15, 2, 3 }, { 17, 2, 1 },
	{ 19, 4, 3 }, { 23, 1, 1 }, { 24, 1, 2 }, { 25, 2, 3 },
	{ 27, 7, 1 }, { 34, 2, 2 }, { 36, 1, 3 }, { 37, 6, 1 },
	{ 43, 6, 3 }, { 49, 2, 2 }, { 51, 1, 1 }, { 52, 4, 2 },
	{ 56, 2, 2 }, { 58, 8, 1 }, { 66, 1, 3 }, { 67, 1, 2 },
	{ 68, 2, 3 },
};
/* Exact zx279133.dtsi non-linear gpio-ranges translation */
static inline int zx_gpio_to_pin(unsigned int gpio)
{
	if (gpio == 0U)
		return 14;
	if (gpio <= 14U)
		return (int)(gpio - 1U);
	if (gpio == 15U)
		return 15;
	if (gpio <= 24U)
		return (int)gpio;
	if (gpio <= 28U)
		return (int)(gpio + 41U); /* 25..28 -> 66..69 */
	if (gpio <= 31U)
		return (int)(gpio - 4U);  /* 29..31 -> 25..27 */
	if (gpio <= 69U)
		return (int)(gpio - 4U);  /* 32..69 -> 28..65 */
	return -1;
}
#endif

static struct zx_pin_desc g_pin_tbl[72];
static bool g_pin_tbl_ready;

static void zx_pinctrl_ensure_table(void)
{
	unsigned int bank, idx = 0, r, e, p;

	if (g_pin_tbl_ready)
		return;
	memset(g_pin_tbl, 0, sizeof(g_pin_tbl));
	for (r = 0; r < ARRAY_SIZE(g_soc_gpio_mux_ranges); r++) {
		const struct zx_gpio_mux_range *gr = &g_soc_gpio_mux_ranges[r];
		for (p = gr->start; p < (unsigned int)(gr->start + gr->count) && p < ZX_SOC_NUM_PINS; p++)
			g_pin_tbl[p].gpio_mux = gr->value;
	}
	for (bank = 0; bank < 6U; bank++) {
		unsigned int shift = 0;
		for (r = 0; r < g_soc_mux_range_cnts[bank]; r++) {
			const struct zx_mux_range *mr = &g_soc_mux_ranges[bank][r];
			for (e = 0; e < mr->count && idx < ZX_SOC_NUM_PINS; e++, idx++) {
				g_pin_tbl[idx].offset = (u8)(bank * 4U);
				g_pin_tbl[idx].shift  = (u8)(shift + e * mr->width);
				g_pin_tbl[idx].width  = mr->width;
			}
			shift += mr->count * mr->width;
		}
	}
#if BOARD_IS_ZX279131
	/* T60G/ZX279131: stock leaves pin 0 (GPIO 1) mux=7 for GPIO; ZX279133 table value 3 breaks reset key (DI stuck low). */
	g_pin_tbl[0].gpio_mux = 7U;
#endif
	g_pin_tbl_ready = true;
}

static noinline int zx_pinctrl_set_pin_mux(unsigned int pin, u8 mux, bool allow_spifc)
{
	const struct zx_pin_desc *d;
	u32 mask, v;

	zx_pinctrl_ensure_table();
	if (pin >= ZX_SOC_NUM_PINS)
		return -EINVAL;
	/* Permanent hardware safety locks: ZX279132 CPU Vcore Buck PWM (pins 9,10) & SPIFC (pins 52..57) */
#if BOARD_IS_ZX279132
	if (pin == 9U || pin == 10U)
		return -EPERM;
#endif
	if (!allow_spifc && pin >= 52U && pin <= 57U)
		return -EPERM;

	d = &g_pin_tbl[pin];
	if (!d->width || mux >= BIT(d->width))
		return -EINVAL;
	mask = ((1U << d->width) - 1U) << d->shift;
	v = readl((void __iomem *)(ZX_PINCTRL_BASE + d->offset));
	if (((v & mask) >> d->shift) != mux) {
		v = (v & ~mask) | ((u32)mux << d->shift);
		writel(v, (void __iomem *)(ZX_PINCTRL_BASE + d->offset));
	}
	return 0;
}

int zx_pinctrl_mux_gpio(unsigned int gpio)
{
	int pin = zx_gpio_to_pin(gpio);

	if (pin < 0)
		return -EINVAL;
	zx_pinctrl_ensure_table();
	return zx_pinctrl_set_pin_mux((unsigned int)pin, g_pin_tbl[pin].gpio_mux, false);
}

int zx_board_pre_snap_pin_mux(unsigned int pin)
{
	const struct zx_pin_desc *d;
	u32 mask, v;

	zx_pinctrl_ensure_table();
	if (!g_pre_snap.valid || pin >= ZX_SOC_NUM_PINS)
		return -EINVAL;
	d = &g_pin_tbl[pin];
	if (!d->width || (d->offset >> 2) >= ARRAY_SIZE(g_pre_snap.pinctrl_mux))
		return -EINVAL;
	mask = ((1U << d->width) - 1U) << d->shift;
	v = g_pre_snap.pinctrl_mux[d->offset >> 2];
	return (int)((v & mask) >> d->shift);
}

void zx_pinctrl_mux_mdio0(void)
{
#if BOARD_IS_ZX279132
	/* ZX279132 mdio0_pins: p2-16, p2-17 = pins 41, 42 -> mux 0 */
	(void)zx_pinctrl_set_pin_mux(41U, 0U, false);
	(void)zx_pinctrl_set_pin_mux(42U, 0U, false);
#else
	/* ZX279133 mdio0_pins: p2-10, p2-11 = pins 35, 36 -> mux 0 */
	(void)zx_pinctrl_set_pin_mux(35U, 0U, false);
	(void)zx_pinctrl_set_pin_mux(36U, 0U, false);
#endif
}

void zx_pinctrl_mux_mdio1(void)
{
	/* ZX279133 mdio1_pins: p2-0, p2-1 = pins 25, 26 -> mux 0 */
	(void)zx_pinctrl_set_pin_mux(25U, 0U, false);
	(void)zx_pinctrl_set_pin_mux(26U, 0U, false);
}

void zx_pinctrl_mux_ssp0(void)
{
	/* ssp0_pins: p1-0..p1-4 = pins 15..19 -> mux 0 (keep p1-1 = pin 16 as GPIO when used for PHY_RST) */
	(void)zx_pinctrl_set_pin_mux(15U, 0U, false);
#if BOARD_SSP0_HAS_P1_1 && (BOARD_PHY_RST_GPIO != 16)
	(void)zx_pinctrl_set_pin_mux(16U, 0U, false);
#endif
	(void)zx_pinctrl_set_pin_mux(17U, 0U, false);
	(void)zx_pinctrl_set_pin_mux(18U, 0U, false);
	(void)zx_pinctrl_set_pin_mux(19U, 0U, false);
}

void zx_pinctrl_decouple_ssp0_pads(void)
{
#if BOARD_HAS_ZX279201
	zx_pinctrl_ensure_table();
	(void)zx_pinctrl_set_pin_mux(15U, g_pin_tbl[15].gpio_mux, false);
	(void)zx_pinctrl_set_pin_mux(17U, g_pin_tbl[17].gpio_mux, false);
	(void)zx_pinctrl_set_pin_mux(18U, g_pin_tbl[18].gpio_mux, false);
	(void)zx_pinctrl_set_pin_mux(19U, g_pin_tbl[19].gpio_mux, false);
#endif
}

static void zwrt_capture_pre_snap(void)
{
	unsigned int i;

	if (g_pre_snap.valid)
		return;
	for (i = 0; i < 5U; i++) {
		ulong b = ZX_GPIO_BASE + ((ulong)i << 6);
		g_pre_snap.gpio_dir[i] = readw((void __iomem *)b);
		g_pre_snap.gpio_do[i]  = readw((void __iomem *)(b + 0x10));
		g_pre_snap.gpio_di[i]  = readw((void __iomem *)(b + 0x14));
	}
	for (i = 0; i < 6U; i++)
		g_pre_snap.pinctrl_mux[i] = readl((void __iomem *)(ZX_PINCTRL_BASE + i * 4UL));
	g_pre_snap.pad_6c  = readl((void __iomem *)(ZX_PINCTRL_BASE + 0x6c));
	g_pre_snap.pad_7c  = readl((void __iomem *)(ZX_PINCTRL_BASE + 0x7c));
	g_pre_snap.lsp0_30 = readl((void __iomem *)(ZX_LSP0_CRM_BASE + 0x30));
	g_pre_snap.lsp1_14 = readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));
	g_pre_snap.top_0c  = readl((void __iomem *)(ZX_TOPCRM_BASE + 0x0c));
	g_pre_snap.top_38  = readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38));
	g_pre_snap.top_44  = readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44));
	g_pre_snap.top_48  = readl((void __iomem *)(ZX_TOPCRM_BASE + 0x48));
	g_pre_snap.top_70  = readl((void __iomem *)ZX_UNI_SERDES_RST_REG);
#if !BOARD_IS_ZX279131
	g_pre_snap.idm_cci_0 = readl((void __iomem *)(ZX_IDM_CCI_BASE + 0x00));
	g_pre_snap.idm_cci_4 = readl((void __iomem *)(ZX_IDM_CCI_BASE + 0x04));
#endif
	g_pre_snap.gpio0_strapped_low = ((g_pre_snap.gpio_di[0] & 0x1U) == 0U);
	g_pre_snap.valid = true;
}

void zwrt_sync_net_ip_vars(const char *ip_s, const char *srv_s)
{
	if (ip_s && *ip_s) {
		env_set("ipaddr", ip_s);
		net_ip = string_to_ip(ip_s);
	}
	if (!env_get("netmask"))
		env_set("netmask", "255.255.255.0");
	net_netmask = string_to_ip(env_get("netmask") ?: "255.255.255.0");
	if (srv_s && *srv_s) {
		env_set("serverip", srv_s);
		net_server_ip = string_to_ip(srv_s);
	} else if (env_get("serverip")) {
		net_server_ip = string_to_ip(env_get("serverip"));
	}
}

noinline int zx_gpio_get_value(unsigned int gpio)
{
	ulong bank = ZX_GPIO_BASE + ((ulong)(gpio >> 4) << 6);
	u16 val = readw((void __iomem *)(bank + 0x14));

	return (val >> (gpio & 0xf)) & 1;
}

static void zx_gpio_set_input(unsigned int gpio)
{
	ulong bank = ZX_GPIO_BASE + ((ulong)(gpio >> 4) << 6);

	if (gpio < 80U && zx_pinctrl_mux_gpio(gpio) == 0)
		writew(readw((void __iomem *)bank) & ~BIT(gpio & 0xf), (void __iomem *)bank);
}

noinline void zx_gpio_set_output(unsigned int gpio, int value)
{
	ulong bank = ZX_GPIO_BASE + ((ulong)(gpio >> 4) << 6);
	u16 mask = BIT(gpio & 0xf);

	if (gpio >= 80U || zx_pinctrl_mux_gpio(gpio) != 0)
		return;
	writew(mask, (void __iomem *)(bank + (value ? 0x18 : 0x1c)));
	writew(readw((void __iomem *)bank) | mask, (void __iomem *)bank);
}

/* --- Per-Board Pad-Cfg, Dual LED Engine (SR vs Direct GPIO) & PHY_RST --- */
#if BOARD_PAD_CFG_COUNT > 0
static const struct zwrt_pad_cfg g_board_pad_cfgs[BOARD_PAD_CFG_COUNT] = {
	BOARD_PAD_CFG_ITEMS
};
#endif

#if BOARD_LED_IS_SR
#if BOARD_SR_HAS_MAP
static const s8 g_sr_role_bits[ZX_LED_ROLE_COUNT] = { BOARD_SR_ROLE_BITS };
#endif
#if BOARD_SR_NAMED_COUNT > 0
static const struct zwrt_sr_led_desc g_sr_named_leds[BOARD_SR_NAMED_COUNT] = {
	BOARD_SR_NAMED_ITEMS
};
#endif
static u16  g_sr_led_mask;
static bool g_sr_led_inited;

static void zx_led_sr_flush(void)
{
	unsigned int i;

	zx_gpio_set_output(BOARD_SR_LATCH_GPIO, 0);
	for (i = 0; i < BOARD_SR_NUM_LEDS; i++) {
		zx_gpio_set_output(BOARD_SR_DATA_GPIO, (~(g_sr_led_mask >> i)) & 1);
		zx_gpio_set_output(BOARD_SR_CLK_GPIO, 0);
		zx_gpio_set_output(BOARD_SR_CLK_GPIO, 1);
	}
	zx_gpio_set_output(BOARD_SR_LATCH_GPIO, 1);
}

noinline void zx_led_sr_set(unsigned int bit_idx, bool on)
{
	u16 next;

	if (bit_idx >= BOARD_SR_NUM_LEDS)
		return;
	next = on ? (g_sr_led_mask | BIT(bit_idx)) : (g_sr_led_mask & ~BIT(bit_idx));
	if (g_sr_led_inited && next == g_sr_led_mask)
		return;
	g_sr_led_mask   = next;
	g_sr_led_inited = true;
	zx_led_sr_flush();
}

void zx_led_sr_clear_all(void)
{
	g_sr_led_mask   = 0;
	g_sr_led_inited = true;
	zx_led_sr_flush();
}
#else
#if BOARD_GPIO_LED_COUNT > 0
static const struct zwrt_gpio_led_desc g_gpio_leds[BOARD_GPIO_LED_COUNT] = {
	BOARD_GPIO_LED_ITEMS
};
static u16 g_gpio_led_on_mask;
#endif
void zx_led_sr_set(unsigned int bit_idx, bool on) { (void)bit_idx; (void)on; }
void zx_led_sr_clear_all(void) { }
#endif

noinline bool zx_board_led_set_role(enum zx_led_role role, bool on)
{
	bool hit = false;

	if ((unsigned int)role >= ZX_LED_ROLE_COUNT)
		return false;
#if BOARD_LED_IS_SR
#if BOARD_SR_HAS_MAP
	if (g_sr_role_bits[role] >= 0) {
		zx_led_sr_set((unsigned int)g_sr_role_bits[role], on);
		hit = true;
	}
#endif
#elif BOARD_GPIO_LED_COUNT > 0
	{
		unsigned int i;
		for (i = 0; i < BOARD_GPIO_LED_COUNT; i++) {
			if (g_gpio_leds[i].role == (s8)role) {
				int lvl = g_gpio_leds[i].active_low ? (on ? 0 : 1) : (on ? 1 : 0);
				zx_gpio_set_output(g_gpio_leds[i].gpio, lvl);
				if (on)
					g_gpio_led_on_mask |= BIT(i);
				else
					g_gpio_led_on_mask &= ~BIT(i);
				hit = true;
			}
		}
	}
#endif
	return hit;
}

void zx_board_leds_clear_all(void)
{
#if BOARD_LED_IS_SR
	zx_led_sr_clear_all();
#else
#if BOARD_GPIO_LED_COUNT > 0
	unsigned int i;
	for (i = 0; i < BOARD_GPIO_LED_COUNT; i++) {
		bool on = (g_gpio_leds[i].default_on != 0);
		int lvl = g_gpio_leds[i].active_low ? (on ? 0 : 1) : (on ? 1 : 0);
		zx_gpio_set_output(g_gpio_leds[i].gpio, lvl);
		if (on)
			g_gpio_led_on_mask |= BIT(i);
		else
			g_gpio_led_on_mask &= ~BIT(i);
	}
#endif
#endif
}

#if !BOARD_IS_GENERIC_PROBE
static void zx_board_apply_pinctrl_and_phy_release(void)
{
#if BOARD_PAD_CFG_COUNT > 0
	unsigned int i;
	for (i = 0; i < BOARD_PAD_CFG_COUNT; i++)
		writel(g_board_pad_cfgs[i].value,
		       (void __iomem *)(ZX_PINCTRL_BASE + g_board_pad_cfgs[i].offset));
#endif
#if BOARD_EXT_PHY_MDIO_BUS == 1U
	/* External PHY is on MDIO1; keep MDIO0 internal-only so floating p2-10/p2-11
	 * pads cannot corrupt on-chip GEPHYs 0x0b..0x0d (matches zx279133-star-sg350h.dts).
	 */
	zx_pinctrl_mux_mdio1();
#else
	zx_pinctrl_mux_mdio0();
#endif
#if BOARD_PHY_RST_GPIO >= 0
	(void)zx_pinctrl_mux_gpio((unsigned int)BOARD_PHY_RST_GPIO);
	{
		int deassert_val = BOARD_PHY_RST_ACTIVE_LOW ? 1 : 0;
		if (zx_gpio_get_value((unsigned int)BOARD_PHY_RST_GPIO) != deassert_val) {
			zx_gpio_set_output((unsigned int)BOARD_PHY_RST_GPIO, deassert_val);
			g_phy_rst_just_released = true;
		}
	}
#endif
#if BOARD_LAN1_MUX_OE_GPIO >= 0
	/* Enable SerDes differential mux (e.g. G100 TI HD3SS3212 OE_N = LOW) */
	zx_gpio_set_output((unsigned int)BOARD_LAN1_MUX_OE_GPIO, 0);
#endif
#if BOARD_LAN1_MUX_SEL_GPIO >= 0
	/* Route shared SerDes lane to external 2.5G RJ45 PHY (SEL = 0 on G100) */
	zx_gpio_set_output((unsigned int)BOARD_LAN1_MUX_SEL_GPIO, BOARD_LAN1_MUX_SEL_VAL);
#endif
}
#endif

/* --- Buttons & Stock Stage-2 FDT Discovery --- */
#if BOARD_KEY_COUNT > 0
static const struct zwrt_key_desc g_board_keys[BOARD_KEY_COUNT] = {
	BOARD_KEY_ITEMS
};
#endif

static bool zwrt_check_fdt_cand(ulong addr)
{
	const void *fdt = (const void *)addr;
	u32 sz;

	if (addr + 64UL > BOARD_SECMON_START)
		return false;
	if (*(const u32 *)addr != cpu_to_be32(FDT_MAGIC))
		return false;
	if (gd && gd->fdt_blob && addr == (ulong)gd->fdt_blob)
		return false;
	sz = fdt_totalsize(fdt);
	return sz >= 2048U && sz <= 0x40000U && (addr + sz) <= BOARD_SECMON_START &&
	       fdt_check_header(fdt) == 0;
}

#define ZWRT_MAX_RUNTIME_KEYS 6U
static struct zwrt_key_desc g_runtime_keys[ZWRT_MAX_RUNTIME_KEYS];
static u32 g_runtime_key_cnt;
static const char *g_boot_held_key_name = "reset";

static int probe_fdt_resolve_gpio(const void *fdt, const fdt32_t *gp, int glen, u32 *al_out)
{
	int boff, rlen = 0, ci;
	const fdt32_t *rp;
	u32 reg_lo = 0;

	if (!gp || glen < 12)
		return -1;
	boff = fdt_node_offset_by_phandle(fdt, fdt32_to_cpu(gp[0]));
	if (boff < 0)
		return -1;
	rp = fdt_getprop(fdt, boff, "reg", &rlen);
	if (!rp || rlen < 4)
		return -1;
	for (ci = 0; ci < rlen / 4; ci++) {
		u32 cell = fdt32_to_cpu(rp[ci]);
		if ((cell & 0xfffffe00U) == 0x10d10000U) {
			reg_lo = cell;
			break;
		}
	}
	if (!reg_lo)
		return -1;
	if (al_out)
		*al_out = fdt32_to_cpu(gp[2]) & 1U;
	return (int)((((reg_lo - 0x10d10000U) >> 6) * 16U) + fdt32_to_cpu(gp[1]));
}

/* Zero-relocation flat NUL-delimited ASCII case-insensitive substring matcher */
static bool zwrt_ci_match_any(const char *hay, const char *kw_nul_list)
{
	const char *kw;

	if (!hay || !*hay)
		return false;
	for (kw = kw_nul_list; *kw; kw += strlen(kw) + 1) {
		const char *h;
		for (h = hay; *h; h++) {
			size_t k = 0;
			while (kw[k] && h[k] && (((u8)h[k] | 0x20U) == (u8)kw[k]))
				k++;
			if (!kw[k])
				return true;
		}
	}
	return false;
}

static bool zwrt_is_button_key_name(const char *s)
{
	return zwrt_ci_match_any(s, "reset\0restore\0wps\0wlan\0wifi\0led\0btn\0key\0");
}

static inline bool zwrt_gpio0_key_blocked(void)
{
#if BOARD_LED_IS_SR || BOARD_IS_GENERIC_PROBE || (BOARD_RESET_KEY_GPIO > 0)
	return g_pre_snap.gpio0_strapped_low;
#else
	return false;
#endif
}

static void zwrt_register_runtime_key(const char *nm, unsigned int gpio, bool active_low)
{
	u32 i;

#if BOARD_RECOVERY_RESET_ONLY
	/* Board profile explicitly limits recovery polling to reset/restore keys
	 * (e.g. WPS GPIO floats/straps low at boot in both DTS and stock FDT).
	 */
	if (!zwrt_ci_match_any(nm, "reset\0restore\0"))
		return;
#endif
	if (gpio >= 80U || (gpio == 0U && zwrt_gpio0_key_blocked()))
		return;
	if (zx_pinctrl_mux_gpio(gpio) != 0)
		return;
	zx_gpio_set_input(gpio);
	udelay(20);
	for (i = 0; i < g_runtime_key_cnt; i++) {
		if (g_runtime_keys[i].gpio == (u8)gpio)
			return;
	}
	if (g_runtime_key_cnt < ZWRT_MAX_RUNTIME_KEYS) {
		strlcpy(g_runtime_keys[g_runtime_key_cnt].name,
			(nm && *nm) ? nm : "key", sizeof(g_runtime_keys[0].name));
		g_runtime_keys[g_runtime_key_cnt].gpio       = (u8)gpio;
		g_runtime_keys[g_runtime_key_cnt].active_low = active_low ? 1U : 0U;
		g_runtime_key_cnt++;
	}
}

static void zwrt_discover_stock_fdt(void)
{
	ulong addr;
	int koff, sub;

	if (g_fdt_scanned)
		return;
	g_fdt_scanned = true;
	g_runtime_key_cnt = 0;

	g_key_gpio       = BOARD_RESET_KEY_GPIO;
	g_key_active_low = (BOARD_RESET_KEY_ACT_LOW != 0);
	g_key_from_fdt   = false;
	if (g_key_gpio == 0 && zwrt_gpio0_key_blocked())
		g_key_gpio = -1;

#if BOARD_KEY_COUNT > 0
	{
		unsigned int i;
		for (i = 0; i < BOARD_KEY_COUNT; i++)
			zwrt_register_runtime_key(g_board_keys[i].name, g_board_keys[i].gpio,
						  g_board_keys[i].active_low != 0);
	}
#endif
	if (g_key_gpio >= 0)
		zwrt_register_runtime_key("reset", (unsigned int)g_key_gpio, g_key_active_low);

	if (BOARD_DRAM_TOP == 0xa0000000UL && zwrt_check_fdt_cand(0x9ee4fc30UL)) {
		g_stock_fdt = (const void *)0x9ee4fc30UL;
	} else {
		for (addr = BOARD_DRAM_TOP_RSV; addr + 0x1000UL <= BOARD_SECMON_START; addr += 4UL) {
			if (zwrt_check_fdt_cand(addr)) {
				g_stock_fdt = (const void *)addr;
				break;
			}
		}
		if (!g_stock_fdt && current_el() == 3) {
			for (addr = BOARD_SECMON_START; addr + 0x1000UL <= BOARD_DRAM_TOP; addr += 4UL) {
				if (zwrt_check_fdt_cand(addr)) {
					g_stock_fdt = (const void *)addr;
					break;
				}
			}
		}
		if (!g_stock_fdt) {
			for (addr = BOARD_DRAM_TOP - 0x04000000UL;
			     addr + 0x1000UL <= BOARD_DRAM_TOP_RSV; addr += 4UL) {
				if (zwrt_check_fdt_cand(addr)) {
					g_stock_fdt = (const void *)addr;
					break;
				}
			}
		}
	}

	if (g_stock_fdt) {
		koff = fdt_path_offset(g_stock_fdt, "/keys");
		if (koff < 0)
			koff = fdt_node_offset_by_compatible(g_stock_fdt, -1, "gpio-keys");
		if (koff >= 0) {
			for (sub = fdt_first_subnode(g_stock_fdt, koff);
			     sub >= 0;
			     sub = fdt_next_subnode(g_stock_fdt, sub)) {
				int glen = 0, g_res;
				u32 al_u = 1U;
				const char *nm = fdt_get_name(g_stock_fdt, sub, NULL) ?: "";
				const char *lbl = fdt_getprop(g_stock_fdt, sub, "label", NULL);
				const char *knm = (lbl && *lbl) ? lbl : nm;
				const fdt32_t *gp = fdt_getprop(g_stock_fdt, sub, "gpios", &glen);

				if (!zwrt_is_button_key_name(nm) && !zwrt_is_button_key_name(lbl))
					continue;
				g_res = probe_fdt_resolve_gpio(g_stock_fdt, gp, glen, &al_u);
				if (g_res >= 0) {
					u32 g = (u32)g_res;
					bool al = (al_u != 0U);
					zwrt_register_runtime_key(knm, g, al);
					if ((g_key_gpio < 0 || zwrt_ci_match_any(knm, "reset\0restore\0")) &&
					    g < 80U && !(g == 0U && zwrt_gpio0_key_blocked())) {
						g_key_gpio       = g_res;
						g_key_active_low = al;
						g_key_from_fdt   = true;
					}
				}
			}
		}
	}
}

/* Pin-free multi-button recovery poll: checks reset, wps, and wlan buttons with 15 ms debounce */
bool zwrt_poll_recovery_key(const char **name_out)
{
	u32 i;

	zwrt_discover_stock_fdt();
	for (i = 0; i < g_runtime_key_cnt; i++) {
		int act = g_runtime_keys[i].active_low ? 0 : 1;
		if (zx_gpio_get_value(g_runtime_keys[i].gpio) == act) {
			mdelay(15);
			if (zx_gpio_get_value(g_runtime_keys[i].gpio) == act) {
				if (name_out)
					*name_out = g_runtime_keys[i].name;
				return true;
			}
		}
	}
	return false;
}

noinline const char *zwrt_keys_status_str(void)
{
	static char kbuf[64];
	u32 i;
	int pos = 0;

	zwrt_discover_stock_fdt();
	if (!g_runtime_key_cnt)
		return "none-mapped";
	for (i = 0; i < g_runtime_key_cnt; i++) {
		int act = g_runtime_keys[i].active_low ? 0 : 1;
		if (zx_gpio_get_value(g_runtime_keys[i].gpio) == act)
			pos += snprintf(kbuf + pos, sizeof(kbuf) - (size_t)pos, "%s%s:PRESSED",
					pos ? " " : "", g_runtime_keys[i].name);
	}
	return pos ? kbuf : "released";
}

void zwrt_set_los_failsafe_led(bool on)
{
#if !BOARD_IS_GENERIC_PROBE
	if (!zx_board_led_set_role(ZX_LED_LOS, on))
		(void)zx_board_led_set_role(ZX_LED_PON, on);
#else
	(void)on;
#endif
}

/* Rapid 80 ms red LOS (+ WPS/PON fallback) fast-blink cue telling user to release button */
void zwrt_blink_recovery_cue(void)
{
#if !BOARD_IS_GENERIC_PROBE
	int step;
	for (step = 0; step < 6; step++) {
		bool on = ((step & 1) == 0);
		zx_board_led_set_role(ZX_LED_LOS, on);
		zx_board_led_set_role(ZX_LED_WPS, on);
		zx_board_led_set_role(ZX_LED_PON, !on);
		zx_wdt_pet_all();
		mdelay(80);
	}
	zx_board_led_set_role(ZX_LED_PON, false);
	zx_board_led_set_role(ZX_LED_LOS, true);
	zx_board_led_set_role(ZX_LED_WPS, true);
#endif
}

noinline void zx_wdt_pet_all(void)
{
	ulong addr;

	for (addr = ZX_WDT0_BASE; addr < ZX_WDT0_BASE + 0x4000UL; addr += 0x1000UL) {
		if (readl((void __iomem *)(addr + 0x1c)) & BIT(0)) {
			u32 v = (readl((void __iomem *)(addr + 0x18)) ^ 0x3cU) | 0x12340000U;
			writel(v, (void __iomem *)(addr + 0x18));
		}
	}
}

void reset_cpu(void)
{
	int t;
	u32 rst_mask = readl((void __iomem *)ZX_WDT_RESET_MASK_REG);

	writel(rst_mask & ~0x10U, (void __iomem *)ZX_WDT_RESET_MASK_REG);
	writel(0x12340000U, (void __iomem *)(ZX_WDT0_BASE + 0x1c));
	writel(0x12341f00U, (void __iomem *)(ZX_WDT0_BASE + 0x04));
	writel(0x12340001U, (void __iomem *)(ZX_WDT0_BASE + 0x08));
	writel((readl((void __iomem *)(ZX_WDT0_BASE + 0x18)) ^ 0x3cU) | 0x12340000U,
	       (void __iomem *)(ZX_WDT0_BASE + 0x18));

	for (t = 10000; t > 0; t--) {
		if (readl((void __iomem *)(ZX_WDT0_BASE + 0x10)) & BIT(1))
			break;
		udelay(1);
	}
	writel(0x12340001U, (void __iomem *)(ZX_WDT0_BASE + 0x1c));
	dsb();
	udelay(100000);
	writel(1, (void __iomem *)ZX_WDT_RESET_FALLBACK);
	for (;;)
		wfi();
}

int print_cpuinfo(void)
{
	printf("CPU:   ZTE " BOARD_SOC_NAME " (Cortex-A53, running at EL%u, entry EL%u)\n",
	       current_el(), g_entry_el);
	return 0;
}

int dram_init(void)
{
	gd->ram_size = 0x1e000000UL;
	return 0;
}

int dram_init_banksize(void)
{
#if defined(U_BOOT_VERSION_NUM) && (U_BOOT_VERSION_NUM >= 2026)
	gd->dram[0].start = 0x80000000UL;
	gd->dram[0].size  = 0x1e000000UL;
#else
	gd->bd->bi_dram[0].start = 0x80000000UL;
	gd->bd->bi_dram[0].size  = 0x1e000000UL;
#endif
	return 0;
}

int board_init(void)
{
	zwrt_capture_pre_snap();
#if BOARD_IS_GENERIC_PROBE
	/* Generic unknown-PCB probe: zero blind GPIO/MDIO pinmux driving — preserve
	 * stock Stage-2 pinmux so MDIO1/pure-1G boards keep internal MDIO0 GEPHYs
	 * healthy and MDIO0 boards keep p2-0/p2-1 GPIO LEDs/buttons untouched.
	 */
#else
	/* Production & Per-Board PROBE-RO: apply DTS pad-cfg, release PHY_RST & init LEDs */
	zx_board_apply_pinctrl_and_phy_release();
	zx_board_leds_clear_all();
#endif
	return 0;
}

static const char *boot_mode_str(u32 mode)
{
	switch (mode) {
	case 1: return "reset-key";
	case 2: return "httpd-auto";
	case 3: return "auto-directboot";
	default: return "manual";
	}
}

int board_late_init(void)
{
	char ip_buf[20], srv_buf[20];
	u8 oct3 = 1U;

#ifdef CONFIG_CONSOLE_RECORD
	if (!gd->console_out.start)
		console_record_init();
	console_record_reset();
	gd->flags &= ~(GD_FLG_RECORD | GD_FLG_RECORD_OVF);
#endif

	zwrt_discover_stock_fdt();
	if (g_boot_mode == 3U || g_boot_mode == 4U)
		g_boot_mode = zwrt_poll_recovery_key(&g_boot_held_key_name) ? 1U : 3U;

	printf(BOARD_BANNER_NAME " (" PLAIN_VERSION ", " U_BOOT_DATE " " U_BOOT_TIME " " U_BOOT_TZ ", EL%u, mode=%s)\n",
	       current_el(), boot_mode_str(g_boot_mode));

	zx_wdt_pet_all();
	zx_spifc_init();
	(void)zwrt_psci_is_ready();
	zx_eth_leds_init();

#if defined(BOARD_FAILSAFE_IP) && defined(BOARD_FAILSAFE_SERVER_IP)
	snprintf(ip_buf, sizeof(ip_buf), "%s", BOARD_FAILSAFE_IP);
	snprintf(srv_buf, sizeof(srv_buf), "%s", BOARD_FAILSAFE_SERVER_IP);
	(void)oct3;
#else
	if (g_ip_cfg.ip[0] == 192 && g_ip_cfg.ip[1] == 168 &&
	    g_ip_cfg.ip[2] <= 254 && g_ip_cfg.ip[3] == 1)
		oct3 = g_ip_cfg.ip[2];
	snprintf(ip_buf, sizeof(ip_buf), "192.168.%u.1", oct3);
	snprintf(srv_buf, sizeof(srv_buf), "192.168.%u.100", oct3);
#endif
	zwrt_sync_net_ip_vars(ip_buf, srv_buf);

	if (!env_get("dnsd_domain"))
		env_set("dnsd_domain", "failsafe.lan");

#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
#if BOARD_IS_ZX279131
	/* Stage-1 T60G bring-up: MDIO/link probe is live, PP/SW packet DMA is not
	 * ported yet, so keep the serial CLI instead of starting a dead httpd. */
	printf("PROBE-RO [T60G stage-1]: 100%% Flash-Write-Locked | serial CLI only (PP/SW TX/RX not yet ported)\n");
	zwbm_set_reason("probe_ro_serial_cli");
	env_set("bootdelay", "-2");
	env_set("bootcmd", NULL);
#else
#if BOARD_IS_GENERIC_PROBE
	printf("PROBE-RO [generic-unknown-pcb]: 100%% Flash-Write-Locked | AUTO-START: HTTP+DHCP+Telnet+DNS (:80/:67/:23/:53)\n");
#else
	printf("PROBE-RO [per-board " BOARD_SLUG "]: 100%% Flash-Write-Locked | AUTO-START: HTTP+DHCP+Telnet+DNS+2.5G/1G\n");
#endif
	if (!BOARD_IS_GENERIC_PROBE && g_boot_mode == 1) {
		zwbm_set_reason("probe_ro_button");
		zwrt_blink_recovery_cue();
	} else if (g_boot_mode == 2) {
		zwbm_set_reason("probe_ro_httpd_arg");
	} else {
		zwbm_set_reason("probe_ro_auto_all_services");
	}
	env_set("bootdelay", "-2");
	env_set("bootcmd", "httpd");
#endif
#else
	if (g_boot_mode == 1) {
		char rbuf[32];
		snprintf(rbuf, sizeof(rbuf), "button_%s", g_boot_held_key_name ?: "key");
		zwbm_set_reason(rbuf);
		printf(BOARD_SLUG ": [%s] button held -> blinking LOS/WPS release cue & launching `httpd`\n",
		       g_boot_held_key_name ?: "key");
		zwrt_blink_recovery_cue();
		env_set("bootcmd", "httpd");
	} else if (g_boot_mode == 2) {
		zwbm_set_reason("forced_httpd_arg");
		printf(BOARD_SLUG ": `httpd` arg -> launching background `httpd`\n");
		env_set("bootcmd", "httpd");
	} else if (g_boot_mode == 3) {
		printf(BOARD_SLUG ": auto-directboot -> `zwrtboot auto` (5s LOS red blink + key/:37541/UART)\n");
		env_set("bootcmd", "zwrtboot auto");
	} else {
		zwbm_set_reason("manual_shell");
		env_set("bootcmd", NULL);
	}
#endif
	return 0;
}

static int do_zwrtled(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	(void)cmdtp;
	(void)flag;

#if BOARD_LED_IS_SR
	if (argc >= 3) {
		unsigned int bit = BOARD_SR_NUM_LEDS;
		const char *act = argv[2];
		if (argc >= 4 && !strcmp(argv[1], "bit")) {
			bit = (unsigned int)simple_strtoul(argv[2], NULL, 10);
			act = argv[3];
		} else {
#if BOARD_SR_NAMED_COUNT > 0
			unsigned int i;
			for (i = 0; i < BOARD_SR_NAMED_COUNT; i++)
				if (!strcmp(argv[1], g_sr_named_leds[i].name))
					bit = g_sr_named_leds[i].bit;
#endif
		}
		if (bit >= BOARD_SR_NUM_LEDS)
			return CMD_RET_USAGE;
		if (!strcmp(act, "on"))
			zx_led_sr_set(bit, true);
		else if (!strcmp(act, "off"))
			zx_led_sr_set(bit, false);
		else if (!strcmp(act, "toggle"))
			zx_led_sr_set(bit, !(g_sr_led_mask & BIT(bit)));
		else
			return CMD_RET_USAGE;
		printf("LED %s (SR bit %u) -> %s\n", argv[1], bit,
		       (g_sr_led_mask & BIT(bit)) ? "ON" : "OFF");
		return CMD_RET_SUCCESS;
	}
#else
#if BOARD_GPIO_LED_COUNT > 0
	if (argc >= 3) {
		unsigned int i;
		for (i = 0; i < BOARD_GPIO_LED_COUNT; i++) {
			if (!strcmp(argv[1], g_gpio_leds[i].name)) {
				bool cur = !!(g_gpio_led_on_mask & BIT(i));
				bool next = !strcmp(argv[2], "on") ? true :
					    (!strcmp(argv[2], "off") ? false :
					     (!strcmp(argv[2], "toggle") ? !cur : cur));
				int lvl = g_gpio_leds[i].active_low ? (next ? 0 : 1) : (next ? 1 : 0);
				zx_gpio_set_output(g_gpio_leds[i].gpio, lvl);
				if (next)
					g_gpio_led_on_mask |= BIT(i);
				else
					g_gpio_led_on_mask &= ~BIT(i);
				printf("LED %s (GPIO %u) -> %s\n", argv[1], g_gpio_leds[i].gpio,
				       next ? "ON" : "OFF");
				return CMD_RET_SUCCESS;
			}
		}
	}
#endif
#endif
	return CMD_RET_USAGE;
}

U_BOOT_CMD(zwrtled, 4, 0, do_zwrtled,
	   "control board LEDs", "<led_name | bit <0..15>> <on|off|toggle>");

static int do_zwrtkey(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	unsigned int b;
	u16 prev_di[5];

	(void)cmdtp;
	(void)flag;
	zwrt_discover_stock_fdt();

	printf(BOARD_BANNER_NAME " Keys (stock_fdt=%p, boot_reset=GPIO %d %s):\n",
	       g_stock_fdt, g_key_gpio, g_key_from_fdt ? "stock-fdt" : "dts-profile");
#if BOARD_KEY_COUNT > 0
	{
		unsigned int i;
		for (i = 0; i < BOARD_KEY_COUNT; i++) {
			unsigned int g = g_board_keys[i].gpio;
			int raw = zx_gpio_get_value(g);
			bool pressed = g_board_keys[i].active_low ? (raw == 0) : (raw != 0);
			printf("  %-6s (GPIO %2u B%u.%-2u): raw=%d -> %s\n",
			       g_board_keys[i].name, g, g >> 4, g & 0xf,
			       raw, pressed ? "PRESSED" : "released");
		}
	}
#else
	if (g_key_gpio >= 0) {
		int raw = zx_gpio_get_value((unsigned int)g_key_gpio);
		bool pressed = g_key_active_low ? (raw == 0) : (raw != 0);
		printf("  reset  (GPIO %2d): raw=%d -> %s\n",
		       g_key_gpio, raw, pressed ? "PRESSED" : "released");
	} else {
		printf("  (no key in %s; run zwrtkey watch)\n",
		       BOARD_DTS_SOURCE);
	}
#endif
	printf("  Banks[0..4] DI/DIR:");
	for (b = 0; b < 5; b++) {
		ulong base = ZX_GPIO_BASE + ((ulong)b << 6);
		prev_di[b] = readw((void __iomem *)(base + 0x14));
		printf(" B%u=%04x/%04x", b, prev_di[b], readw((void __iomem *)base));
	}
	printf("\n");

	if (argc >= 2 && !strcmp(argv[1], "watch")) {
		ulong start = get_timer(0);
		printf("  Watching GPIO 0..79 (8s, Ctrl-C exit)...\n");
		while (get_timer(start) < 8000UL && !ctrlc()) {
			zx_wdt_pet_all();
			for (b = 0; b < 5; b++) {
				ulong base = ZX_GPIO_BASE + ((ulong)b << 6);
				u16 cur = readw((void __iomem *)(base + 0x14));
				u16 diff = cur ^ prev_di[b];
				if (diff) {
					unsigned int bit;
					for (bit = 0; bit < 16U; bit++) {
						if (diff & BIT(bit)) {
							unsigned int g = b * 16U + bit;
							int nv = (cur >> bit) & 1;
							printf("  [+%4lums] GPIO %2u (B%u.%u): %d->%d\n",
							       get_timer(start), g, b, bit, nv ^ 1, nv);
						}
					}
					prev_di[b] = cur;
				}
			}
			mdelay(10);
		}
	}
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(zwrtkey, 2, 0, do_zwrtkey,
	   "read/watch GPIO buttons", "[watch]");

/* --- Compact Base-16 `md` / `mw` (zero .rela.dyn overhead) --- */
static unsigned int zwrt_cmd_w(const char *cmd)
{
	const char *d = strchr(cmd, '.');
	return (!d) ? 4U : (d[1] == 'b' ? 1U : (d[1] == 'w' ? 2U : 4U));
}

static int do_zwrt_md(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	unsigned int w = zwrt_cmd_w(argv[0]);
	ulong addr, cnt;

	(void)cmdtp; (void)flag;
	if (argc < 2)
		return CMD_RET_USAGE;
	addr = hextoul(argv[1], NULL);
	cnt  = (argc >= 3) ? hextoul(argv[2], NULL) : (64UL / w);
	if (!cnt)
		cnt = 1UL;
	while (cnt > 0 && !ctrlc()) {
		ulong items = min_t(ulong, cnt, 16UL / w), i;
		printf("%08lx:", addr);
		for (i = 0; i < items; i++) {
			ulong p = addr + i * w;
			if (w == 1U)
				printf(" %02x", readb((const void __iomem *)p));
			else if (w == 2U)
				printf(" %04x", readw((const void __iomem *)p));
			else
				printf(" %08x", readl((const void __iomem *)p));
		}
		putc('\n');
		addr += items * w;
		cnt  -= items;
	}
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(md, 3, 1, do_zwrt_md, "memory display [.b, .w, .l]", "addr [count]");

#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
static int do_zwrt_mw(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	unsigned int w = zwrt_cmd_w(argv[0]);
	ulong addr, cnt;
	u32 val;

	(void)cmdtp; (void)flag;
	if (argc < 3)
		return CMD_RET_USAGE;
	addr = hextoul(argv[1], NULL);
	val  = (u32)hextoul(argv[2], NULL);
	cnt  = (argc >= 4) ? hextoul(argv[3], NULL) : 1UL;
	while (cnt-- > 0) {
		if (w == 1U)
			writeb((u8)val, (void __iomem *)addr);
		else if (w == 2U)
			writew((u16)val, (void __iomem *)addr);
		else
			writel(val, (void __iomem *)addr);
		addr += w;
	}
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(mw, 4, 0, do_zwrt_mw, "memory write [.b, .w, .l]", "addr val [count]");
#endif

/* --- `zwrtprobe` v1: Table-Driven Zero-Relocation CRC32-Sealed TTL Harvester --- */
struct zwrt_probe_ctx {
	u32 crc;
	u32 lines;
};

static noinline void probe_line(struct zwrt_probe_ctx *ctx, const char *fmt, ...)
{
	char buf[300];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf) - 2, fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if ((size_t)n >= sizeof(buf) - 2)
		n = (int)(sizeof(buf) - 3);
	buf[n++] = '\n';
	buf[n]   = '\0';
	puts(buf);
	ctx->crc = crc32(ctx->crc, (const u8 *)buf, (u32)n);
	ctx->lines++;
}

static __maybe_unused noinline void probe_mmio_list(struct zwrt_probe_ctx *ctx, const char *tag,
				     ulong base, const u16 *offs, unsigned int n)
{
	char line[260];
	int pos = snprintf(line, sizeof(line), "%s|", tag);
	unsigned int i;

	for (i = 0; i < n && pos < (int)sizeof(line) - 20; i++) {
		pos += snprintf(line + pos, sizeof(line) - (size_t)pos, "%sr%02x=0x%08x",
				i ? " " : "", offs[i],
				readl((const void __iomem *)(base + offs[i])));
	}
	probe_line(ctx, "%s", line);
}

#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
static void probe_clean_str(char *dst, size_t cap, const char *src)
{
	size_t i = 0;

	if (!cap)
		return;
	while (src && *src && i + 1 < cap) {
		unsigned char c = (unsigned char)*src++;
		dst[i++] = (c >= 0x20U && c < 0x7fU && c != '|' && c != '\r' && c != '\n') ? (char)c : '_';
	}
	while (i > 0 && dst[i - 1] == ' ')
		i--;
	dst[i] = '\0';
}

static bool probe_env_key_allowed(const char *k, size_t klen)
{
	static const char exact[][10] = {
		"bootcmd", "bootargs", "bootdelay", "baudrate", "ethact",
		"mtdids", "mtdparts", "pon_mode", "vid", "ub_boot",
	};
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(exact); i++) {
		if (strlen(exact[i]) == klen && !strncmp(k, exact[i], klen))
			return true;
	}
	return (klen >= 6 && (!strncmp(k, "serdes", 6) || !strncmp(k, "board_", 6)));
}

static void probe_dump_mtd1_and_env(struct zwrt_probe_ctx *ctx)
{
	u8 *buf = (u8 *)ZWRT_DUMP_SCRATCH_ADDR;
	u32 s1_len = 0, s2_off = 0, s2_len = 0, s2_end = 0, sa_mg = 0, sb_mg = 0;
	char s1_m[5] = "none", s2_m[5] = "none";
	bool env_ok = false;
	u32 env_crc = 0, cand;

	if (!zx_nand_read_skip_bad(0x000000U, 0x20000U, buf, 64U) &&
	    (!memcmp(buf + 0x10, "133s", 4) || !memcmp(buf + 0x10, "132s", 4))) {
		memcpy(s1_m, buf + 0x10, 4);
		s1_m[4] = '\0';
		memcpy(&s1_len, buf + 0x14, 4);
	}
	for (cand = 0x20000U; cand <= 0x40000U; cand += 0x20000U) {
		if (!zx_nand_read_skip_bad(cand, 0x20000U, buf, 64U) &&
		    (!memcmp(buf + 0x10, "133s", 4) || !memcmp(buf + 0x10, "132s", 4))) {
			s2_off = cand;
			memcpy(s2_m, buf + 0x10, 4);
			s2_m[4] = '\0';
			memcpy(&s2_len, buf + 0x14, 4);
			s2_end = cand + 0x200U + s2_len;
			break;
		}
	}
#if BOARD_MTD1_SIZE == 0x00200000U
	if (!s2_off) {
		s2_off = 0x20000U;
		memcpy(s2_m, "raw2", 5);
	}
#endif
	if (!zx_nand_read_skip_bad(UBOOT_SLOT_A_OFF, 0x20000U, buf, 32U))
		sa_mg = be32_to_cpu(*(const __be32 *)buf);
	if (!zx_nand_read_skip_bad(UBOOT_SLOT_B_OFF, 0x20000U, buf, 32U))
		sb_mg = be32_to_cpu(*(const __be32 *)buf);

	if (!zx_nand_read_skip_bad(UBOOT_STOCK_ENV_OFF, UBOOT_STOCK_ENV_SIZE, buf, UBOOT_STOCK_ENV_SIZE)) {
		u32 scrc;
		memcpy(&scrc, buf, 4);
		if (crc32(0, buf + 4, UBOOT_STOCK_ENV_SIZE - 4U) == scrc ||
		    crc32(0, buf + 4, 0x10000U - 4U) == scrc) {
			env_ok  = true;
			env_crc = scrc;
		}
	}
	probe_line(ctx, "MTD1|s1=%s s1_len=0x%x s2_off=0x%x s2=%s s2_end=0x%x slot_a=0x%08x slot_b=0x%08x env_off=0x%x env_ok=%u env_crc=0x%08x",
		   s1_m, s1_len, s2_off, s2_m, s2_end, sa_mg, sb_mg,
		   UBOOT_STOCK_ENV_OFF, env_ok ? 1U : 0U, env_crc);

	if (env_ok) {
		const char *p = (const char *)(buf + 4);
		const char *end = (const char *)(buf + UBOOT_STOCK_ENV_SIZE);
		while (p < end && *p && (u8)*p != 0xffU) {
			size_t sl = strnlen(p, (size_t)(end - p));
			const char *eq = memchr(p, '=', sl);
			if (eq) {
				size_t kl = (size_t)(eq - p);
				if (probe_env_key_allowed(p, kl)) {
					char kbuf[32], vbuf[180];
					size_t ckl = min_t(size_t, kl, sizeof(kbuf) - 1);
					memcpy(kbuf, p, ckl);
					kbuf[ckl] = '\0';
					probe_clean_str(vbuf, sizeof(vbuf), eq + 1);
					probe_line(ctx, "ENV|key=%s val=%s", kbuf, vbuf);
				}
			}
			p += sl + 1;
		}
	}
}

static void probe_dump_stock_fdt(struct zwrt_probe_ctx *ctx)
{
	const void *fdt = g_stock_fdt;
	char mbuf[80] = "none", cbuf[96] = "none";
	int off, sub, len = 0, idx = 0;
	const char *s;

	if (!fdt) {
		probe_line(ctx, "STOCK_FDT|present=0 addr=0x0 size=0");
		return;
	}
	s = fdt_getprop(fdt, 0, "model", &len);
	if (s && len > 0)
		probe_clean_str(mbuf, sizeof(mbuf), s);
	s = fdt_getprop(fdt, 0, "compatible", &len);
	if (s && len > 0)
		probe_clean_str(cbuf, sizeof(cbuf), s);
	probe_line(ctx, "STOCK_FDT|present=1 addr=0x%lx size=%u model=%s compat=%s",
		   (ulong)fdt, fdt_totalsize(fdt), mbuf, cbuf);

	off = fdt_path_offset(fdt, "/reserved-memory");
	if (off >= 0) {
		for (sub = fdt_first_subnode(fdt, off); sub >= 0; sub = fdt_next_subnode(fdt, sub)) {
			const fdt32_t *rg = fdt_getprop(fdt, sub, "reg", &len);
			char nbuf[48];
			probe_clean_str(nbuf, sizeof(nbuf), fdt_get_name(fdt, sub, NULL) ?: "rsv");
			if (rg && len >= 16)
				probe_line(ctx, "FDT_RSV|name=%s base=0x%08x size=0x%08x",
					   nbuf, fdt32_to_cpu(rg[1]), fdt32_to_cpu(rg[3]));
			else if (rg && len >= 8)
				probe_line(ctx, "FDT_RSV|name=%s base=0x%08x size=0x%08x",
					   nbuf, fdt32_to_cpu(rg[0]), fdt32_to_cpu(rg[1]));
		}
	}

	off = -1;
	while ((off = fdt_node_offset_by_compatible(fdt, off, "fixed-partitions")) >= 0) {
		for (sub = fdt_first_subnode(fdt, off); sub >= 0; sub = fdt_next_subnode(fdt, sub)) {
			const fdt32_t *rg = fdt_getprop(fdt, sub, "reg", &len);
			const char *lb = fdt_getprop(fdt, sub, "label", NULL) ?: fdt_get_name(fdt, sub, NULL);
			char lbuf[40];
			if (!rg || len < 8)
				continue;
			probe_clean_str(lbuf, sizeof(lbuf), lb ?: "part");
			probe_line(ctx, "FDT_PART|idx=%d off=0x%08x size=0x%08x ro=%u label=%s",
				   idx++, fdt32_to_cpu(rg[len >= 16 ? 1 : 0]),
				   fdt32_to_cpu(rg[len >= 16 ? 3 : 1]),
				   fdt_getprop(fdt, sub, "read-only", NULL) ? 1U : 0U, lbuf);
		}
	}

	off = fdt_path_offset(fdt, "/keys");
	if (off < 0)
		off = fdt_node_offset_by_compatible(fdt, -1, "gpio-keys");
	if (off >= 0) {
		for (sub = fdt_first_subnode(fdt, off); sub >= 0; sub = fdt_next_subnode(fdt, sub)) {
			u32 al = 1;
			const fdt32_t *gp = fdt_getprop(fdt, sub, "gpios", &len);
			int g = probe_fdt_resolve_gpio(fdt, gp, len, &al);
			char nbuf[40];
			if (g >= 0) {
				probe_clean_str(nbuf, sizeof(nbuf), fdt_get_name(fdt, sub, NULL) ?: "key");
				probe_line(ctx, "FDT_KEY|name=%s gpio=%d act_low=%u", nbuf, g, al);
			}
		}
	}

	off = fdt_path_offset(fdt, "/leds");
	if (off < 0)
		off = fdt_node_offset_by_compatible(fdt, -1, "gpio-leds");
	if (off >= 0) {
		for (sub = fdt_first_subnode(fdt, off); sub >= 0; sub = fdt_next_subnode(fdt, sub)) {
			u32 al = 1;
			const fdt32_t *gp = fdt_getprop(fdt, sub, "gpios", &len);
			int g = probe_fdt_resolve_gpio(fdt, gp, len, &al);
			char nbuf[40];
			if (g >= 0) {
				probe_clean_str(nbuf, sizeof(nbuf), fdt_get_name(fdt, sub, NULL) ?: "led");
				probe_line(ctx, "FDT_LED|name=%s gpio=%d act_low=%u", nbuf, g, al);
			}
		}
	}
}

static void probe_psci_cand_emit(const char *src, ulong addr, u32 len,
				 const char *sha_hex, const char *tag, void *priv)
{
	struct zwrt_probe_ctx *ctx = (struct zwrt_probe_ctx *)priv;

	probe_line(ctx, "PSCI_CAND|src=%s off=0x%lx len=0x%x sha256=%s tag=%s",
		   src, addr, len, sha_hex, tag ?: "UNVERIFIED");
}

static void probe_scan_flash_signatures(struct zwrt_probe_ctx *ctx)
{
	static const char sig_names[][16] = {
		"", "STAGE1_SPL", "STAGE2_UBOOT", "LEGACY_UIMAGE", "ZTE_ZXBOOT_HDR",
		"FIT_OR_FDT", "UBI_EC", "SQUASHFS", "JFFS2_FS", "ZWBM_META",
		"ZWPT_PARTS", "TAIL_BBT", "ENV_CAND",
	};
	u8 hdr[64];
	u32 blk, last_kind = 0xffffffffU;

	for (blk = 0; blk < SPINAND_TOTAL_BLKS; blk++) {
		u32 off = blk * SPINAND_BLK_SIZE, be0, le0, kind = 0;
		u8 ecc = 0;

		if ((blk & 63U) == 0U)
			zx_wdt_pet_all();
		if (zx_spifc_block_is_bad(blk)) {
			probe_line(ctx, "FLASH_SIG|blk=%u off=0x%08x sig=BAD_BLOCK", blk, off);
			continue;
		}
		if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK, hdr, 0, sizeof(hdr), &ecc))
			continue;
		be0 = be32_to_cpu(*(const __be32 *)hdr);
		le0 = le32_to_cpu(*(const __le32 *)hdr);

		if (!memcmp(hdr + 0x10, "133s", 4) || !memcmp(hdr + 0x10, "132s", 4))
			kind = (blk == 0) ? 1U : 2U;
		else if (be0 == 0x27051956U)
			kind = 3U;
		else if (be0 == 0x99999999U && be32_to_cpu(*(const __be32 *)(hdr + 4)) == 0x44444444U)
			kind = 4U;
		else if (be0 == 0xd00dfeedU)
			kind = 5U;
		else if (be0 == 0x55424923U)
			kind = 6U;
		else if (!memcmp(hdr, "hsqs", 4))
			kind = 7U;
		else if ((le0 & 0xffffU) == 0x1985U)
			kind = 8U;
		else if (!memcmp(hdr, "ZWBM", 4) || !memcmp(hdr, "G76M", 4))
			kind = 9U;
		else if (!memcmp(hdr, "ZWPT", 4) || !memcmp(hdr, "G76P", 4))
			kind = 10U;
		else if (off >= 0x0ff00000U && (!memcmp(hdr, "Bbt0", 4) || !memcmp(hdr, "1tbB", 4)))
			kind = 11U;
		else if (off >= 0x00260000U && off < 0x00400000U && memchr(hdr + 4, '=', 56))
			kind = 12U;

		if (kind && (kind != last_kind || (kind != 6U && kind != 8U))) {
			probe_line(ctx, "FLASH_SIG|blk=%u off=0x%08x sig=%s w0=0x%08x w4=0x%08x",
				   blk, off, sig_names[kind], be0, be32_to_cpu(*(const __be32 *)(hdr + 16)));
		}
		if (hdr[0] == 0xffU && hdr[1] == 0xffU && hdr[2] == 0xffU && hdr[3] == 0xffU)
			last_kind = 0U;
		else if (kind)
			last_kind = kind;
	}
}
#endif

static int do_zwrtprobe(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	static const u16 mux_offs[]  = { 0x00, 0x04, 0x08, 0x0c, 0x10, 0x14 };
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	static const struct { u8 mmd; u16 reg; } c45_regs[] = {
		{ 1, 0x0000 }, { 1, 0x0001 }, { 7, 0x0000 }, { 7, 0x0001 }, { 7, 0x0013 },
		{ 0x1e, 0x697a }, { 0x1e, 0x7580 }, { 0x1e, 0x7587 },
		{ 0x1e, 0x7589 }, { 0x1e, 0x75b5 }, { 0x1e, 0x75f3 },
		{ 0x1f, 0xa400 }, { 0x1f, 0xa402 }, { 0x1f, 0xa430 }, { 0x1f, 0xa434 },
	};
	static const struct { u8 mmd; u16 reg; } xpcs_regs[] __maybe_unused = {
		{ 3, 0x0000 }, { 3, 0x0001 }, { 3, 0x0007 }, { 3, 0x8005 }, { 3, 0x8010 },
		{ 0x1f, 0x0000 }, { 0x1f, 0x0001 }, { 0x1f, 0x8000 }, { 0x1f, 0x8001 },
	};
	static const u16 pad1_offs[] = { 0x50, 0x54, 0x58, 0x5c, 0x60, 0x64, 0x68, 0x6c };
	static const u16 pad2_offs[] = { 0x70, 0x74, 0x78, 0x7c, 0x80, 0x84, 0x88 };
#if BOARD_IS_ZX279132
	static const u16 sd32_offs[] __maybe_unused = { 0x200, 0x204, 0x224, 0x228, 0x254, 0x258, 0x26c, 0x294, 0x400 };
#else
	static const u16 sd33_offs[] __maybe_unused = { 0x54, 0xc0, 0xc4, 0xcc, 0xd0, 0xd4, 0xe4, 0xec, 0xf0, 0xfc };
#endif
	static const u16 nppt_offs[] __maybe_unused = { 0x00, 0x10, 0x50, 0x80, 0x84, 0x19c, 0x1000, 0x2438, 0x4000, 0xc000, 0xc004, 0xc008 };
	static const u16 idm_offs[]  __maybe_unused = { 0x00, 0x04, 0x08, 0x6c, 0x74, 0x84, 0xa0, 0xac, 0x5c0 };
#endif
	const char *sub = (argc >= 2) ? argv[1] : "";
	bool do_keys = !strcmp(sub, "keys") || !strcmp(sub, "all");
	struct zwrt_probe_ctx ctx = { .crc = 0, .lines = 0 };
	const struct zx_spinand_info *ni;
	struct zx_lan1_diag ld;
	u8 j4_a0[4], j4_dm[4];
	u64 midr = 0, mpidr = 0;
	unsigned int __maybe_unused i;

	(void)cmdtp; (void)flag;
	zwrt_discover_stock_fdt();
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	ni = zx_spifc_get_info();
	zx_spifc_read_jedec4(j4_a0, j4_dm);
	zx279201_lan1_get_diag(&ld);
#endif
	asm volatile("mrs %0, midr_el1" : "=r"(midr));
	asm volatile("mrs %0, mpidr_el1" : "=r"(mpidr));

#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	if (do_keys)
		puts("# ZWRT-PROBE: Press/release each physical button during the 6s KEY_EDGE window!\n");
#endif

	puts("=== ZWRT-PROBE-BEGIN v1 ===\n");
	probe_line(&ctx, "META|ver=%s profile=%s model=%s soc=%s is132=%u probe_ro=%u generic_probe=%u dts=%s el_entry=%u el_cur=%u mode=%s",
		   PLAIN_VERSION, BOARD_SLUG, BOARD_MODEL, BOARD_SOC_NAME,
		   BOARD_IS_ZX279132, IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION) ? 1U : 0U,
		   BOARD_IS_GENERIC_PROBE, BOARD_DTS_SOURCE, g_entry_el, current_el(),
		   boot_mode_str(g_boot_mode));
	probe_line(&ctx, "CPU|midr=0x%08llx mpidr=0x%08llx vbar_el3=0x%llx scr_el3=0x%llx vbar_el2=0x%llx psci_ready=%u psci_mode=%s",
		   (unsigned long long)midr, (unsigned long long)mpidr,
		   (unsigned long long)g_orig_vbar_el3, (unsigned long long)g_orig_scr_el3,
		   (unsigned long long)g_orig_vbar_el2,
		   zwrt_psci_is_ready() ? 1U : 0U, zwrt_psci_mode_name());
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
#if BOARD_IS_ZX279131
	/* T60G/ZX279131: PON route register 0x17000080 can hang the bus when the
	 * XPON domain is unclocked after cold reset; skip it on this SoC.
	 */
	probe_line(&ctx, "CRM|top38=0x%08x top44=0x%08x top48=0x%08x top70=0x%08x lsp0_2c=0x%08x lsp0_30=0x%08x lsp0_3c=0x%08x lsp1_14=0x%08x route80=SKIP",
		   readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38)),
		   readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44)),
		   readl((void __iomem *)(ZX_TOPCRM_BASE + 0x48)),
		   readl((void __iomem *)ZX_UNI_SERDES_RST_REG),
		   readl((void __iomem *)(ZX_LSP0_CRM_BASE + 0x2c)),
		   readl((void __iomem *)(ZX_LSP0_CRM_BASE + 0x30)),
		   readl((void __iomem *)(ZX_LSP0_CRM_BASE + 0x3c)),
		   readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x14)));
#else
	probe_line(&ctx, "CRM|top38=0x%08x top44=0x%08x top48=0x%08x top70=0x%08x lsp0_2c=0x%08x lsp0_30=0x%08x lsp0_3c=0x%08x lsp1_14=0x%08x route80=0x%08x",
		   readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38)),
		   readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44)),
		   readl((void __iomem *)(ZX_TOPCRM_BASE + 0x48)),
		   readl((void __iomem *)ZX_UNI_SERDES_RST_REG),
		   readl((void __iomem *)(ZX_LSP0_CRM_BASE + 0x2c)),
		   readl((void __iomem *)(ZX_LSP0_CRM_BASE + 0x30)),
		   readl((void __iomem *)(ZX_LSP0_CRM_BASE + 0x3c)),
		   readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x14)),
		   readl((void __iomem *)ZX_PON_ROUTE_REG));
#endif

	{
		char gp_pre[160], gp_live[180], pm[180];
		int p1 = snprintf(gp_pre, sizeof(gp_pre), "PRE_GPIO|");
		int p2 = snprintf(gp_live, sizeof(gp_live), "LIVE_GPIO|");
		int p3 = snprintf(pm, sizeof(pm), "PRE_MUX|");
		for (i = 0; i < 5U; i++) {
			ulong b = ZX_GPIO_BASE + ((ulong)i << 6);
			p1 += snprintf(gp_pre + p1, sizeof(gp_pre) - (size_t)p1, "b%u=%04x/%04x/%04x ",
				       i, g_pre_snap.gpio_di[i], g_pre_snap.gpio_dir[i], g_pre_snap.gpio_do[i]);
			p2 += snprintf(gp_live + p2, sizeof(gp_live) - (size_t)p2, "b%u=%04x/%04x/%04x ",
				       i, readw((void __iomem *)(b + 0x14)),
				       readw((void __iomem *)b), readw((void __iomem *)(b + 0x10)));
		}
		snprintf(gp_pre + p1, sizeof(gp_pre) - (size_t)p1, "gpio0_low=%u",
			 g_pre_snap.gpio0_strapped_low ? 1U : 0U);
		snprintf(gp_live + p2, sizeof(gp_live) - (size_t)p2, "boot_key=%d key_fdt=%u",
			 g_key_gpio, g_key_from_fdt ? 1U : 0U);
		for (i = 0; i < 6U; i++)
			p3 += snprintf(pm + p3, sizeof(pm) - (size_t)p3, "r%02x=0x%08x ",
				       i * 4U, g_pre_snap.pinctrl_mux[i]);
		snprintf(pm + p3, sizeof(pm) - (size_t)p3, "pad6c=0x%08x pad7c=0x%08x",
			 g_pre_snap.pad_6c, g_pre_snap.pad_7c);
		probe_line(&ctx, "%s", gp_pre);
		probe_line(&ctx, "%s", pm);
		probe_line(&ctx, "%s", gp_live);
	}

	probe_mmio_list(&ctx, "PINMUX", ZX_PINCTRL_BASE, mux_offs, ARRAY_SIZE(mux_offs));
	probe_mmio_list(&ctx, "PADCFG1", ZX_PINCTRL_BASE, pad1_offs, ARRAY_SIZE(pad1_offs));
	probe_mmio_list(&ctx, "PADCFG2", ZX_PINCTRL_BASE, pad2_offs, ARRAY_SIZE(pad2_offs));

	probe_line(&ctx, "NAND|id=%02x:%02x:%02x id_a0=%02x:%02x:%02x:%02x id_dm=%02x:%02x:%02x:%02x model=%s size_mib=%u oob=%u planes=%u ecc_mode=%u flags=0x%02x tail_bbt=%u fence_start=0x%08x fence_end=0x%08x ver=0x%08x timing=0x%08x",
		   ni->id[0], ni->id[1], ni->id[2],
		   j4_a0[0], j4_a0[1], j4_a0[2], j4_a0[3],
		   j4_dm[0], j4_dm[1], j4_dm[2], j4_dm[3],
		   ni->model ?: "unknown", ni->size_mib, ni->oob_size,
		   ni->planes, ni->ecc_mode, ni->flags, ni->has_tail_bbt ? 1U : 0U,
		   ZWRT_FENCE_START, ni->fence_end, ni->spifc_ver, ni->spifc_timing);

	probe_dump_mtd1_and_env(&ctx);
	probe_dump_stock_fdt(&ctx);

	probe_line(&ctx, "SSP0|has_cfg=%u probed=%u direct_soc=%u zx201_id=0x%04x cfg=0x%02x p4c_0=0x%08x p4c_1=0x%08x r00=0x%08x r38=0x%08x re4=0x%08x b21=0x%08x",
		   BOARD_HAS_ZX279201, ld.probed ? 1U : 0U, ld.direct_soc ? 1U : 0U,
		   ld.zx201_id, ld.ssp_cfg_used, ld.ssp_probe_4c[0], ld.ssp_probe_4c[1],
		   ld.ssp_probe_00, ld.ssp_probe_38, ld.ssp_probe_e4, ld.zx201_link_stat);

	{
		u32 c22_hits = 0, c45_hits = 0;
		for (i = 0; i < 32U; i++) {
			int c2 = zx_mdio_c22_diag_read((u8)i, 2);
			int c3 = zx_mdio_c22_diag_read((u8)i, 3);
			int m2 = zx_mdio_c45_read((u8)i, 1, 2);
			int m3 = zx_mdio_c45_read((u8)i, 1, 3);
			if (c2 >= 0 && c3 >= 0 && !((c2 == 0xffff && c3 == 0xffff) || (c2 == 0 && c3 == 0)))
				c22_hits++;
			if (m2 >= 0 && m3 >= 0 && !((m2 == 0xffff && m3 == 0xffff) || (m2 == 0 && m3 == 0)))
				c45_hits++;
		}
		probe_line(&ctx, "PROFILE_AUDIT|kind=%s zx201_cfg=%u zx201_live=%u c45_cnt=%u ge_cnt=%u stock_fdt=%u fence_cfg=0x%08x ded_bm=%u",
			   BOARD_IS_GENERIC_PROBE ? "generic-probe" : "per-board-probe",
			   BOARD_HAS_ZX279201, ld.probed ? 1U : 0U, c45_hits, c22_hits,
			   g_stock_fdt ? 1U : 0U, BOARD_FENCE_START, BOARD_HAS_DEDICATED_BOOTMETA);
	}

	for (i = 0; i < 32U; i++) {
		int c22_1  = zx_mdio_c22_diag_read((u8)i, 1);
		int c22_2  = zx_mdio_c22_diag_read((u8)i, 2);
		int c22_3  = zx_mdio_c22_diag_read((u8)i, 3);
#if BOARD_IS_ZX279131
		/* First scan already covered C45; skip duplicate C45 pass on T60G. */
		int c45_12 = -1, c45_13 = -1;
#else
		int c45_12 = zx_mdio_c45_read((u8)i, 1, 2);
		int c45_13 = zx_mdio_c45_read((u8)i, 1, 3);
#endif
		if (c22_2 >= 0 && c22_3 >= 0 &&
		    !((c22_2 == 0xffff && c22_3 == 0xffff) || (c22_2 == 0 && c22_3 == 0))) {
			probe_line(&ctx, "MDIO_C22|addr=0x%02x id=0x%08x r0=0x%04x r1=0x%04x r10=0x%04x r26=0x%04x",
				   i, ((u32)(c22_2 & 0xffff) << 16) | (u32)(c22_3 & 0xffff),
				   zx_mdio_c22_diag_read((u8)i, 0) & 0xffff, c22_1 & 0xffff,
				   zx_mdio_c22_diag_read((u8)i, 10) & 0xffff,
				   zx_mdio_c22_diag_read((u8)i, 26) & 0xffff);
		}
		if (c45_12 >= 0 && c45_13 >= 0 &&
		    !((c45_12 == 0xffff && c45_13 == 0xffff) || (c45_12 == 0 && c45_13 == 0))) {
			char rbuf[240];
			int pos = 0;
			unsigned int k;
			for (k = 0; k < ARRAY_SIZE(c45_regs) && pos < (int)sizeof(rbuf) - 24; k++) {
				int rv = zx_mdio_c45_read((u8)i, c45_regs[k].mmd, c45_regs[k].reg);
				pos += snprintf(rbuf + pos, sizeof(rbuf) - (size_t)pos,
						" m%x_%x=0x%04x", c45_regs[k].mmd, c45_regs[k].reg, rv & 0xffff);
			}
			probe_line(&ctx, "MDIO_C45|addr=0x%02x id=0x%08x%s",
				   i, ((u32)(c45_12 & 0xffff) << 16) | (u32)(c45_13 & 0xffff), rbuf);
		}
	}

#if BOARD_IS_ZX279131
	/* T60G/ZX279131: PP/SW/XPCS blocks can hang the bus when unclocked on a
	 * cold boot. Their register windows were already captured once on the
	 * warm-boot probe run; skip the raw MMIO reads here so the probe finishes.
	 */
	probe_line(&ctx, "PP131|SKIP cold-boot unsafe MMIO read");
	probe_line(&ctx, "SW131|SKIP cold-boot unsafe MMIO read");
	probe_line(&ctx, "XPCS|xmac=%u SKIP cold-boot unsafe MMIO read", BOARD_PRIMARY_XMAC);
#else
#if BOARD_IS_ZX279132
	probe_mmio_list(&ctx, "SERDES132", ZX_UNI_SERDES_BASE, sd32_offs, ARRAY_SIZE(sd32_offs));
#else
	probe_mmio_list(&ctx, "SERDES133", ZX_UNI_SERDES_BASE, sd33_offs, ARRAY_SIZE(sd33_offs));
#endif
	{
		char xbuf[220];
		int pos = snprintf(xbuf, sizeof(xbuf), "XPCS|xmac=%u", BOARD_PRIMARY_XMAC);
		for (i = 0; i < ARRAY_SIZE(xpcs_regs) && pos < (int)sizeof(xbuf) - 24; i++) {
			pos += snprintf(xbuf + pos, sizeof(xbuf) - (size_t)pos, " m%x_%x=0x%04x",
					xpcs_regs[i].mmd, xpcs_regs[i].reg,
					zx_xpcs0_diag_read(xpcs_regs[i].mmd, xpcs_regs[i].reg));
		}
		probe_line(&ctx, "%s", xbuf);
	}
	probe_mmio_list(&ctx, "NPPT", ZX_NPPT_BASE, nppt_offs, ARRAY_SIZE(nppt_offs));
	probe_mmio_list(&ctx, "IDM", ZX_IDM_BASE, idm_offs, ARRAY_SIZE(idm_offs));
#endif

	if (strcmp(sub, "quick")) {
		u32 psci_hits = zwrt_scan_psci_candidates(true, probe_psci_cand_emit, &ctx);
		if (!psci_hits)
			probe_line(&ctx, "PSCI_CAND|src=none off=0x0 len=0x0 sha256=none tag=NONE");
		probe_scan_flash_signatures(&ctx);
	}

	if (do_keys) {
		u16 prev[5];
		ulong t0 = get_timer(0);
		for (i = 0; i < 5U; i++)
			prev[i] = readw((void __iomem *)(ZX_GPIO_BASE + ((ulong)i << 6) + 0x14));
		while (get_timer(t0) < 6000UL && !ctrlc()) {
			zx_wdt_pet_all();
			for (i = 0; i < 5U; i++) {
				u16 cur = readw((void __iomem *)(ZX_GPIO_BASE + ((ulong)i << 6) + 0x14));
				u16 df = cur ^ prev[i];
				if (df) {
					unsigned int bit;
					for (bit = 0; bit < 16U; bit++) {
						if (df & BIT(bit)) {
							int nv = (cur >> bit) & 1;
							probe_line(&ctx, "KEY_EDGE|ms=%lu gpio=%u bank=%u pin=%u edge=%d->%d",
								   get_timer(t0), i * 16U + bit, i, bit, nv ^ 1, nv);
						}
					}
					prev[i] = cur;
				}
			}
			mdelay(10);
		}
	}
#else
	(void)do_keys;
	(void)ni;
	(void)ld;
	(void)j4_a0;
	(void)j4_dm;
	(void)mux_offs;
	probe_line(&ctx, "STOCK_FDT|present=%u addr=0x%lx", g_stock_fdt ? 1U : 0U, (ulong)g_stock_fdt);
#endif

	printf("=== ZWRT-PROBE-END lines=%u crc32=0x%08x ===\n", ctx.lines, ctx.crc);
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(zwrtprobe, 2, 0, do_zwrtprobe,
	   "CRC32 hardware probe harvester",
	   "[quick | keys | all]");
