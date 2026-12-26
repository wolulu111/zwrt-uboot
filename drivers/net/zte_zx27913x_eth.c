// SPDX-License-Identifier: GPL-2.0+
/*
 * Multi-Board ZTE ZX279133 (11 models) & ZX279132 (G7615 V1) NPPT + PPU + IDM Ethernet Driver
 *   - MDIO0 C22 & C45: exact ZWRT 250-mdio-zx279133.patch (pinctrl p2-10/11 on 133, p2-16/17 on 132)
 *   - Silkscreen-aware GE ports SMAC1..3 (`BOARD_GE_PORT1..3_LAN`, supporting reversed G7715V5 lan4/lan3/lan2)
 *   - Primary 2.5G port (`BOARD_PRIMARY_XMAC` 0 vs 1, `BOARD_PRIMARY_HW_PORT` 5 vs 6, ZX279201 UNI 57 tag)
 *   - ZX279132 IDM/TOPCRM gating (skip 0x5c0/0x40c/0x408/0x06c, 0x40=0x01ffffff, preserve TOPCRM+0x0c)
 */

#include <command.h>
#include <dm.h>
#include <errno.h>
#include <net.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <asm/io.h>
#include <time.h>
#include "zx279133_zwrt_init.h"

#define IDM_BASE             0x19280000UL
#define DMA_POOL_BASE        0x90000000UL
#define DMA_TX_DESC_BASE     0x90000000UL
#define DMA_TX_RING1_BASE    0x90008000UL
#define DMA_RX_DESC_BASE     0x90020000UL
#define DMA_BP0_RING         0x901a0000UL
#define DMA_BP1_RING         0x901a4000UL
#define DMA_RLS0_RING        0x901a8000UL
#define DMA_RLS1_RING        0x901e8000UL
#define DMA_RLS2_RING        0x90228000UL
#define DMA_POOL_CLEAR_LEN   0x00268000UL
#define DMA_TX_BUF_BASE      0x90280000UL
#define DMA_RX_BP0_BUFS      0x90400000UL

struct zx_eth_priv {
	bool hw_ready;
	bool phy_inited;
	bool zx201_mode;
	u8   mac[6];
	u32  bp0_prod;
	u16  tx_sw_sent;
	u32  tx_desc_idx;
	u32  tx_buf_idx;
	u32  rx_idx[24];
	bool rx_synced[24];
	bool rx_pending;
	u8   rx_pend_q;
	u32  rx_pend_baddr;
	u32  active_mask;
	u8   last_rx_hw;
	u8   lan1_up;
	u32  lan1_speed;
	u8   lan1_duplex;
	u8   smac_up[4];
	u32  smac_speed[4];
	u8   smac_duplex[4];
	u64  tx_pkts;
	u64  rx_pkts;
};

#define ZX_FIRST_SMAC            (BOARD_HAS_GE_PORT0 ? 0U : 1U)
#define ZX_FIRST_GE_PHY          (BOARD_HAS_GE_PORT0 ? 0x0aU : 0x0bU)

static struct zx_eth_priv *g_eth_priv;
static const u8 g_smac_silk_lan[4] = {
	BOARD_GE_PORT0_LAN,
	BOARD_GE_PORT1_LAN,
	BOARD_GE_PORT2_LAN,
	BOARD_GE_PORT3_LAN,
};
static bool g_mdio_busy;
static bool g_early_phy_ready;
static bool g_leds_poll_armed;
static bool g_led_link_seeded;
static u8   g_led_link_mask;
static u8   g_early_c45_addr;
static u16  g_early_c45_id1;
static bool g_early_c45_is_zx051;
static u64  g_last_led_poll_ticks;

static inline enum zx_led_role smac_idx_to_led_role(u32 smac)
{
	switch (g_smac_silk_lan[smac & 3U]) {
	case 1:  return ZX_LED_LAN1;
	case 2:  return ZX_LED_LAN2;
	case 3:  return ZX_LED_LAN3;
	default: return ZX_LED_LAN4;
	}
}

u32 zx_eth_get_active_mask(void)
{
	return g_eth_priv ? g_eth_priv->active_mask : 0U;
}

#if BOARD_IS_GENERIC_PROBE && !BOARD_IS_ZX279132
static inline bool zx_probe_stock_has_mdio0_pins(void)
{
	return zx_board_pre_snap_pin_mux(35U) == 0 && zx_board_pre_snap_pin_mux(36U) == 0;
}

static inline bool zx_probe_stock_has_mdio1_pins(void)
{
	return zx_board_pre_snap_pin_mux(25U) == 0 && zx_board_pre_snap_pin_mux(26U) == 0;
}

static inline unsigned long zx_ext_mdio_base_sel(void)
{
	if (!zx_probe_stock_has_mdio0_pins() && zx_probe_stock_has_mdio1_pins())
		return ZX_MDIO1_BASE;
	return ZX_MDIO0_BASE;
}
#define ZX_EXT_MDIO_BASE zx_ext_mdio_base_sel()
#else
#define ZX_EXT_MDIO_BASE ((BOARD_EXT_PHY_MDIO_BUS == 1U) ? ZX_MDIO1_BASE : ZX_MDIO0_BASE)
#endif

#if !BOARD_IS_ZX279132
static void zx_mdio_ctrl_por(unsigned long base)
{
	u32 v;

	/* Stock U-Boot mdio_miiphy_init (0x6e3b4/0x6e428): clear go/bit15, clear
	 * IRQ, set bit12 (C45/mode), clear bit13, reset cfg0.
	 */
	v = readl((void __iomem *)(base + 0x14));
	v &= ~0x4000U;
	writel(v, (void __iomem *)(base + 0x14));
	v = readl((void __iomem *)(base + 0x14));
	v &= ~0x8000U;
	writel(v, (void __iomem *)(base + 0x14));
	writel(0, (void __iomem *)(base + 0x10));
	v = readl((void __iomem *)(base + 0x14));
	v |= 0x1000U;
	writel(v, (void __iomem *)(base + 0x14));
	v = readl((void __iomem *)(base + 0x14));
	v &= ~0x2000U;
	writel(v, (void __iomem *)(base + 0x14));
	writel(0, (void __iomem *)(base + 0x0c));
}
#endif

static void zx_mdio0_hw_reset(bool pulse_ext_phy_gpio)
{
#if BOARD_IS_ZX279132
	u32 rst;

#if !BOARD_IS_GENERIC_PROBE && (BOARD_EXT_PHY_MDIO_BUS == 0U)
	zx_pinctrl_mux_mdio0();
#endif
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38)) | 0x00b00000U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x38));

	rst = readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x04));
	writel((rst & ~0x10U) | 0x03U, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x04));
	udelay(400);
	writel(rst | 0x13U, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x04));
	udelay(400);

#if BOARD_EXT_PHY_MDIO_BUS == 1U
	zx_pinctrl_mux_mdio1();
	rst = readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x08));
	writel((rst & ~0x10U) | 0x03U, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x08));
	udelay(400);
	writel(rst | 0x13U, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x08));
	udelay(400);
#endif
#else
	/* ZX279133: stock U-Boot clock/GE init writes LSP1_CRM+0x04/+0x08 in full:
	 * bits[17:11] = 0x27 -> 100 MHz / 40 = 2.5 MHz MDIO clock, bit4 = rst_n,
	 * bits 0/1/3 = clock enables.  Leaving the divider at cold-boot reset (0)
	 * clocks MDIO0 far above the internal GE PHY limit (BMSR=0).
	 */
#if !BOARD_IS_GENERIC_PROBE && (BOARD_EXT_PHY_MDIO_BUS == 0U)
	zx_pinctrl_mux_mdio0();
#endif
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38)) | 0x00b00000U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x38));

	writel(0x0001380bU, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x04));
	udelay(100);
	writel(0x0001381bU, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x04));
	udelay(400);
	zx_mdio_ctrl_por(ZX_MDIO0_BASE);

#if BOARD_EXT_PHY_MDIO_BUS == 1U
	zx_pinctrl_mux_mdio1();
	writel(0x0001380bU, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x08));
	udelay(100);
	writel(0x0001381bU, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x08));
	udelay(400);
	zx_mdio_ctrl_por(ZX_MDIO1_BASE);
#elif BOARD_IS_GENERIC_PROBE
	if (zx_probe_stock_has_mdio1_pins()) {
		writel(0x0001380bU, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x08));
		udelay(100);
		writel(0x0001381bU, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x08));
		udelay(400);
		zx_mdio_ctrl_por(ZX_MDIO1_BASE);
	}
#endif
#endif

#if BOARD_PHY_RST_GPIO >= 0
	if (pulse_ext_phy_gpio) {
		int assert_lvl   = BOARD_PHY_RST_ACTIVE_LOW ? 0 : 1;
		int deassert_lvl = BOARD_PHY_RST_ACTIVE_LOW ? 1 : 0;

		zx_gpio_set_output((unsigned int)BOARD_PHY_RST_GPIO, assert_lvl);
		zx_wdt_pet_all();
		mdelay(50);
		zx_gpio_set_output((unsigned int)BOARD_PHY_RST_GPIO, deassert_lvl);
		zx_wdt_pet_all();
		mdelay(300);
		zx_wdt_pet_all();
	}
#else
	(void)pulse_ext_phy_gpio;
#endif
}

static inline unsigned long zx_mdio_c22_bus(u8 phy)
{
	return (phy >= ZX_FIRST_GE_PHY && phy <= 0x0dU) ? ZX_MDIO0_BASE : ZX_EXT_MDIO_BASE;
}

static noinline int zx_mdio_exec_base(unsigned long base, u32 cmd)
{
	int t;

	g_mdio_busy = true;
	writel(0, (void __iomem *)(base + 0x10));
	writel(cmd | 0x4000U, (void __iomem *)(base + 0x14));
	for (t = 10000; t > 0; t--) {
		if (readl((void __iomem *)(base + 0x10)) & BIT(0)) {
			writel(0, (void __iomem *)(base + 0x10));
			writel(cmd, (void __iomem *)(base + 0x14));
			g_mdio_busy = false;
			return 0;
		}
		udelay(1);
	}
	writel(0, (void __iomem *)(base + 0x10));
	writel(cmd, (void __iomem *)(base + 0x14));
	g_mdio_busy = false;
	return -ETIMEDOUT;
}

static noinline int zx_mdio_c22_read(u8 phy, u8 reg)
{
	unsigned long base = zx_mdio_c22_bus(phy);
	u32 cmd = 0x1800U | (((u32)phy & 0x1fU) << 5) | (reg & 0x1fU);

	if (zx_mdio_exec_base(base, cmd))
		return -ETIMEDOUT;
	return (int)(readl((void __iomem *)(base + 0x08)) & 0xffffU);
}

noinline int zx_mdio_c22_diag_read(u8 phy, u8 reg)
{
	return zx_mdio_c22_read(phy, reg);
}

static int zx_mdio_c22_write(u8 phy, u8 reg, u16 val)
{
	unsigned long base = zx_mdio_c22_bus(phy);
	u32 cmd = 0x1400U | (((u32)phy & 0x1fU) << 5) | (reg & 0x1fU);

	writel(val, (void __iomem *)(base + 0x04));
	return zx_mdio_exec_base(base, cmd);
}

int zx_mdio_c22_write_ext(u8 phy, u8 reg, u16 val)
{
	return zx_mdio_c22_write(phy, reg, val);
}

static u32 zx_mdio_c45_ctrl(u8 phy, u8 mmd)
{
	unsigned long base = ZX_EXT_MDIO_BASE;
	u32 ctrl = readl((void __iomem *)(base + 0x14));

	if (base == ZX_MDIO1_BASE && !(ctrl & 0xffff0000U))
		ctrl = readl((void __iomem *)(ZX_MDIO0_BASE + 0x14));
	ctrl &= ~0x4fffU;
	ctrl |= 0x3000U | (((u32)phy & 0x1fU) << 5) | (mmd & 0x1fU);
	return ctrl;
}

noinline int zx_mdio_c45_read(u8 phy, u8 mmd, u16 reg)
{
	u32 ctrl = zx_mdio_c45_ctrl(phy, mmd);
	int val;

	g_mdio_busy = true;
	writel(reg, (void __iomem *)(ZX_EXT_MDIO_BASE + 0x0c));
	if (zx_mdio_exec_base(ZX_EXT_MDIO_BASE, ctrl))
		return -ETIMEDOUT;
	g_mdio_busy = true;
	if (zx_mdio_exec_base(ZX_EXT_MDIO_BASE, ctrl | 0x0c00U))
		return -ETIMEDOUT;
	val = (int)(readl((void __iomem *)(ZX_EXT_MDIO_BASE + 0x08)) & 0xffffU);
	g_mdio_busy = false;
	return val;
}

noinline int zx_mdio_c45_write(u8 phy, u8 mmd, u16 reg, u16 val)
{
	u32 ctrl = zx_mdio_c45_ctrl(phy, mmd);
	int ret;

	g_mdio_busy = true;
	writel(val, (void __iomem *)(ZX_EXT_MDIO_BASE + 0x04));
	writel(reg, (void __iomem *)(ZX_EXT_MDIO_BASE + 0x0c));
	if (zx_mdio_exec_base(ZX_EXT_MDIO_BASE, ctrl))
		return -ETIMEDOUT;
	g_mdio_busy = true;
	ret = zx_mdio_exec_base(ZX_EXT_MDIO_BASE, ctrl | 0x0400U);
	g_mdio_busy = false;
	return ret;
}

noinline int zx_mdio_c45_modify(u8 phy, u8 mmd, u16 reg, u16 mask, u16 set)
{
	int cur = zx_mdio_c45_read(phy, mmd, reg);

	if (cur < 0)
		return cur;
	return zx_mdio_c45_write(phy, mmd, reg, (u16)(((u16)cur & ~mask) | (set & mask)));
}

static const u8 g_ext_c45_addrs[6] = {
#if BOARD_EXT_PHY_ADDR != 0xffU
	BOARD_EXT_PHY_ADDR, 1, 0, 2, 5, 7
#else
	1, 0, 2, 3, 5, 7
#endif
};

static bool zx_ext_c45_phy_responding(void)
{
	int i;

	for (i = 0; i < (int)ARRAY_SIZE(g_ext_c45_addrs); i++) {
		u8 a = g_ext_c45_addrs[i];
		int id1 = zx_mdio_c45_read(a, 1, 0x0002);
		int id2 = zx_mdio_c45_read(a, 1, 0x0003);
		int id7 = zx_mdio_c45_read(a, 7, 0x0002);
		if ((id1 > 0 && id1 < 0xffff && id2 >= 0 && id2 < 0xffff) || id7 == 0x84b9)
			return true;
		id1 = zx_mdio_c22_read(a, 0x02);
		id2 = zx_mdio_c22_read(a, 0x03);
		if (id1 == 0x4f51 && (id2 & 0xfff0) == 0xea10)
			return true;
	}
	return false;
}

bool zx_eth_any_phy_linked_fast(void)
{
	u8 phy;

	if (g_eth_priv && g_eth_priv->hw_ready) {
		zx_eth_poll_link_changes();
		return g_eth_priv->active_mask != 0U;
	}

	if (!g_early_phy_ready)
		zx_mdio0_hw_reset(false);

	for (phy = ZX_FIRST_GE_PHY; phy <= 0x0d; phy++) {
		int bmsr, anlpar;

		(void)zx_mdio_c22_read(phy, 0x01);
		bmsr = zx_mdio_c22_read(phy, 0x01);
		if (bmsr >= 0 && bmsr < 0xffff && (bmsr & BIT(2)))
			return true;
		anlpar = zx_mdio_c22_read(phy, 0x05);
		if (anlpar > 0 && anlpar < 0xffff && (anlpar & 0x0de0))
			return true;
	}

	if (ZX_LAN1_2G5_COMPILED) {
		int i;

		for (i = 0; i < (int)ARRAY_SIZE(g_ext_c45_addrs); i++) {
			u8 a = g_ext_c45_addrs[i];
			int id7 = zx_mdio_c45_read(a, 7, 0x0002);
			int id1, id2, st, lp, r_a402;

			if (id7 == 0x84b9) {
				int ge_st = zx_mdio_c22_read(a, 26);
				if (ge_st >= 0 && (ge_st & BIT(6)))
					return true;
				break;
			}
			id1 = zx_mdio_c45_read(a, 1, 0x0002);
			if (id1 <= 0 || id1 >= 0xffff) {
				id1 = zx_mdio_c22_read(a, 0x02);
				id2 = zx_mdio_c22_read(a, 0x03);
				if (id1 == 0x4f51 && (id2 & 0xfff0) == 0xea10) {
					int bmsr;
					(void)zx_mdio_c22_read(a, 0x01);
					bmsr = zx_mdio_c22_read(a, 0x01);
					if (bmsr >= 0 && bmsr < 0xffff && (bmsr & BIT(2)))
						return true;
					break;
				}
				continue;
			}
			(void)zx_mdio_c45_read(a, 1, 0x0001);
			st = zx_mdio_c45_read(a, 1, 0x0001);
			if (st >= 0 && st < 0xffff && (st & BIT(2)))
				return true;
			lp = zx_mdio_c45_read(a, 7, 0x0013);
			if (lp > 0 && lp < 0xffff && (lp & 0x0de0))
				return true;
			if (id1 == 0x001c) {
				r_a402 = zx_mdio_c45_read(a, 0x1f, 0xa402);
				if (r_a402 >= 0 && r_a402 < 0xffff && (r_a402 & BIT(2)))
					return true;
			}
			break;
		}
	}

	return false;
}

static void zx_topcrm_enable_eth_clocks(void);

#if !BOARD_IS_ZX279132
static int zx_mdio0_c22_read_raw(u8 phy, u8 reg)
{
	u32 cmd = 0x1800U | (((u32)phy & 0x1fU) << 5) | (reg & 0x1fU);

	if (zx_mdio_exec_base(ZX_MDIO0_BASE, cmd))
		return -ETIMEDOUT;
	return (int)(readl((void __iomem *)(ZX_MDIO0_BASE + 0x08)) & 0xffffU);
}

static int zx_mdio0_c22_write_raw(u8 phy, u8 reg, u16 val)
{
	u32 cmd = 0x1400U | (((u32)phy & 0x1fU) << 5) | (reg & 0x1fU);

	writel(val, (void __iomem *)(ZX_MDIO0_BASE + 0x04));
	return zx_mdio_exec_base(ZX_MDIO0_BASE, cmd);
}

#if BOARD_GEPHY_LED_POLAR_INV
static void zx_gephy_inner_led_polar_set(void)
{
	u32 i;

	for (i = 0; i < 4U; i++) {
		ulong reg = 0x10e000c8UL + i * 4UL;
		writel(readl((void __iomem *)reg) | 0x80U, (void __iomem *)reg);
	}
}
#endif

/*
 * Stock ZX279133 internal GE PHY cold-boot sequence (0x6ecbc..0x6ef98):
 *   - TOPCRM+0x4c |= 0x00ff8000 & 0x10e000c0 = 0x32d40200 (in zx_topcrm_enable_eth_clocks)
 *   - Internal PHY 0x0a paged tuning writes (explicitly via MDIO0 so boards with
 *     BOARD_HAS_GE_PORT0==0 and MDIO1 external PHY never leak writes onto MDIO1)
 *   - Internal PHYs 0x0a..0x0d reg 0x10 = 0x8001, reg 0x11 = 0x0000
 */
static void zx_gephy_stock_phy_init(void)
{
	static const u16 seq[][2] = {
		{ 0x10, 0xb407 }, { 0x11, 0x001c },
		{ 0x10, 0xb406 }, { 0x11, 0x0010 },
		{ 0x10, 0xb404 }, { 0x11, 0x0018 },
		{ 0x10, 0xb640 }, { 0x11, 0x0014 },
		{ 0x10, 0xb651 }, { 0x11, 0x0004 },
		{ 0x10, 0xb410 }, { 0x11, 0x0007 },
		{ 0x10, 0xb644 }, { 0x11, 0x0002 },
		{ 0x10, 0xbc01 }, { 0x11, 0x0000 },
		{ 0x10, 0xbc02 }, { 0x11, 0x0001 },
		{ 0x10, 0xbc03 }, { 0x11, 0x0001 },
		{ 0x10, 0xbc04 }, { 0x11, 0x0001 },
	};
	u32 i;
	int v;

	for (i = 0; i < ARRAY_SIZE(seq); i++)
		zx_mdio0_c22_write_raw(0x0aU, (u8)seq[i][0], seq[i][1]);
	zx_mdio0_c22_write_raw(0x0aU, 0x1e, 0x0000);
	v = zx_mdio0_c22_read_raw(0x0aU, 0x16);
	if (v >= 0)
		zx_mdio0_c22_write_raw(0x0aU, 0x16, (u16)(v | 0x8000));
	zx_mdio0_c22_write_raw(0x0aU, 0x1e, 0x0000);

	for (i = 0; i < 4U; i++) {
		u8 phy = (u8)(0x0aU + i);
		zx_mdio0_c22_write_raw(phy, 0x10, 0x8001);
		zx_mdio0_c22_write_raw(phy, 0x11, 0x0000);
	}
}
#endif

static void zx_gmii_phys_init(void)
{
	u8 phy;

	zx_topcrm_enable_eth_clocks();
#if !BOARD_IS_ZX279132
#if BOARD_GEPHY_LED_POLAR_INV
	zx_gephy_inner_led_polar_set();
	udelay(2000);
#endif
	zx_gephy_stock_phy_init();
	udelay(2000);
#endif
	writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x200018UL)) | 0x1000U,
	       (void __iomem *)(ZX_NPPT_BASE + 0x200018UL));
	udelay(200);

	for (phy = ZX_FIRST_GE_PHY; phy <= 0x0d; phy++) {
		int bmcr;
		zx_mdio_c22_write(phy, 0x17, 0x2448);
		zx_mdio_c22_write(phy, 0x15, 0x0000);
		bmcr = zx_mdio_c22_read(phy, 0x00);
		if (bmcr >= 0 && ((bmcr & 0x0800) || !(bmcr & 0x1000)))
			zx_mdio_c22_write(phy, 0x00, (u16)((bmcr & ~0x0800) | 0x1200));
	}
}

static void zx_eth_apply_led_mask(u8 cur_mask)
{
	u8 diff = g_led_link_seeded ? (u8)(g_led_link_mask ^ cur_mask) : 0x1fU;
	u32 smac;

	g_led_link_mask   = cur_mask;
	g_led_link_seeded = true;
	if (ZX_LAN1_2G5_COMPILED && (diff & BIT(0)))
		zx_board_led_set_role(ZX_LED_LAN1, !!(cur_mask & BIT(0)));
	for (smac = ZX_FIRST_SMAC; smac <= 3U; smac++) {
		if (diff & BIT(smac + 1U))
			zx_board_led_set_role(smac_idx_to_led_role(smac), !!(cur_mask & BIT(smac + 1U)));
	}
}

static u8 zx_eth_sample_phy_links_raw(void)
{
	u8 mask = 0;
	u32 smac;

	for (smac = ZX_FIRST_SMAC; smac <= 3U; smac++) {
		u8 phy = (u8)(0x0aU + smac);
		int bmsr;

		(void)zx_mdio_c22_read(phy, 0x01);
		bmsr = zx_mdio_c22_read(phy, 0x01);
		if (bmsr >= 0 && bmsr < 0xffff && (bmsr & BIT(2)))
			mask |= BIT(smac + 1U);
	}

	if (ZX_LAN1_2G5_COMPILED) {
		if (g_early_c45_is_zx051) {
			int ge_st = zx_mdio_c22_read(g_early_c45_addr, 26);
			if (ge_st >= 0 && (ge_st & BIT(6)))
				mask |= BIT(0);
		} else if (g_early_c45_id1 > 0 && g_early_c45_id1 < 0xffff) {
			int st, r_a402;

			(void)zx_mdio_c45_read(g_early_c45_addr, 1, 0x0001);
			st = zx_mdio_c45_read(g_early_c45_addr, 1, 0x0001);
			if (st >= 0 && st < 0xffff && (st & BIT(2))) {
				mask |= BIT(0);
			} else if (g_early_c45_id1 == 0x001c) {
				r_a402 = zx_mdio_c45_read(g_early_c45_addr, 0x1f, 0xa402);
				if (r_a402 >= 0 && !(r_a402 & BIT(2)))
					r_a402 = zx_mdio_c45_read(g_early_c45_addr, 0x1f, 0xa402);
				if (r_a402 >= 0 && r_a402 < 0xffff && (r_a402 & BIT(2)))
					mask |= BIT(0);
			} else if (g_early_c45_id1 == 0x4f51 || g_early_c45_id1 == 0x67c9 ||
				   g_early_c45_id1 == 0xc133) {
				int bmsr;
				(void)zx_mdio_c22_read(g_early_c45_addr, 0x01);
				bmsr = zx_mdio_c22_read(g_early_c45_addr, 0x01);
				if (bmsr >= 0 && bmsr < 0xffff && (bmsr & BIT(2)))
					mask |= BIT(0);
			}
		}
	}
	return mask;
}

void zx_eth_leds_init(void)
{
	int i;

	zx_mdio0_hw_reset(false);
	if (ZX_LAN1_2G5_COMPILED && !zx_ext_c45_phy_responding()) {
		if (zx_board_phy_rst_just_released()) {
			int w;
			for (w = 0; w < 17; w++) {
				zx_wdt_pet_all();
				mdelay(15);
				if (zx_ext_c45_phy_responding())
					break;
			}
		}
		if (!zx_ext_c45_phy_responding())
			zx_mdio0_hw_reset(true);
	}
	zx_gmii_phys_init();

	g_early_c45_id1      = 0;
	g_early_c45_is_zx051 = false;
	if (ZX_LAN1_2G5_COMPILED) {
		zx279201_lan1_early_init();
		for (i = 0; i < (int)ARRAY_SIZE(g_ext_c45_addrs); i++) {
			u8 a = g_ext_c45_addrs[i];
			int id7 = zx_mdio_c45_read(a, 7, 0x0002);
			int id1, id2;

			if (id7 == 0x84b9) {
				g_early_c45_addr     = a;
				g_early_c45_is_zx051 = true;
				break;
			}
			id1 = zx_mdio_c45_read(a, 1, 0x0002);
			id2 = zx_mdio_c45_read(a, 1, 0x0003);
			if (id1 <= 0 || id1 >= 0xffff || id2 < 0 || id2 >= 0xffff) {
				id1 = zx_mdio_c22_read(a, 0x02);
				id2 = zx_mdio_c22_read(a, 0x03);
				if (!(id1 == 0x4f51 && (id2 & 0xfff0) == 0xea10))
					id1 = 0;
			}
			if (id1 > 0 && id1 < 0xffff && id2 >= 0 && id2 < 0xffff) {
				g_early_c45_addr = a;
				g_early_c45_id1  = (u16)id1;
				break;
			}
		}
	}

	g_early_phy_ready     = true;
	g_led_link_seeded     = false;
	zx_eth_apply_led_mask(zx_eth_sample_phy_links_raw());
	g_last_led_poll_ticks = get_ticks();
	g_leds_poll_armed     = true;
}

void zx_eth_leds_idle_poll(void)
{
	u64 now;

	if (!g_leds_poll_armed || g_mdio_busy)
		return;
	now = get_ticks();
	if ((now - g_last_led_poll_ticks) < 5000000ULL)
		return;
	g_last_led_poll_ticks = now;
	zx_eth_apply_led_mask(zx_eth_sample_phy_links_raw());
}

static void zx_nppt_set_mac(const u8 *mac)
{
	u32 hi4 = ((u32)mac[2] << 24) | ((u32)mac[3] << 16) | ((u32)mac[4] << 8) | mac[5];
	u32 lo2 = ((u32)mac[0] << 8) | mac[1];
	u32 cur = readl((void __iomem *)(ZX_NPPT_BASE + 0x8304UL));

	writel(hi4, (void __iomem *)(ZX_NPPT_BASE + 0x8300UL));
	writel((cur & 0xffff0000U) | lo2, (void __iomem *)(ZX_NPPT_BASE + 0x8304UL));
}

static void zx_smac_disable(u32 smac_idx)
{
	ulong smac_base = ZX_NPPT_BASE + ((ulong)(smac_idx + 1) << 18);

	writel(0, (void __iomem *)(ZX_NPPT_BASE + 0x342b0UL + smac_idx * 4));
	writel(readl((void __iomem *)smac_base) & ~0x3U, (void __iomem *)smac_base);
}

static void zx_idm_drain_stale_rx_counts(void)
{
	u32 q;

	for (q = 0; q < 24U; q++) {
		u32 reg = readl((void __iomem *)(IDM_BASE + 0xc4UL + (q >> 1) * 4UL));
		u32 cnt = (q & 1U) ? (reg >> 16) : (reg & 0xffffU);
		int guard = 2048;

		while (cnt > 0U && guard-- > 0) {
			int t;
			for (t = 200; t > 0; t--) {
				if (!(readl((void __iomem *)(IDM_BASE + 0x88)) & BIT(31)))
					break;
				udelay(1);
			}
			writel((q << 12) | 1U, (void __iomem *)(IDM_BASE + 0x88));
			reg = readl((void __iomem *)(IDM_BASE + 0xc4UL + (q >> 1) * 4UL));
			cnt = (q & 1U) ? (reg >> 16) : (reg & 0xffffU);
		}
	}
}

static void zx_topcrm_enable_eth_clocks(void)
{
#if !BOARD_IS_ZX279132
	/* ZX279133 ONLY: TOPCRM+0x0c is CLK_MUX_READ_ONLY on ZX279132 (Source C zx279132.dtsi:533) */
	writel((readl((void __iomem *)(ZX_TOPCRM_BASE + 0x0c)) & ~0x07000000U) | 0x06000000U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x0c));
	/* Stock ZX279133 GE init: TOPCRM+0x4c gate + GE PHY control block 0x10e000c0 */
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x4c)) | 0x00ff8000U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x4c));
	writel(0x32d40200U, (void __iomem *)0x10e000c0UL);
#endif
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44)) | 0x311U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x44));
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x48)) | 0x1fd7U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x48));
}

static int zx_nppt_engine_init(struct zx_eth_priv *priv)
{
	struct net_device dummy_ndev;
	struct zx279133_eth zeth;
	bool use_zx201;
	u32 i;
	u16 hw_done;
	int rc;

	use_zx201 = zx279201_lan1_probe_topology();
	priv->zx201_mode = use_zx201;

	writel(0x00200020U, (void __iomem *)(ZX_IDM_CCI_BASE + 0x00));
	writel(0x00200020U, (void __iomem *)(ZX_IDM_CCI_BASE + 0x04));
	zx_topcrm_enable_eth_clocks();

	memset(&dummy_ndev, 0, sizeof(dummy_ndev));
	memcpy(dummy_ndev.dev_addr, priv->mac, 6);
	memset(&zeth, 0, sizeof(zeth));
	zeth.active_global_wan_port = ZX279133_WAN_PORT_NONE;
	zeth.base = (void __iomem *)ZX_NPPT_BASE;
	zeth.bmu_base = (phys_addr_t)ZWRT_ETH_BMU_BASE;
	zeth.bmu_mem = (void __iomem *)ZWRT_ETH_BMU_BASE;
	zeth.has_pon_port = true;
	zeth.multi_port_mode = true;
	zeth.multi_wan_ports = BIT(BOARD_PRIMARY_HW_PORT == 6U ? 0U : 6U);
	zeth.ndev = &dummy_ndev;
	zeth.pon_route = ZX_PON_ROUTE_REG;
	zeth.pps_base = (void __iomem *)ZX_PPS_BASE;
	zeth.primary_hw_port = BOARD_PRIMARY_HW_PORT;
	zeth.primary_xmac_index = BOARD_PRIMARY_XMAC;
	zeth.se_hash_base = (phys_addr_t)ZWRT_ETH_SE_HASH_BASE;
	zeth.se_hash_mem = (void __iomem *)ZWRT_ETH_SE_HASH_BASE;
	zeth.se_hash_size = (phys_addr_t)0x01000000UL;
	zeth.zx201_tagging = use_zx201;
#if BOARD_HAS_GE_PORT0
	zeth.phys_ports[0].ndev = &dummy_ndev;
	zeth.phys_ports[0].mac_index = 0U;
	zeth.phys_ports[0].hw_port = 1U;
	zeth.phys_ports[1].ndev = &dummy_ndev;
	zeth.phys_ports[1].mac_index = 1U;
	zeth.phys_ports[1].hw_port = 2U;
	zeth.phys_ports[2].ndev = &dummy_ndev;
	zeth.phys_ports[2].mac_index = 2U;
	zeth.phys_ports[2].hw_port = 3U;
	zeth.phys_ports[3].ndev = &dummy_ndev;
	zeth.phys_ports[3].mac_index = 3U;
	zeth.phys_ports[3].hw_port = 4U;
#else
	zeth.phys_ports[0].ndev = &dummy_ndev;
	zeth.phys_ports[0].mac_index = 1U;
	zeth.phys_ports[0].hw_port = 2U;
	zeth.phys_ports[1].ndev = &dummy_ndev;
	zeth.phys_ports[1].mac_index = 2U;
	zeth.phys_ports[1].hw_port = 3U;
	zeth.phys_ports[2].ndev = &dummy_ndev;
	zeth.phys_ports[2].mac_index = 3U;
	zeth.phys_ports[2].hw_port = 4U;
#endif

	zx_wdt_pet_all();
	rc = zx279133_tm_prepare(&zeth);
	if (rc) {
		printf("zx_eth: zx279133_tm_prepare failed (%d)\n", rc);
		return rc;
	}

	zx_wdt_pet_all();
	rc = zx279133_np_prepare(&zeth);
	if (rc) {
		printf("zx_eth: zx279133_np_prepare failed (%d)\n", rc);
		return rc;
	}
#if BOARD_HAS_ZX279201
	if (use_zx201)
		(void)zx279133_spa_install_zx201_tpids(&zeth);
#endif
	zx279133_route_set(&zeth, true);

	/* Exact ZWRT zx279133-idm.c:2160-2244 + 729 IDM 2048-Entry Init */
	zx_idm_drain_stale_rx_counts();
	memset((void *)DMA_POOL_BASE, 0, DMA_POOL_CLEAR_LEN);
	dsb();

	hw_done = (u16)(readl((void __iomem *)(IDM_BASE + 0xac)) & 0xffffU);
	priv->tx_sw_sent  = hw_done;
	priv->tx_desc_idx = hw_done & 0x3ffU;
	priv->tx_buf_idx  = 0;

	writel((readl((void __iomem *)(IDM_BASE + 0x00)) & 0xf00fffffU) | 0x00ff3007U,
	       (void __iomem *)(IDM_BASE + 0x00));
	{
		static const struct { u16 off; u32 val; } idm_a[] = {
			{ 0x54, 0x06060606U }, { 0x58, 0x00060606U },
			{ 0x5c, 0x07070707U }, { 0x60, 0x07070707U },
#if !BOARD_IS_ZX279132
			{ 0x5c0, 0x00000007U },
#endif
			{ 0x90, 0x00000014U }, { 0x94, 0x00000001U },
			{ 0x3fc, 0x00000f49U }, { 0x74, 0x00000210U },
		};
		static const struct { u16 off; u32 val; } idm_b[] = {
			{ 0x38, 0x0000c350U }, { 0x10, 0x00000080U },
			{ 0x124, 0x00000000U }, { 0x10c, 0x00003d00U },
			{ 0x110, 0x00003d00U },
#if !BOARD_IS_ZX279132
			{ 0x40c, 0x00003d00U },
#endif
			{ 0x104, (u32)DMA_BP0_RING }, { 0x108, (u32)DMA_BP1_RING },
			{ 0x118, (u32)DMA_RLS0_RING }, { 0x11c, (u32)DMA_RLS1_RING },
#if !BOARD_IS_ZX279132
			{ 0x408, (u32)DMA_RLS2_RING },
#endif
			{ 0xc0, 0U },
		};
		static const struct { u16 off; u32 val; } idm_c[] = {
			{ 0x70, 0x000007ffU }, { 0x08, (u32)DMA_RX_DESC_BASE },
			{ 0x0c, 0U },
			{ 0x40, BOARD_IS_ZX279132 ? 0x01ffffffU : 0x07ffffffU },
			{ 0x44, 0x0000f00fU }, { 0x48, 0x00ff0000U },
			{ 0x4c, 0U }, { 0x50, 0x00000ff0U },
#if !BOARD_IS_ZX279132
			{ 0x6c, 0x000007c1U },
#endif
			{ 0x04, (u32)DMA_TX_DESC_BASE },
		};
		for (i = 0; i < ARRAY_SIZE(idm_a); i++)
			writel(idm_a[i].val, (void __iomem *)(IDM_BASE + idm_a[i].off));
		for (i = 0; i < 9; i++)
			writel(0x00800080U, (void __iomem *)(IDM_BASE + 0x14 + i * 4));
		for (i = 0; i < ARRAY_SIZE(idm_b); i++)
			writel(idm_b[i].val, (void __iomem *)(IDM_BASE + idm_b[i].off));
		writel((readl((void __iomem *)(IDM_BASE + 0x00)) & 0x800fffffU) | 0x10ff3007U,
		       (void __iomem *)(IDM_BASE + 0x00));
		for (i = 0; i < ARRAY_SIZE(idm_c); i++)
			writel(idm_c[i].val, (void __iomem *)(IDM_BASE + idm_c[i].off));
	}

	for (i = 0; i < 2048U; i++) {
		u32 paddr = (u32)(DMA_RX_BP0_BUFS + 0x100UL + (ulong)i * 0x1000UL);
		writel(__cpu_to_be32(paddr), (void __iomem *)(DMA_BP0_RING + i * 4));
	}
	priv->bp0_prod = 0x800U;
	dsb();
	writel(0x800U, (void __iomem *)(IDM_BASE + 0x100));

	memset(priv->rx_idx, 0, sizeof(priv->rx_idx));
	memset(priv->rx_synced, 0, sizeof(priv->rx_synced));
	priv->rx_pending = false;
	zx_nppt_set_mac(priv->mac);

	priv->hw_ready = true;
	/* Preserve BIT(2) (SIPC_SCH_MODE_SW=0x4 -> 0x7) on ZX279132 per g7615-ct np.ko:sipc_init */
	writel((readl((void __iomem *)(ZX_NPPT_BASE + 0x4000UL)) & ~7U) |
	       (BOARD_IS_ZX279132 ? 7U : 3U),
	       (void __iomem *)(ZX_NPPT_BASE + 0x4000UL));
	return 0;
}

static void zx_eth_sync_links(struct zx_eth_priv *priv, bool verbose)
{
	u32 mask = 0;
	u32 smac;

	if (!priv->phy_inited) {
		if (!g_early_phy_ready)
			zx_eth_leds_init();
		priv->phy_inited = true;
	}

	if (zx279201_lan1_sync(verbose, &priv->lan1_speed, &priv->lan1_duplex)) {
		priv->lan1_up = 1;
		mask |= BIT(BOARD_PRIMARY_HW_PORT);
	} else {
		priv->lan1_up = 0;
	}

	for (smac = ZX_FIRST_SMAC; smac <= 3; smac++) {
		u8 phy = (u8)(0x0a + smac);
		u32 idx = smac;
		u32 hw_port = smac + 1;
		u8 silk_lan = g_smac_silk_lan[idx];
		int bmsr2, ctrl1000, stat1000, adv, lpa;
		u32 speed = 1000, duplex = 1;

		(void)zx_mdio_c22_read(phy, 0x01);
		bmsr2 = zx_mdio_c22_read(phy, 0x01);
		if (bmsr2 < 0 || !(bmsr2 & BIT(2))) {
			if (priv->smac_up[idx]) {
				zx_smac_disable(smac);
				priv->smac_up[idx] = 0;
			}
			zx_board_led_set_role(smac_idx_to_led_role(idx), false);
			if (verbose)
				printf("  lan%u (1G SMAC%u, hw=%u, phy=0x%x): down\n",
				       silk_lan, smac, hw_port, phy);
			continue;
		}

		ctrl1000 = zx_mdio_c22_read(phy, 0x09);
		stat1000 = zx_mdio_c22_read(phy, 0x0a);
		if (ctrl1000 >= 0 && stat1000 >= 0 &&
		    ((ctrl1000 & BIT(9)) && (stat1000 & BIT(11)))) {
			speed = 1000;
			duplex = 1;
		} else if (ctrl1000 >= 0 && stat1000 >= 0 &&
			   ((ctrl1000 & BIT(8)) && (stat1000 & BIT(10)))) {
			speed = 1000;
			duplex = 0;
		} else {
			adv = zx_mdio_c22_read(phy, 0x04);
			lpa = zx_mdio_c22_read(phy, 0x05);
			if (adv >= 0 && lpa >= 0) {
				int common = adv & lpa;
				if (common & BIT(8)) { speed = 100; duplex = 1; }
				else if (common & BIT(7)) { speed = 100; duplex = 0; }
				else { speed = 10; duplex = (common >> 6) & 1; }
			}
		}

		if (!priv->smac_up[idx] || priv->smac_speed[idx] != speed || priv->smac_duplex[idx] != duplex) {
			ulong smac_base = ZX_NPPT_BASE + ((ulong)(smac + 1) << 18);
			u32 p_bit = BIT(smac);
			u32 b8_orig = readl((void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
			u32 r34, cfg, f3f0;
			int t;

			writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x200018UL)) | 0x1000U,
			       (void __iomem *)(ZX_NPPT_BASE + 0x200018UL));
			writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x14UL + smac * 4)) & 0xfc7fffffU,
			       (void __iomem *)(ZX_NPPT_BASE + 0x14UL + smac * 4));
			r34 = readl((void __iomem *)(ZX_NPPT_BASE + 0x34UL + smac * 4));
			if (!r34)
				r34 = 0x01010080U;
			writel(r34 & 0xfffbffffU, (void __iomem *)(ZX_NPPT_BASE + 0x34UL + smac * 4));

			if (b8_orig & 0x10U)
				writel(b8_orig & ~0x10U, (void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
			writel(0, (void __iomem *)(ZX_NPPT_BASE + 0x342b0UL + smac * 4));
			writel(0x00ba2200U, (void __iomem *)smac_base);

			writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL)) & ~p_bit,
			       (void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));
			udelay(1800);
			writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL)) | p_bit,
			       (void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));

			writel(0x3fffU, (void __iomem *)(smac_base + 0x04));
			writel(0x80000001U, (void __iomem *)(smac_base + 0x08));
			writel(0xffff0006U, (void __iomem *)(smac_base + 0x18));
			writel(0x00011200U, (void __iomem *)(smac_base + 0xe0));
			writel(readl((void __iomem *)(smac_base + 0xb00)) | 0x200U,
			       (void __iomem *)(smac_base + 0xb00));
			writel(readl((void __iomem *)(smac_base + 0xd00)) | 0x2U,
			       (void __iomem *)(smac_base + 0xd00));
			writel(readl((void __iomem *)(smac_base + 0xd30)) | 0x20U,
			       (void __iomem *)(smac_base + 0xd30));

			cfg = duplex ? 0x00fa2203U : 0x00fa0203U;
			if (speed == 100)
				cfg |= 0xc000U;
			else if (speed == 10)
				cfg |= 0x8000U;
			writel(cfg, (void __iomem *)smac_base);

			f3f0 = readl((void __iomem *)(ZX_NPPT_BASE + 0x343f0UL));
			if (duplex)
				f3f0 &= ~p_bit;
			else
				f3f0 |= p_bit;
			writel(f3f0, (void __iomem *)(ZX_NPPT_BASE + 0x343f0UL));

			for (t = 10000; t > 0; t--) {
				if (readl((void __iomem *)(ZX_NPPT_BASE + 0x34294UL + smac * 4)) & BIT(0))
					break;
				udelay(1);
			}
			udelay(4350);
			writel(1, (void __iomem *)(ZX_NPPT_BASE + 0x342b0UL + smac * 4));
			if (b8_orig & 0x10U)
				writel(b8_orig, (void __iomem *)(ZX_NPPT_BASE + 0xb8UL));

			priv->smac_up[idx]     = 1;
			priv->smac_speed[idx]  = speed;
			priv->smac_duplex[idx] = (u8)duplex;
		}
		zx_board_led_set_role(smac_idx_to_led_role(idx), true);
		if (verbose)
			printf("  lan%u (1G SMAC%u, hw=%u, phy=0x%x): UP %uM/%s\n",
			       silk_lan, smac, hw_port, phy, speed, duplex ? "Full" : "Half");
		mask |= BIT(hw_port);
	}
	priv->active_mask     = mask;
	g_led_link_mask       = (u8)((priv->lan1_up ? BIT(0) : 0U) |
				     (priv->smac_up[0] ? BIT(1) : 0U) |
				     (priv->smac_up[1] ? BIT(2) : 0U) |
				     (priv->smac_up[2] ? BIT(3) : 0U) |
				     (priv->smac_up[3] ? BIT(4) : 0U));
	g_led_link_seeded     = true;
	g_last_led_poll_ticks = get_ticks();
}

void zx_eth_poll_link_changes(void)
{
	if (g_eth_priv && g_eth_priv->hw_ready)
		zx_eth_sync_links(g_eth_priv, false);
}

static void zx_idm_release_rx_buf(struct zx_eth_priv *priv, u8 queue, u32 baddr)
{
	u32 idx = priv->bp0_prod & 0xfffU;
	u32 t;

	priv->bp0_prod = (idx + 1U) & 0xfffU;
	writel(__cpu_to_be32(baddr), (void __iomem *)(DMA_BP0_RING + idx * 4UL));
	dsb();

	for (t = 200; t > 0; t--) {
		if (!(readl((void __iomem *)(IDM_BASE + 0x88)) & BIT(31)))
			break;
		udelay(1);
	}
	writel(((u32)queue << 12) | 1U, (void __iomem *)(IDM_BASE + 0x88));
	for (t = 200; t > 0; t--) {
		if (!(readl((void __iomem *)(IDM_BASE + 0x88)) & BIT(31)))
			break;
		udelay(1);
	}
	writel(1U, (void __iomem *)(IDM_BASE + 0x100));
}

static void zx_idm_enqueue_tx_port(struct zx_eth_priv *priv, const u8 *pkt, u32 len, u8 hw_port)
{
	bool add_zx201_tag = (hw_port == BOARD_PRIMARY_HW_PORT && len >= 12U && zx279201_lan1_uses_tag());
	u32 min_base  = 60U;
	u32 base_len  = max_t(u32, len, min_base);
	u32 pad_len   = add_zx201_tag ? (base_len + 4U) : base_len;
	u32 desc_addr = (u32)DMA_TX_RING1_BASE + (priv->tx_desc_idx * 32U);
	u32 buf_base  = (u32)DMA_TX_BUF_BASE + (priv->tx_buf_idx * 0x900U);
	u32 pkt_addr  = buf_base + 0x80U;
	u8 *dst       = (u8 *)(ulong)pkt_addr;
	int t;

	for (t = 5000; t > 0; t--) {
		u16 hw_done = (u16)(readl((void __iomem *)(IDM_BASE + 0xac)) & 0xffffU);
		if ((u16)(priv->tx_sw_sent - hw_done) <= 0x1dfU)
			break;
		udelay(1);
	}

	priv->tx_desc_idx = (priv->tx_desc_idx + 1) & 0x3ffU;
	priv->tx_buf_idx  = (priv->tx_buf_idx + 1) & 0x1ffU;

	if (add_zx201_tag) {
		memcpy(dst, pkt, 12);
		dst[12] = 0x07U;
		dst[13] = 0x03U;
		dst[14] = 0x00U;
		dst[15] = 0x00U;
		memcpy(dst + 16, pkt + 12, len - 12U);
		if (len < min_base)
			memset(dst + 4 + len, 0, min_base - len);
	} else {
		memcpy(dst, pkt, len);
		if (len < min_base)
			memset(dst + len, 0, min_base - len);
	}

	memset((void *)(ulong)desc_addr, 0, 32);
	writel(pkt_addr, (void __iomem *)(ulong)(desc_addr + 0));
	writel(((u32)pad_len << 1) | 0x0f000000U, (void __iomem *)(ulong)(desc_addr + 4));
	writel((((u32)(hw_port & 0xffU) << 16) | 0x00400000U), (void __iomem *)(ulong)(desc_addr + 8));
	writel(0U, (void __iomem *)(ulong)(desc_addr + 24));
	priv->tx_sw_sent++;
	priv->tx_pkts++;
}

static u8 silk_lan_is_up(const struct zx_eth_priv *priv, u8 want_lan)
{
	u32 smac;
	for (smac = ZX_FIRST_SMAC; smac <= 3U; smac++) {
		if (g_smac_silk_lan[smac] == want_lan)
			return priv->smac_up[smac];
	}
	return 0;
}

static int zx_eth_start(struct udevice *dev)
{
	struct zx_eth_priv *priv = dev_get_priv(dev);
	struct eth_pdata *pdata = dev_get_plat(dev);
	int i, ret;

	memcpy(priv->mac, pdata->enetaddr, 6);
	if (!priv->hw_ready || (priv->zx201_mode != zx279201_lan1_probe_topology())) {
		ret = zx_nppt_engine_init(priv);
		if (ret)
			return ret;
	}
	zx_nppt_set_mac(priv->mac);
	writel((readl((void __iomem *)(ZX_NPPT_BASE + 0x4000UL)) & ~7U) |
	       (BOARD_IS_ZX279132 ? 7U : 3U),
	       (void __iomem *)(ZX_NPPT_BASE + 0x4000UL));
	for (i = 0; i < 40; i++) {
		zx_wdt_pet_all();
		zx_eth_sync_links(priv, false);
		if (priv->active_mask)
			break;
		mdelay(100);
	}
#if BOARD_HAS_GE_PORT0 && BOARD_HAS_EXT_LAN1
	printf("zx_eth: active ports mask=0x%x (lan1=%s lan2=%s lan3=%s lan4=%s lan5=%s)\n",
	       priv->active_mask,
	       priv->lan1_up ? "UP" : "down",
	       silk_lan_is_up(priv, 2U) ? "UP" : "down",
	       silk_lan_is_up(priv, 3U) ? "UP" : "down",
	       silk_lan_is_up(priv, 4U) ? "UP" : "down",
	       silk_lan_is_up(priv, 5U) ? "UP" : "down");
#else
	printf("zx_eth: active ports mask=0x%x (lan1=%s lan2=%s lan3=%s lan4=%s)\n",
	       priv->active_mask,
	       (priv->lan1_up || silk_lan_is_up(priv, 1U)) ? "UP" : "down",
	       silk_lan_is_up(priv, 2U) ? "UP" : "down",
	       silk_lan_is_up(priv, 3U) ? "UP" : "down",
	       silk_lan_is_up(priv, 4U) ? "UP" : "down");
#endif
	return 0;
}

static int zx_eth_send(struct udevice *dev, void *packet, int length)
{
	struct zx_eth_priv *priv = dev_get_priv(dev);
	const u8 *pkt = packet;
#if BOARD_HAS_GE_PORT0
	static const u8 hw_ports[5] = { BOARD_PRIMARY_HW_PORT, 1, 2, 3, 4 };
#else
	static const u8 hw_ports[4] = { BOARD_PRIMARY_HW_PORT, 2, 3, 4 };
#endif
	u32 queued = 0, i;

	if (length < 1 || length > 1536)
		return -EINVAL;
	if (!priv->active_mask)
		zx_eth_sync_links(priv, false);
	if (!priv->active_mask)
		return -ENETDOWN;

	if (!(pkt[0] & 1) && priv->last_rx_hw && (priv->active_mask & BIT(priv->last_rx_hw))) {
		zx_idm_enqueue_tx_port(priv, pkt, length, priv->last_rx_hw);
		queued = 1;
	} else {
		for (i = 0; i < ARRAY_SIZE(hw_ports); i++) {
			if (priv->active_mask & BIT(hw_ports[i])) {
				zx_idm_enqueue_tx_port(priv, pkt, length, hw_ports[i]);
				queued++;
			}
		}
	}
	if (queued) {
		dsb();
		writel(queued << 17, (void __iomem *)(IDM_BASE + 0xa0));
	}
	return 0;
}

static int zx_eth_recv_one_queue(struct zx_eth_priv *priv, u32 q, uchar **packetp)
{
	ulong qbase = DMA_RX_DESC_BASE + ((ulong)q << 16);
	ulong desc  = qbase + (priv->rx_idx[q] * 32UL);
	u32 baddr   = readl((void __iomem *)desc);
	u32 meta, plen, scan;
	u8 hw_p;

	if (!baddr && !priv->rx_synced[q]) {
		for (scan = 0; scan < 2048U; scan++) {
			if (readl((void __iomem *)(qbase + (ulong)scan * 32UL)) != 0U) {
				u32 back = 0;
				while (back < 2047U) {
					u32 prev = (scan - 1U) & 0x7ffU;
					if (!readl((void __iomem *)(qbase + (ulong)prev * 32UL)))
						break;
					scan = prev;
					back++;
				}
				priv->rx_idx[q] = scan;
				priv->rx_synced[q] = true;
				desc  = qbase + (ulong)scan * 32UL;
				baddr = readl((void __iomem *)desc);
				break;
			}
		}
	}
	if (!baddr)
		return -EAGAIN;

	priv->rx_synced[q] = true;
	meta = readl((void __iomem *)(desc + 4));
	writel(0, (void __iomem *)desc);
	priv->rx_idx[q] = (priv->rx_idx[q] + 1U) & 0x7ffU;

	plen = meta & 0x3fffU;
	hw_p = (meta >> 16) & 0x3fU;
	if (hw_p >= 0x38U && hw_p <= 0x3aU)
		hw_p = BOARD_PRIMARY_HW_PORT;

	if (plen < 14U || (meta & (BIT(14) | BIT(15)))) {
		zx_idm_release_rx_buf(priv, (u8)q, baddr);
		return 0;
	}

	*packetp = (uchar *)(ulong)baddr;
#if BOARD_HAS_ZX279201
	if (hw_p == BOARD_PRIMARY_HW_PORT && zx279201_lan1_uses_tag() && plen >= 16U) {
		uchar *frm = *packetp;
		if (frm[12] == 0x07U && frm[13] == 0x03U) {
			if (plen < 18U) {
				zx_idm_release_rx_buf(priv, (u8)q, baddr);
				return 0;
			}
			memmove(frm + 4, frm, 12);
			*packetp = frm + 4;
			plen -= 4U;
		} else if (frm[12] == 0x07U && (frm[13] == 0x01U || frm[13] == 0x02U)) {
			zx_idm_release_rx_buf(priv, (u8)q, baddr);
			return 0;
		}
	}
#endif

	priv->rx_pkts++;
	if ((hw_p >= 2U && hw_p <= 4U) || hw_p == BOARD_PRIMARY_HW_PORT)
		priv->last_rx_hw = hw_p;

	priv->rx_pending    = true;
	priv->rx_pend_q     = (u8)q;
	priv->rx_pend_baddr = baddr;
	return (int)plen;
}

static int zx_eth_recv(struct udevice *dev, int flags, uchar **packetp)
{
	struct zx_eth_priv *priv = dev_get_priv(dev);
	u32 pair;

	(void)flags;
	if (priv->rx_pending || (readl((void __iomem *)(IDM_BASE + 0x88)) & BIT(31)))
		return -EAGAIN;

	for (pair = 0; pair < 12; pair++) {
		u32 qstat = readl((void __iomem *)(IDM_BASE + 0xc4 + pair * 4));
		int rc;

		if (!qstat)
			continue;
		if (qstat & 0xffffU) {
			rc = zx_eth_recv_one_queue(priv, pair * 2U, packetp);
			if (rc > 0)
				return rc;
		}
		if (qstat >> 16) {
			rc = zx_eth_recv_one_queue(priv, pair * 2U + 1U, packetp);
			if (rc > 0)
				return rc;
		}
	}
	return -EAGAIN;
}

static int zx_eth_free_pkt(struct udevice *dev, uchar *packet, int length)
{
	struct zx_eth_priv *priv = dev_get_priv(dev);

	(void)packet;
	(void)length;
	if (priv->rx_pending) {
		zx_idm_release_rx_buf(priv, priv->rx_pend_q, priv->rx_pend_baddr);
		priv->rx_pending = false;
	}
	return 0;
}

static void zx_eth_stop(struct udevice *dev)
{
	struct zx_eth_priv *priv = dev_get_priv(dev);

	if (!priv)
		return;
	if (priv->rx_pending) {
		zx_idm_release_rx_buf(priv, priv->rx_pend_q, priv->rx_pend_baddr);
		priv->rx_pending = false;
	}
	if (priv->hw_ready) {
		writel(2, (void __iomem *)(ZX_NPPT_BASE + 0x4000UL));
		dsb();
	}
}

noinline void zx_eth_reset_phys(bool for_linux)
{
	struct zx_lan1_diag l1d;
	bool was_lan1_en = false;
	u8 phy;

	if (!for_linux) {
		zx279201_lan1_get_diag(&l1d);
		was_lan1_en = l1d.enabled;
		if (was_lan1_en)
			(void)zx279201_lan1_set_enabled(false);
		if (g_eth_priv) {
			g_eth_priv->lan1_up     = 0;
			g_eth_priv->active_mask = 0;
			memset(g_eth_priv->smac_up, 0, sizeof(g_eth_priv->smac_up));
		}
	}

#if !BOARD_IS_GENERIC_PROBE && (BOARD_PHY_RST_GPIO >= 0) && !BOARD_PHY_RST_REL_ONLY
	(void)zx_pinctrl_mux_gpio((unsigned int)BOARD_PHY_RST_GPIO);
	zx_mdio0_hw_reset(true);
#else
	zx_mdio0_hw_reset(false);
	if (ZX_LAN1_2G5_COMPILED) {
		int i;

		for (i = 0; i < (int)ARRAY_SIZE(g_ext_c45_addrs); i++) {
			u8 a = g_ext_c45_addrs[i];
			int id7 = zx_mdio_c45_read(a, 7, 0x0002);
			int id1;

			if (id7 == 0x84b9) {
				int bmcr = zx_mdio_c22_read(a, 0x00);
				if (bmcr >= 0 && bmcr < 0xffff)
					zx_mdio_c22_write(a, 0x00, (u16)((bmcr & ~0x0800) | 0x9000));
				zx_wdt_pet_all();
				mdelay(60);
				break;
			}
			id1 = zx_mdio_c45_read(a, 1, 0x0002);
			if (id1 > 0 && id1 < 0xffff) {
				(void)zx_mdio_c45_modify(a, 1, 0x0000, 0x8800U, 0x8000U);
				zx_wdt_pet_all();
				mdelay(120);
				break;
			}
		}
	}
#endif

	if (!for_linux) {
		for (phy = 0x0b; phy <= 0x0d; phy++) {
			int bmcr = zx_mdio_c22_read(phy, 0x00);
			if (bmcr >= 0 && bmcr < 0xffff)
				zx_mdio_c22_write(phy, 0x00, (u16)((bmcr & ~0x0800) | 0x9000));
		}
		zx_wdt_pet_all();
		mdelay(25);
	}
	zx_gmii_phys_init();

	if (!for_linux) {
		int w;
		g_led_link_seeded = false;
		if (was_lan1_en)
			(void)zx279201_lan1_set_enabled(true);
		if (g_eth_priv && g_eth_priv->hw_ready) {
			for (w = 0; w < 15; w++) {
				zx_wdt_pet_all();
				zx_eth_poll_link_changes();
				if (g_eth_priv->active_mask)
					break;
				mdelay(100);
			}
		}
	}
}

void zx_eth_quiesce_for_linux(void)
{
	ulong xmac_off  = (BOARD_PRIMARY_XMAC == 0U) ? 0x140000UL : 0x180000UL;
	ulong sopc_send = (BOARD_PRIMARY_XMAC == 0U) ? 0x342c0UL  : 0x342c4UL;
	bool did_np_init = (g_eth_priv && g_eth_priv->hw_ready);

	g_leds_poll_armed = false;
	g_early_phy_ready = false;
	zx_topcrm_enable_eth_clocks();

	writel(0, (void __iomem *)(ZX_NPPT_BASE + sopc_send));
	writel(readl((void __iomem *)(ZX_NPPT_BASE + xmac_off + 0x10UL)) & ~1U,
	       (void __iomem *)(ZX_NPPT_BASE + xmac_off + 0x10UL));
	writel(readl((void __iomem *)(ZX_NPPT_BASE + xmac_off + 0x00UL)) & ~1U,
	       (void __iomem *)(ZX_NPPT_BASE + xmac_off + 0x00UL));
#if BOARD_HAS_GE_PORT0
	zx_smac_disable(0);
#endif
	zx_smac_disable(1);
	zx_smac_disable(2);
	zx_smac_disable(3);

	writel(2, (void __iomem *)(ZX_NPPT_BASE + 0x4000UL));
	writel(0, (void __iomem *)(ZX_NPPT_BASE + 0x3c000UL));
	writel(BOARD_IS_ZX279132 ? 0x01ffffffU : 0x07ffffffU, (void __iomem *)(IDM_BASE + 0x40));
	writel(0x00000007U, (void __iomem *)(IDM_BASE + 0x00));
	writel(readl((void __iomem *)(ZX_PPS_BASE + 0x50208UL)) & ~0x1feU,
	       (void __iomem *)(ZX_PPS_BASE + 0x50208UL));
	writel(0, (void __iomem *)(ZX_PPS_BASE + 0x44000UL));
	dsb();
	udelay(2000);

	if (did_np_init) {
		u32 rst = readl((void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));
		int t;
#if !BOARD_IS_ZX279132
		unsigned int me;
		for (me = 0; me < 16U; me++)
			writel(0, (void __iomem *)(ZX_PPS_BASE + 0x90350UL + 4UL * me));
		writel(0, (void __iomem *)(ZX_PPS_BASE + 0x9045cUL));
#endif

		rst &= ~BIT(4);
		writel(rst, (void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));
		udelay(420);
		rst &= ~BIT(31);
		writel(rst, (void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));
		udelay(420);
		rst |= BIT(31);
		writel(rst, (void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));
		for (t = 400; t > 0; t--) {
			if ((readl((void __iomem *)(ZX_NPPT_BASE + 0x80UL)) & 0x1fdU) == 0x1fdU)
				break;
			udelay(100);
		}
		udelay(220);
		writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL)) | BIT(4),
		       (void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));
#if !BOARD_IS_ZX279132
		writel(0, (void __iomem *)(ZX_NPPT_BASE + 0x019cUL));
		writel(0x3U, (void __iomem *)(ZX_NPPT_BASE + 0x2438UL));
#endif
	}

	zx279201_lan1_quiesce_for_linux();

	if (g_eth_priv) {
		g_eth_priv->hw_ready    = false;
		g_eth_priv->phy_inited  = false;
		g_eth_priv->lan1_up     = 0;
		g_eth_priv->active_mask = 0;
		memset(g_eth_priv->smac_up, 0, sizeof(g_eth_priv->smac_up));
	}
	zx_board_leds_clear_all();
	zx_eth_reset_phys(true);
	zx_board_restore_pre_linux_clocks();
	{
		char diag[128];
		zx279201_format_ssp_diag(diag, sizeof(diag));
		printf("zx_eth: XMAC%u/NPPT/SerDes ready for Linux (%s)\n", BOARD_PRIMARY_XMAC, diag);
	}
}

void zx_eth_dump_hw_diag(void)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	static const u32 nppt_offs[] = {
		0x80, 0x84, 0xb8, 0x19c, 0x1000, 0x2438, 0x4000,
		0xc000, 0xc008, 0x10004, 0x14000, 0x24004, 0x2c000,
		0x342b4, 0x342b8, 0x342bc, 0x342c0, 0x342c4, 0x3c000
	};
	static const u32 pps_offs[] = {
		0x1c, 0x40008, 0x44000, 0x90350, 0x9038c, 0x9043c, 0x9045c, 0x90d00, 0x90d04
	};
	static const u16 idm_offs[] = {
		0x00, 0x04, 0x08, 0x40, 0x70, 0x74, 0x84, 0x88, 0xa0, 0xac, 0x100
	};
	ulong xmac_off = (BOARD_PRIMARY_XMAC == 0U) ? 0x140000UL : 0x180000UL;
	unsigned int i;

	printf("  NPPT:");
	for (i = 0; i < ARRAY_SIZE(nppt_offs); i++)
		printf(" +%x=%08x", nppt_offs[i], readl((void __iomem *)(ZX_NPPT_BASE + nppt_offs[i])));
	printf("\n  PPS/PPU(mcode=%u):", g_zwrt_mcode_verified ? 1U : 0U);
	for (i = 0; i < ARRAY_SIZE(pps_offs); i++)
		printf(" +%x=%08x", pps_offs[i], readl((void __iomem *)(ZX_PPS_BASE + pps_offs[i])));
	printf("\n  MAC_CFG:");
	for (i = 1; i <= 3; i++) {
		ulong sb = ZX_NPPT_BASE + ((ulong)(i + 1) << 18);
		printf(" SMAC%u=%08x(tx=%u rx=%u)", i, readl((void __iomem *)sb),
		       readl((void __iomem *)(sb + 0x118)), readl((void __iomem *)(sb + 0x184)));
	}
	printf(" XMAC%u=%08x/%08x\n  IDM:",
	       BOARD_PRIMARY_XMAC,
	       readl((void __iomem *)(ZX_NPPT_BASE + xmac_off)),
	       readl((void __iomem *)(ZX_NPPT_BASE + xmac_off + 0x10UL)));
	for (i = 0; i < ARRAY_SIZE(idm_offs); i++)
		printf(" +%x=%08x", idm_offs[i], readl((void __iomem *)(IDM_BASE + idm_offs[i])));
	printf("\n  IDM_RX[c4..f0]:");
	for (i = 0xc4U; i <= 0xf0U; i += 4U)
		printf(" %08x", readl((void __iomem *)(IDM_BASE + i)));
#endif
	if (g_eth_priv)
		printf("  SW_ETH: hw_ready=%u zx201=%u mask=0x%x tx=%llu(sent=%u) rx=%llu bp0=0x%x last_hw=%u",
		       g_eth_priv->hw_ready ? 1U : 0U, g_eth_priv->zx201_mode ? 1U : 0U,
		       g_eth_priv->active_mask, g_eth_priv->tx_pkts, g_eth_priv->tx_sw_sent,
		       g_eth_priv->rx_pkts, g_eth_priv->bp0_prod, g_eth_priv->last_rx_hw);
	printf("\n");
}

static int zx_eth_probe(struct udevice *dev)
{
	struct zx_eth_priv *priv = dev_get_priv(dev);
	struct eth_pdata *pdata = dev_get_plat(dev);
	static const u8 def_mac[6] = {
		0x02, 0x27, 0x91, BOARD_IS_ZX279132 ? 0x32 : 0x33, 0x76, 0x15
	};

	memset(priv, 0, sizeof(*priv));
	if (!is_valid_ethaddr(pdata->enetaddr))
		memcpy(pdata->enetaddr, def_mac, 6);
	memcpy(priv->mac, pdata->enetaddr, 6);
	g_eth_priv = priv;
	return 0;
}

static const struct eth_ops zx_eth_ops = {
	.start    = zx_eth_start,
	.send     = zx_eth_send,
	.recv     = zx_eth_recv,
	.free_pkt = zx_eth_free_pkt,
	.stop     = zx_eth_stop,
};

static const struct udevice_id zx_eth_ids[] = {
	{ .compatible = "zte,zx279133-nppt" },
	{ .compatible = "zte,zx279132-nppt" },
	{ }
};

U_BOOT_DRIVER(zte_zx27913x_eth) = {
	.name      = "zte_zx27913x_eth",
	.id        = UCLASS_ETH,
	.of_match  = zx_eth_ids,
	.probe     = zx_eth_probe,
	.ops       = &zx_eth_ops,
	.priv_auto = sizeof(struct zx_eth_priv),
	.plat_auto = sizeof(struct eth_pdata),
};

static int do_zwrtnet(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	struct udevice *dev;
	struct zx_lan1_diag d;

	(void)cmdtp;
	(void)flag;
	if (!g_eth_priv) {
		if (uclass_first_device_err(UCLASS_ETH, &dev)) {
			printf("zx_eth: no ethernet device probed\n");
			return CMD_RET_FAILURE;
		}
	}
	if (argc >= 3 && !strcmp(argv[1], "lan1")) {
		if (!strcmp(argv[2], "off")) {
			zx279201_lan1_set_enabled(false);
			g_eth_priv->lan1_up = 0;
			g_eth_priv->active_mask &= ~BIT(BOARD_PRIMARY_HW_PORT);
			printf("zx_eth: lan1 off\n");
			return CMD_RET_SUCCESS;
		} else if (!strcmp(argv[2], "on")) {
			if (zx279201_lan1_set_enabled(true)) {
				printf("zx_eth: no lan1\n");
				return CMD_RET_FAILURE;
			}
			g_eth_priv->hw_ready = false;
			printf("zx_eth: lan1 on\n");
		} else {
			return CMD_RET_USAGE;
		}
	}

	if (!g_eth_priv->hw_ready && zx_nppt_engine_init(g_eth_priv))
		return CMD_RET_FAILURE;
	printf(BOARD_BANNER_NAME " Eth (mcode=%u zx201=%u):\n",
	       g_zwrt_mcode_verified ? 1U : 0U, g_eth_priv->zx201_mode ? 1U : 0U);
	zx_eth_sync_links(g_eth_priv, true);
	zx279201_lan1_get_diag(&d);
	if (d.enabled && (d.probed || d.direct_soc)) {
		printf("  lan1: %s id=0x%x b21=0x%x sd=0x%x/0x%x/0x%x p84=0x%x\n",
		       d.direct_soc ? "Direct-SoC" : "ZX279201-10G",
		       d.zx201_id, d.zx201_link_stat, d.soc_serdes_cc,
		       d.soc_serdes_pll, d.soc_serdes_cdr, d.nppt_pcs_stat);
	}
	printf("  tx=%llu rx=%llu mask=0x%x sent=%u/0x%x bp0=0x%x hw=%u\n",
	       g_eth_priv->tx_pkts, g_eth_priv->rx_pkts, g_eth_priv->active_mask,
	       g_eth_priv->tx_sw_sent, readl((void __iomem *)(IDM_BASE + 0xac)) & 0xffffU,
	       g_eth_priv->bp0_prod, g_eth_priv->last_rx_hw);
	{
		int b0, b1, b2, c0, c1, c2;
		int ext01 = -1, ext18 = -1, ext_pma = -1, ext_sg = -1;
		u8 ea = (BOARD_EXT_PHY_ADDR < 32U) ? (u8)BOARD_EXT_PHY_ADDR :
			((d.phy_id != 0U && d.phy_addr < 32U) ? d.phy_addr : 0xffU);

		(void)zx_mdio_c22_read(0x0b, 0x01); b0 = zx_mdio_c22_read(0x0b, 0x01);
		(void)zx_mdio_c22_read(0x0c, 0x01); b1 = zx_mdio_c22_read(0x0c, 0x01);
		(void)zx_mdio_c22_read(0x0d, 0x01); b2 = zx_mdio_c22_read(0x0d, 0x01);
		c0 = zx_mdio_c22_read(0x0b, 0x00);
		c1 = zx_mdio_c22_read(0x0c, 0x00);
		c2 = zx_mdio_c22_read(0x0d, 0x00);
		if (ea < 32U) {
			(void)zx_mdio_c22_read(ea, 0x01);
			ext01   = zx_mdio_c22_read(ea, 0x01);
			ext18   = zx_mdio_c22_read(ea, 0x18);
			(void)zx_mdio_c45_read(ea, 1, 0x0001);
			ext_pma = zx_mdio_c45_read(ea, 1, 0x0001);
			ext_sg  = zx_mdio_c45_read(ea, 0x1e, 0x0008);
		}
		printf("  phy: ge_bmsr=0x%x/0x%x/0x%x bmcr=0x%x/0x%x/0x%x\n",
		       b0 & 0xffff, b1 & 0xffff, b2 & 0xffff,
		       c0 & 0xffff, c1 & 0xffff, c2 & 0xffff);
		printf("  ext: bmsr=0x%x pma=0x%x miistat=0x%x sg=0x%x nppt4000=0x%x xmac=0x%x\n",
		       ext01 & 0xffff, ext_pma & 0xffff, ext18 & 0xffff, ext_sg & 0xffff,
		       readl((void __iomem *)(ZX_NPPT_BASE + 0x4000UL)),
		       readl((void __iomem *)(ZX_NPPT_BASE +
			      (BOARD_PRIMARY_XMAC ? 0x180000UL : 0x140000UL))));
		if (d.direct_soc) {
			printf("  xpcs: pseq=0x%x bmcr=0x%x bmsr=0x%x dig1=0x%x an=0x%x/0x%x\n",
			       zx_xpcs0_diag_read(3, 0x8010),
			       zx_xpcs0_diag_read(0x1f, 0x0000),
			       zx_xpcs0_diag_read(0x1f, 0x0001),
			       zx_xpcs0_diag_read(0x1f, 0x8000),
			       zx_xpcs0_diag_read(0x1f, 0x8001),
			       zx_xpcs0_diag_read(0x1f, 0x8002));
			if (ea < 32U && (d.phy_kind == 1U || d.phy_kind == 2U)) {
				printf("  rtl: 697a=0x%x 7580=0x%x 75b5=0x%x a434=0x%x\n",
				       zx_mdio_c45_read(ea, 0x1e, 0x697a) & 0xffff,
				       zx_mdio_c45_read(ea, 0x1e, 0x7580) & 0xffff,
				       zx_mdio_c45_read(ea, 0x1e, 0x75b5) & 0xffff,
				       zx_mdio_c45_read(ea, 0x1f, 0xa434) & 0xffff);
			}
		}
	}
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(zwrtnet, 3, 0, do_zwrtnet,
	   "Ethernet & 2.5G PHY status",
	   "[status | lan1 on | lan1 off]");
