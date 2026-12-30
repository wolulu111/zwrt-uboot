// SPDX-License-Identifier: GPL-2.0+
/*
 * Multi-Board ZTE ZX279133 & ZX279132 `lan1` 2.5G Driver (100% Primary-Source Grounded)
 *   - Tier 1A (`BOARD_HAS_ZX279201 == 1`): SSP0 @ 500 kHz + ZX279201A 10GBASE-R + UNI 57 + FTTR laser-off
 *   - Tier 1B (`BOARD_IS_ZX279132 == 0`):  Direct-SoC XMAC0 / XPCS0 / UNI_SERDES Lane 0 (240 + 431 + 734)
 *   - Tier 2  (`BOARD_IS_ZX279132 == 1`):  Direct-SoC XMAC1 / XPCS1 / UNI_SERDES Lane 1 (240 + 723:
 *                                          skip 0x10e10070 reset, skip +0x228 word 10, +0x258=0x08b80050,
 *                                          PCS_MODE=0, XPCS_BYPASS=0, omit RX_IPC, post-XMAC re-arm)
 *   - PHYs: Realtek RTL8226B/RTL8221B (728/734/723), ZTE ZX279051 (260), YT8821, MxL GPY
 */

#include <command.h>
#include <errno.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <asm/io.h>
#include "../../board/zte/zx27913x/zx27913x.h"
#include "zx279051_phy.h"

#define ZX_ACTIVE_XMAC_OFF   (BOARD_PRIMARY_XMAC == 0U ? 0x140000UL : 0x180000UL)
#define ZX_ACTIVE_XPCS_BASE  (BOARD_PRIMARY_XMAC == 0U ? ZX_XPCS0_BASE : ZX_XPCS1_BASE)
#define ZX_ACTIVE_XPCS_CLK   (BOARD_PRIMARY_XMAC == 0U ? BIT(8) : BIT(9))
#define ZX_ACTIVE_XMAC_RST   (BOARD_PRIMARY_XMAC == 0U ? BIT(10) : BIT(11))
#define ZX_ACTIVE_SOPC_RDY   (BOARD_PRIMARY_XMAC == 0U ? 0x342a4UL : 0x342a8UL)
#define ZX_ACTIVE_SOPC_SEND  (BOARD_PRIMARY_XMAC == 0U ? 0x342c0UL : 0x342c4UL)
#define ZX_ACTIVE_SOPC_DUP   (BOARD_PRIMARY_XMAC == 0U ? BIT(4) : BIT(5))
#define ZX_ACTIVE_LINK_BIT   BIT(BOARD_PRIMARY_XMAC)
#define ZX_HAS_DIRECT_SOC_LAN1 (!BOARD_HAS_ZX279201 || BOARD_IS_GENERIC_PROBE)

#if BOARD_IS_ZX279132
/* ZX279132 Uni-SerDes 27-word profiles (ZWRT 240-phy-zx279133-serdes.patch:165-184 & 723) */
static const u32 g_soc132_serdes_2500[27] = {
	0x04b25002U, 0x05368003U, 0x213a0b66U, 0x047ba080U,
	0x0000000fU, 0x00000000U, 0x00000000U, 0x00000000U,
	0x00000000U, 0x0c010000U, 0x00a07020U, 0x00000220U,
	0x00600000U, 0x00842108U, 0x00000000U, 0x00000000U,
	0x00000000U, 0x08000000U, 0x00000030U, 0x00000000U,
	0x00800e00U, 0x40000142U, 0x28b80050U, 0x00000000U,
	0x00a0c800U, 0x00000000U, 0x0000e066U,
};

static const u32 g_soc132_serdes_sgmii[27] = {
	0x04b11002U, 0x05168003U, 0x212a0b66U, 0x047ba080U,
	0x0000000fU, 0x00000000U, 0x00000000U, 0x00000000U,
	0x00000000U, 0x0c010000U, 0x00a07020U, 0x00000220U,
	0x00600000U, 0x00842108U, 0x00000000U, 0x00000000U,
	0x00000000U, 0x08000000U, 0x00000030U, 0x00000000U,
	0x00800e00U, 0x40000142U, 0x28b80050U, 0x00000000U,
	0x0080c800U, 0x00000000U, 0x0000e066U,
};
#else
#if BOARD_HAS_ZX279201
static const u32 g_zx_serdes_10gbaser[49] = {
	0xe0000004U, 0x50a840a3U, 0x013e8687U, 0x0210c073U,
	0x00000048U, 0x00000000U, 0x0b016000U, 0x00238020U,
	0x80000400U, 0x00020000U, 0x0c633830U, 0x00000e46U,
	0x00000020U, 0x00002000U, 0x00000000U, 0x00ff0000U,
	0x05a85100U, 0x00000000U, 0x4f042b2aU, 0x60002200U,
	0x34000003U, 0x00000100U, 0x00000080U, 0x00000000U,
	0x200554a8U, 0x67748091U, 0x01000000U, 0x40003b00U,
	0xa9004000U, 0x10670002U, 0x000000daU, 0xf20000c8U,
	0x10371037U, 0x01000200U, 0x00020001U, 0x10000000U,
	0x00084008U, 0x802dc000U, 0x000000ffU, 0x55555500U,
	0x55555555U, 0x00555555U, 0x30000818U, 0x40002000U,
	0x0000000cU, 0x01000000U, 0x00000080U, 0x00010000U,
	0x00000000U,
};

static const u32 g_zx201_serdes_2500basex[49] = {
	0x00000004U, 0x000040a0U, 0x00008009U, 0x1f500000U,
	0x00000004U, 0x00194000U, 0x00000000U, 0x00000220U,
	0x80000000U, 0x00000000U, 0x00000010U, 0x00000421U,
	0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U,
	0x04a85100U, 0x00000000U, 0x04040b2aU, 0x80002200U,
	0x00000604U, 0x00000100U, 0x00000080U, 0x00000000U,
	0x200554a8U, 0x3de49092U, 0x01000000U, 0xc0003700U,
	0xa9004000U, 0x10108000U, 0x000000daU, 0xf20000c8U,
	0x10371037U, 0x01000200U, 0x00020001U, 0x10000000U,
	0x00002000U, 0x00000000U, 0x000000ffU, 0x33333300U,
	0x33333333U, 0x00333333U, 0x20000818U, 0x0000201cU,
	0x0000000cU, 0x01000000U, 0x00000080U, 0x00010000U,
	0x00000000U,
};
#endif

#if ZX_HAS_DIRECT_SOC_LAN1
static const u32 g_soc_serdes_2500basex[49] = {
	0xe0000004U, 0x4fa8c0a2U, 0x013e8604U, 0x1f51c8f3U,
	0x00000044U, 0x00194000U, 0x0b080000U, 0x00238220U,
	0x80000100U, 0x00050000U, 0x0c633830U,
#if BOARD_USES_PON_SERDES
	0x00000007U,
#else
	0x00000000U,
#endif
	0x00000020U, 0x00002000U, 0x00000000U, 0x00ff0000U,
	0x05a85100U, 0x00000000U, 0x04005b6aU, 0x60002220U,
	0x34000003U, 0x00000408U, 0x00000080U, 0x00000000U,
	0x200574a8U, 0x00649052U, 0x01000000U, 0x40007700U,
	0xa9004000U, 0x01108002U, 0x000000daU,
#if BOARD_USES_PON_SERDES
	0xf20000c8U,
#else
	0x800000c8U,
#endif
	0x10371037U, 0x01000200U, 0x00020001U, 0x10000000U,
	0x0000001cU, 0x802dc000U, 0x000000ffU, 0x55555500U,
	0x55555555U, 0x00555555U, 0x30000818U, 0x40002000U,
	0x0000000cU, 0x01000000U, 0x00000080U, 0x00010000U,
	0x00000000U,
};

static const u32 g_soc_serdes_sgmii[49] = {
	0xe0000004U, 0x4fa840a3U, 0x013e860fU, 0x0210c073U,
	0x00000048U, 0x00000000U,
#if BOARD_USES_PON_SERDES
	0x00ff8000U,
#else
	0x0b016100U,
#endif
	0x00238620U,
	0x80000000U, 0x00050000U, 0x0c633830U, 0x00000007U,
	0x00000020U, 0x00002000U, 0x00000000U, 0x00ff0000U,
	0xc5a85100U, 0x00000000U, 0x01045b2aU, 0x66002200U,
	0x34000003U, 0x00000100U, 0x00000080U, 0x00000000U,
	0x200554a8U, 0x00648091U, 0x01000000U, 0x00003700U,
	0xa9004000U, 0x10640002U, 0x000000daU, 0xf20000c8U,
	0x10371037U, 0x01000200U, 0x00020001U, 0x10000000U,
	0x0000001cU, 0x8000c000U, 0x000000ffU, 0x55555500U,
	0x55555555U, 0x00555555U, 0x30000818U, 0x40002000U,
	0x0000000cU, 0x01000000U, 0x00000080U, 0x00010000U,
	0x00000000U,
};
#endif /* ZX_HAS_DIRECT_SOC_LAN1 */
#endif

#define PHY_KIND_NONE        0U
#define PHY_KIND_RTL8226     1U
#define PHY_KIND_RTL8221B    2U
#define PHY_KIND_YT8821      3U
#define PHY_KIND_MXL_GPY     4U
#define PHY_KIND_ZX279051    5U
#define PHY_KIND_GEN_C45     6U

struct zx_lan1_state {
	bool admin_enabled;
	bool topo_probed;
	bool trunk_inited;
	bool ssp_ready;
	bool zx201_present;
	bool direct_soc_mode;
	bool trunk_ready;
	bool phy_ready;
	bool xmac3_up;
	bool xmac3_cfg_valid;
	bool is_2500basex;
	u8   ssp_cfg;
	u8   phy_addr;
	u8   phy_kind;
	u8   zx051_host_code;
	u16  zx201_id;
	u32  phy_id;
	u32  speed;
	u8   duplex;
	u32  xmac3_speed;
	u8   xmac3_duplex;
	u32  ssp_probe_4c[3];
	u32  ssp_probe_00;
	u32  ssp_probe_38;
	u32  ssp_probe_e4;
};

#if BOARD_HAS_ZX279201
static bool g_ssp0_touched;
static u32  g_ssp0_tx_bytes;
static u32  g_zx201_end_e4;
static u32  g_zx201_end_b21;
#endif

static struct zx_lan1_state g_lan1 = {
	.admin_enabled   = true,
	.ssp_cfg         = BOARD_SSP0_CFG_DEFAULT,
	.zx051_host_code = 0xffU,
};

bool zx279201_lan1_uses_tag(void)
{
#if BOARD_HAS_ZX279201 && !BOARD_IS_GENERIC_PROBE
	return true;
#elif BOARD_HAS_ZX279201
	return g_lan1.zx201_present && !g_lan1.direct_soc_mode;
#else
	return false;
#endif
}

static inline bool zx_phy_is_realtek(u8 kind)
{
	return kind == PHY_KIND_RTL8226 || kind == PHY_KIND_RTL8221B;
}

static inline bool zx_phy_uses_sgmii_an(u8 kind)
{
	/* ZWRT zx279201.c & 330-net-zx279133-npu-datapath: ZX279051 uses SGMII CL37 AN;
	 * Realtek, YT8821, and MxL GPY211C run XPCS0 MLO_AN_PHY (sgmii_an=false).
	 */
	return !(zx_phy_is_realtek(kind) || kind == PHY_KIND_YT8821 ||
		 kind == PHY_KIND_MXL_GPY);
}

#if BOARD_HAS_ZX279201
#define ZX201_SPI_GAP_US     12U
#define SSP0_CLK_MUX_BIT     BIT(9)
#define SSP0_CLK_DIV_MASK    (0x3fU << 11)
#define SSP0_CLK_DIV_500KHZ  (25U << 11)

static void zx_ssp0_align_fifo_mod32(void);

static noinline void zx_ssp0_crm_pulse(u32 crm, u32 clr_mask, u32 us)
{
	writel((crm & ~clr_mask) | 0x03U, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));
	dsb();
	udelay(us);
	writel(crm | 0x1bU, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));
	dsb();
	udelay(us);
	if (readl((void __iomem *)(ZX_SSP0_BASE + 0x14)) == 0x0000400aU)
		g_ssp0_tx_bytes = 0U;
}

static void zx_ssp0_pulse_reset(void)
{
	zx_ssp0_crm_pulse(readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x14)), 0x18U, 200U);
	writel(0, (void __iomem *)(ZX_SSP0_BASE + 0x04));
}

static void zx_ssp0_hw_init(u8 ssp_cfg)
{
	u32 crm;

	if (g_lan1.ssp_ready && (g_ssp0_tx_bytes & 0x1fU) != 0U)
		zx_ssp0_align_fifo_mod32();

	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38)) | 0x00b00000U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x38));
	zx_pinctrl_mux_ssp0();

	crm = (readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x14)) &
	       ~(SSP0_CLK_MUX_BIT | SSP0_CLK_DIV_MASK)) | SSP0_CLK_DIV_500KHZ;
	zx_ssp0_crm_pulse(crm, 0x18U, 300U);
	writel(0, (void __iomem *)(ZX_SSP0_BASE + 0x04));
	writel((u32)ssp_cfg, (void __iomem *)(ZX_SSP0_BASE + 0x08));
	writel(0x770U, (void __iomem *)(ZX_SSP0_BASE + 0x10));
	g_lan1.ssp_cfg   = ssp_cfg;
	g_lan1.ssp_ready = true;
	g_ssp0_touched   = true;
}

static noinline int zx_ssp0_xfer_n(const u8 *tx, u8 *rx, u32 nbytes)
{
	u32 st, n;
	int t, ret = 0;

	if (!nbytes || nbytes > 16U)
		return -EINVAL;

	for (t = 100000; t > 0; t--) {
		if (!(readl((void __iomem *)(ZX_SSP0_BASE + 0x04)) & BIT(4)))
			break;
		udelay(1);
	}
	if (t <= 0) {
		ret = -ETIMEDOUT;
		goto stop;
	}

	writel((u32)g_lan1.ssp_cfg, (void __iomem *)(ZX_SSP0_BASE + 0x08));
	writel(0x770U, (void __iomem *)(ZX_SSP0_BASE + 0x10));

	st = readl((void __iomem *)(ZX_SSP0_BASE + 0x14));
	n = (st >> 5) & 0x1fU;
	while (n--)
		(void)readb((void __iomem *)(ZX_SSP0_BASE + 0x0c));

	if (((st >> 10) & 0x1fU) < nbytes) {
		ret = -EIO;
		goto stop;
	}

	for (n = 0; n < nbytes; n++)
		writeb(tx ? tx[n] : 0U, (void __iomem *)(ZX_SSP0_BASE + 0x0c));
	g_ssp0_tx_bytes += nbytes;

	writel(0x02U, (void __iomem *)(ZX_SSP0_BASE + 0x04));

	for (t = 100000; t > 0; t--) {
		if (readl((void __iomem *)(ZX_SSP0_BASE + 0x04)) & BIT(4))
			break;
		udelay(1);
	}
	if (t <= 0) {
		ret = -ETIMEDOUT;
		goto stop;
	}

	for (t = 100000; t > 0; t--) {
		st = readl((void __iomem *)(ZX_SSP0_BASE + 0x14));
		if (!(st & BIT(4)))
			break;
		udelay(1);
	}
	if (t <= 0) {
		ret = -ETIMEDOUT;
		goto stop;
	}
	if (((st >> 5) & 0x1fU) != nbytes) {
		ret = -EIO;
		goto stop;
	}

	for (n = 0; n < nbytes; n++) {
		u8 b = readb((void __iomem *)(ZX_SSP0_BASE + 0x0c));
		if (rx)
			rx[n] = b;
	}
stop:
	writel(0, (void __iomem *)(ZX_SSP0_BASE + 0x04));
	if (ret)
		zx_ssp0_pulse_reset();
	return ret;
}

static noinline int zx201_read(u32 reg, u32 *val_out)
{
	u8 addr4[4], data4[4] = { 0 };
	int ret;

	addr4[0] = (u8)((reg >> 17) & 0xffU);
	addr4[1] = (u8)((reg >> 9) & 0xffU);
	addr4[2] = (u8)((reg >> 1) & 0xffU);
	addr4[3] = (u8)((reg & 1U) << 7);

	ret = zx_ssp0_xfer_n(addr4, NULL, 4U);
	if (ret)
		return ret;
	udelay(ZX201_SPI_GAP_US);

	ret = zx_ssp0_xfer_n(NULL, data4, 4U);
	if (ret)
		return ret;
	udelay(ZX201_SPI_GAP_US);

	*val_out = ((u32)data4[0] << 24) | ((u32)data4[1] << 16) |
		   ((u32)data4[2] << 8) | data4[3];
	return 0;
}

static noinline int zx201_write(u32 reg, u32 val)
{
	u8 addr4[4], data4[4];
	int ret;

	addr4[0] = (u8)((reg >> 17) & 0xffU);
	addr4[1] = (u8)((reg >> 9) & 0xffU);
	addr4[2] = (u8)((reg >> 1) & 0xffU);
	addr4[3] = (u8)(((reg & 1U) << 7) | 0x40U);
	data4[0] = (u8)((val >> 24) & 0xffU);
	data4[1] = (u8)((val >> 16) & 0xffU);
	data4[2] = (u8)((val >> 8) & 0xffU);
	data4[3] = (u8)(val & 0xffU);

	ret = zx_ssp0_xfer_n(addr4, NULL, 4U);
	if (ret)
		return ret;
	udelay(ZX201_SPI_GAP_US);

	ret = zx_ssp0_xfer_n(data4, NULL, 4U);
	if (ret)
		return ret;
	udelay(ZX201_SPI_GAP_US);
	return 0;
}

static noinline int zx201_update_bits(u32 reg, u32 mask, u32 set)
{
	u32 v = 0;
	int ret = zx201_read(reg, &v);

	if (ret)
		return ret;
	return zx201_write(reg, (v & ~mask) | (set & mask));
}

static bool zx201_verify_read_path(u32 first_id)
{
	static const u32 probe_regs[4] = { 0x00000000U, 0x00000038U, 0x000a0000U, 0x000700e4U };
	u32 id1 = 0, id2 = 0;
	unsigned int i;

	if ((first_id >> 16) == 0x201dU) {
		g_lan1.zx201_id = 0x201dU;
		return true;
	}
	if (zx201_read(0x4cU, &id1) || zx201_read(0x4cU, &id2))
		return false;
	if (first_id == id1 && id1 == id2 &&
	    ((first_id >> 16) == 0x201dU || (first_id & 0xffffU) == 0x201dU)) {
		g_lan1.zx201_id = 0x201dU;
		return true;
	}
	for (i = 0; i < ARRAY_SIZE(probe_regs); i++) {
		u32 v1 = 0, v2 = 0;
		if (zx201_read(probe_regs[i], &v1) || zx201_read(probe_regs[i], &v2))
			continue;
		if (v1 != 0U && v1 != 0xffffffffU && v1 == v2) {
			g_lan1.zx201_id = (u16)((id1 >> 16) ? (id1 >> 16) : (id1 & 0xffffU));
			return true;
		}
	}
	return false;
}

static void zx201_disable_ports(void)
{
	(void)zx201_update_bits(0x000a0000U, 1U, 0U);
	(void)zx201_update_bits(0x000a0004U, 1U, 0U);
	(void)zx201_update_bits(0x00090000U, 1U, 0U);
	(void)zx201_update_bits(0x00090004U, 1U, 0U);
}

static void zx201_disable_pon(void)
{
	(void)zx201_update_bits(0x00004400U, 1U, 1U);
	(void)zx201_update_bits(0x00000038U, 0x40U, 0U);
	(void)zx201_update_bits(0x00060054U, 1U, 0U);
}

static int zx201_pcs_restart(u32 ctrl_reg)
{
	u32 control = 0;
	int ret = zx201_read(ctrl_reg, &control);

	if (ret)
		return ret;
	ret = zx201_write(ctrl_reg, control | 0x0800U);
	if (ret)
		return ret;
	udelay(1100);
	return zx201_write(ctrl_reg, control & ~0x0800U);
}

static int zx201_prepare_pcs(u32 pcs_ctrl, u32 mii_ctrl)
{
	u32 v = 0;
	int t;

	for (t = 400; t > 0; t--) {
		if (zx201_read(pcs_ctrl, &v) == 0 && !(v & BIT(15)))
			break;
		udelay(1000);
	}
	if (v & BIT(15))
		return -ETIMEDOUT;

	for (t = 400; t > 0; t--) {
		if (zx201_read(mii_ctrl, &v) == 0 && !(v & BIT(15)))
			break;
		udelay(1000);
	}
	if (v & BIT(15))
		return -ETIMEDOUT;

	return zx201_update_bits(mii_ctrl + 0x20004U, 0x0108U, 0U);
}

static int zx201_mac_configure(u32 base, u32 speed_code)
{
	u32 frame_cfg = (base == 0x000a0000U) ? 0x00000001U : 0x80000001U;

	if (zx201_write(base + 0x000U, (speed_code << 29) | 0x00010000U) ||
	    zx201_write(base + 0x004U, 0x3e8000c6U) ||
	    zx201_write(base + 0x008U, frame_cfg) ||
	    zx201_write(base + 0x0a0U, 0x00000002U) ||
	    zx201_update_bits(base + 0x140U, 0x01000000U, 0U) ||
	    zx201_update_bits(base + 0xd00U, 0x0200U, 0x0200U) ||
	    (base == 0x000a0000U && zx201_update_bits(base + 0x070U, 0x02U, 0x02U)) ||
	    zx201_update_bits(base + 0x004U, 1U, 1U) ||
	    zx201_update_bits(base + 0x000U, 1U, 1U))
		return -EIO;
	return 0;
}

static int zx201_enable_cpu_10g_serdes(void)
{
	u32 v = 0;
	int i, t, ret;

	ret = zx201_prepare_pcs(0x010c0000U, 0x017c0000U);
	if (ret)
		return ret;
	for (i = 0; i < 49; i++) {
		ret = zx201_write(0x00070000U + (u32)i * 4U, g_zx_serdes_10gbaser[i]);
		if (ret)
			return ret;
	}
	ret = zx201_update_bits(0x00070054U, 1U, 1U);
	if (ret)
		return ret;
	for (t = 1000; t > 0; t--) {
		if (zx201_read(0x000700d0U, &v) == 0 && (v & BIT(0)))
			break;
		udelay(1000);
	}
	if (!(v & BIT(0)))
		return -ETIMEDOUT;

	ret = zx201_write(0x010c001cU, 0U);
	if (ret)
		return ret;
	return zx201_pcs_restart(0x010c0000U);
}

static int zx201_configure_cpu_port(void)
{
	int ret = zx201_enable_cpu_10g_serdes();

	return ret ? ret : zx201_mac_configure(0x00090000U, 0U);
}

static u32 zx201_rj45_serdes_word(bool is_2500x, int idx)
{
	if (!is_2500x) {
		/* Exact ZWRT zx201_uni_sgmii_profile[49] delta (drivers/mfd/zx279201.c:414-428) */
		switch (idx) {
		case 1:  return 0x0000c0a0U;
		case 2:  return 0x00008007U;
		case 3:  return 0x19100000U;
		case 5:  return 0x00190000U;
		case 7:  return 0x00000420U;
		case 18: return 0x01040b2aU;
		case 19: return 0x62002200U;
		case 20: return 0x00000001U;
		case 31: return 0x800000c8U;
		default: break;
		}
	}
	return g_zx201_serdes_2500basex[idx];
}

static int zx201_pcs_restart_pseq(u32 pcs_ctrl)
{
	u32 v = 0;
	int t, ret;

	for (t = 40; t > 0; t--) {
		if (zx201_read(pcs_ctrl + 0x20040U, &v) == 0 && ((v & 0x1cU) == 0x10U))
			break;
		udelay(500);
	}
	ret = zx201_update_bits(pcs_ctrl, 0x0800U, 0x0800U);
	if (ret)
		return ret;
	udelay(950);
	for (t = 40; t > 0; t--) {
		if (zx201_read(pcs_ctrl + 0x20040U, &v) == 0 && ((v & 0x1cU) != 0x10U))
			break;
		udelay(500);
	}
	ret = zx201_update_bits(pcs_ctrl, 0x0800U, 0U);
	if (ret)
		return ret;
	for (t = 100; t > 0; t--) {
		if (zx201_read(pcs_ctrl + 0x20040U, &v) == 0 && ((v & 0x1cU) == 0x10U))
			break;
		udelay(500);
	}
	return 0;
}

static void zx201_sgmii_vend2_values(u32 speed, u8 full_duplex, bool sgmii_an,
				     u32 *an_ctrl, u32 *dig_ctrl1, u32 *bmcr)
{
	u32 ctrl = full_duplex ? 0x0100U : 0U;

	if (speed == 100U)
		ctrl |= 0x2000U;
	else if (speed != 10U)
		ctrl |= 0x0040U;

	if (sgmii_an) {
		*an_ctrl   = 0x0005U; /* PCS_MODE=2 (SGMII) | AN_INTR_EN */
		*dig_ctrl1 = 0x2200U; /* VR_RST_KEEP | MAC_AUTO_SW */
		ctrl      |= 0x1000U; /* BMCR_ANENABLE */
	} else {
		*an_ctrl   = 0x0014U; /* SGMII_LINK_STS | PCS_MODE=2 */
		*dig_ctrl1 = 0x2000U;
	}
	*bmcr = ctrl;
}

static int zx201_apply_rj45_sgmii_vend2(u32 speed, u8 full_duplex, bool sgmii_an)
{
	u32 an_ctrl, dig_ctrl1, bmcr;
	int ret;

	zx201_sgmii_vend2_values(speed, full_duplex, sgmii_an, &an_ctrl, &dig_ctrl1, &bmcr);
	ret = zx201_write(0x01fe0004U, an_ctrl);
	if (ret)
		return ret;
	ret = zx201_write(0x01fe0000U, dig_ctrl1);
	if (ret)
		return ret;
	return zx201_write(0x01fc0000U, bmcr);
}

static int zx201_ensure_rj45_sgmii_vend2(u32 speed, u8 full_duplex, bool sgmii_an)
{
	u32 an_ctrl, dig_ctrl1, bmcr, cur_an = 0, cur_dig = 0, cur_bmcr = 0;
	bool bmcr_ok;

	zx201_sgmii_vend2_values(speed, full_duplex, sgmii_an, &an_ctrl, &dig_ctrl1, &bmcr);
	if (zx201_read(0x01fe0004U, &cur_an) ||
	    zx201_read(0x01fe0000U, &cur_dig) ||
	    zx201_read(0x01fc0000U, &cur_bmcr))
		return zx201_apply_rj45_sgmii_vend2(speed, full_duplex, sgmii_an);

	bmcr_ok = sgmii_an ? !!(cur_bmcr & 0x1000U) : ((cur_bmcr & 0x3140U) == bmcr);
	if ((cur_an & 0x1fU) == an_ctrl && (cur_dig & 0x2204U) == dig_ctrl1 && bmcr_ok)
		return 0;
	return zx201_apply_rj45_sgmii_vend2(speed, full_duplex, sgmii_an);
}

static int zx201_configure_rj45_port(bool is_2500x, u32 speed, u8 full_duplex,
				     bool sgmii_an, bool verify_link)
{
	u32 lock_mask = is_2500x ? 0x07U : 0x02U;
	u32 v = 0;
	int i, t, ret;

	(void)zx201_update_bits(0x000a0000U, 1U, 0U);
	(void)zx201_update_bits(0x000a0004U, 1U, 0U);
	(void)zx201_update_bits(0x00080054U, 1U, 0U);

	ret = zx201_prepare_pcs(0x018c0000U, 0x01fc0000U);
	if (ret)
		return ret;

	/* xpcs_exit_sgmii_mode(): clear stale SGMII / 2G5_EN bits (ZWRT zx279201.c:766-784) */
	if (zx201_update_bits(0x01fc0000U, 0x1000U, 0U) ||
	    zx201_update_bits(0x01fe0004U, 0x0011U, 0U) ||
	    zx201_update_bits(0x01fe0000U, 0x0204U, 0U) ||
	    zx201_update_bits(0x018e0000U, 0x0004U, 0U))
		return -EIO;

	for (i = 0; i < 49; i++) {
		ret = zx201_write(0x00080000U + (u32)i * 4U, zx201_rj45_serdes_word(is_2500x, i));
		if (ret)
			return ret;
	}
	ret = zx201_update_bits(0x00080054U, 1U, 1U);
	if (ret)
		return ret;

	/* Non-fatal 0x0800cc poll: unplugged / ZX279051 cold-boot leaves RX CDR clear until link-up */
	for (t = 250; t > 0; t--) {
		if (zx201_read(0x000800ccU, &v) == 0 && ((v & lock_mask) == lock_mask))
			break;
		udelay(1000);
	}
	udelay(2200);

	if (is_2500x) {
		if (zx201_write(0x018c001cU, 0x0eU) ||
		    zx201_update_bits(0x01840000U, 0x2000U, 0U) ||
		    zx201_update_bits(0x01fc0000U, 0x2140U, 0x0140U) ||
		    zx201_pcs_restart(0x01840000U) ||
		    zx201_mac_configure(0x000a0000U, 6U))
			return -EIO;
	} else {
		u32 pre_bmcr = full_duplex ? 0x0100U : 0U;
		u32 mac_spd  = (speed == 10U) ? 7U : ((speed == 100U) ? 4U : 3U);

		if (speed == 100U)
			pre_bmcr |= 0x2000U;
		else if (speed != 10U)
			pre_bmcr |= 0x0040U;

		if (zx201_write(0x018c001cU, 0x01U) ||
		    zx201_update_bits(0x018e0010U, 0x0001U, 0U) ||
		    zx201_update_bits(0x01840000U, 0x2000U, 0U) ||
		    zx201_update_bits(0x018c0000U, 0x2000U, 0U) ||
		    zx201_write(0x01fc0000U, pre_bmcr) ||
		    zx201_pcs_restart_pseq(0x018c0000U) ||
		    zx201_apply_rj45_sgmii_vend2(speed, full_duplex, sgmii_an) ||
		    zx201_mac_configure(0x000a0000U, mac_spd))
			return -EIO;
		if (!full_duplex)
			(void)zx201_update_bits(0x000a0140U, 0x01000000U, 0x01000000U);
		ret = zx201_ensure_rj45_sgmii_vend2(speed, full_duplex, sgmii_an);
		if (ret)
			return ret;
	}

	if (!verify_link)
		return 0;

	v = 0;
	for (t = 100; t > 0; t--) {
		if (zx201_read(0x000b0021U, &v) == 0 && (v & BIT(1)))
			return 0;
		udelay(1000);
	}

	/* Re-toggle 0x080054 once if first bring-up missed peer SerDes window (zx279201.c:906-921) */
	(void)zx201_update_bits(0x00080054U, 1U, 0U);
	udelay(220);
	(void)zx201_update_bits(0x00080054U, 1U, 1U);
	for (t = 100; t > 0; t--) {
		if (zx201_read(0x000800ccU, &v) == 0 && ((v & lock_mask) == lock_mask))
			break;
		udelay(1000);
	}
	udelay(2200);
	if (!is_2500x)
		(void)zx201_ensure_rj45_sgmii_vend2(speed, full_duplex, sgmii_an);
	for (t = 150; t > 0; t--) {
		if (zx201_read(0x000b0021U, &v) == 0 && (v & BIT(1)))
			return 0;
		udelay(1000);
	}
	return -ENOLINK;
}
#endif /* BOARD_HAS_ZX279201 */

static inline ulong xpcs_reg_addr(u8 mmd, u16 reg)
{
	return ZX_ACTIVE_XPCS_BASE + (((ulong)(mmd & 0x1fU)) << 18) + (((ulong)reg) << 2);
}

static void xpcs_flush(void)
{
	(void)readl((void __iomem *)xpcs_reg_addr(3, 0x0000));
}

static noinline u16 xpcs_read(u8 mmd, u16 reg)
{
	return (u16)(readl((void __iomem *)xpcs_reg_addr(mmd, reg)) & 0xffffU);
}

u16 zx_xpcs0_diag_read(u8 mmd, u16 reg)
{
	if (!(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44)) & ZX_ACTIVE_XPCS_CLK))
		return 0xffffU;
	return xpcs_read(mmd, reg);
}

static noinline void xpcs_write(u8 mmd, u16 reg, u16 val)
{
	writel((u32)val, (void __iomem *)xpcs_reg_addr(mmd, reg));
	xpcs_flush();
}

static noinline void xpcs_modify(u8 mmd, u16 reg, u16 mask, u16 set)
{
	u16 v = xpcs_read(mmd, reg);
	xpcs_write(mmd, reg, (u16)((v & ~mask) | (set & mask)));
}

static int zx_soc_xpcs_init(void)
{
	int t;

	for (t = 400; t > 0; t--) {
		if (!(xpcs_read(3, 0x0000) & BIT(15)) &&
		    !(xpcs_read(0x1f, 0x0000) & BIT(15))) {
			xpcs_modify(0x1f, 0x8001, 0x0108, 0x0000);
			return 0;
		}
		udelay(500);
	}
	return -ETIMEDOUT;
}

static void zx_soc_xmac_reset(void)
{
	writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL)) & ~ZX_ACTIVE_XMAC_RST,
	       (void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));
	udelay(1800);
	writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL)) | ZX_ACTIVE_XMAC_RST,
	       (void __iomem *)(ZX_NPPT_BASE + 0x2c0004UL));
}

static void zx_soc_uni_serdes_disable(void)
{
#if BOARD_IS_ZX279132
	ulong lane_off = BOARD_SERDES_LANE ? 0x200UL : 0UL;
	u32 en_mask = BOARD_SERDES_LANE ? 0x00c0U : 0x0300U;

	writel(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x400UL)) & ~en_mask,
	       (void __iomem *)(ZX_UNI_SERDES_BASE + 0x400UL));
	writel(readl((void __iomem *)(ZX_UNI_SERDES_BASE + lane_off)) & ~BIT(12),
	       (void __iomem *)(ZX_UNI_SERDES_BASE + lane_off));
#elif BOARD_USES_PON_SERDES
	if (readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44UL)) & BIT(0))
		writel(readl((void __iomem *)(ZX_PON_SERDES_BASE + 0x54UL)) & ~1U,
		       (void __iomem *)(ZX_PON_SERDES_BASE + 0x54UL));
	writel(readl((void __iomem *)ZX_UNI_SERDES_RST_REG) & ~0x03U,
	       (void __iomem *)ZX_UNI_SERDES_RST_REG);
#else
	writel(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x54UL)) & ~1U,
	       (void __iomem *)(ZX_UNI_SERDES_BASE + 0x54UL));
#endif
}

static int zx_soc_uni_serdes_power_on(int serdes_mode)
{
#if BOARD_IS_ZX279132
	/* Exact ZWRT 240 + 723 ZX279132 Uni-SerDes bring-up (NO 0x10e10070 pulse, skip word 10 +0x228) */
	const u32 *tbl = (serdes_mode == 1) ? g_soc132_serdes_2500 : g_soc132_serdes_sgmii;
	ulong lane_off = BOARD_SERDES_LANE ? 0x200UL : 0UL;
	u32 en_mask = BOARD_SERDES_LANE ? 0x00c0U : 0x0300U;
	u32 tx_en   = BOARD_SERDES_LANE ? BIT(7) : BIT(9);
	u32 rx_en   = BOARD_SERDES_LANE ? BIT(6) : BIT(8);
	int i, t;

	zx_soc_uni_serdes_disable();
	udelay(1100);

	for (i = 0; i < 27; i++) {
		u32 val = tbl[i];
		if (i == 10)
			continue; /* Preserve factory analog calibration word (+0x228) per 723 */
		if (BOARD_SERDES_LANE == 1U && i == 22)
			val = 0x08b80050U;
		writel(val, (void __iomem *)(ZX_UNI_SERDES_BASE + lane_off + (ulong)i * 4UL));
	}

	writel((readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x400UL)) & ~en_mask) | tx_en,
	       (void __iomem *)(ZX_UNI_SERDES_BASE + 0x400UL));
	udelay(1100);
	writel(readl((void __iomem *)(ZX_UNI_SERDES_BASE + lane_off)) | BIT(12),
	       (void __iomem *)(ZX_UNI_SERDES_BASE + lane_off));
	udelay(1100);
	writel(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x400UL)) | rx_en,
	       (void __iomem *)(ZX_UNI_SERDES_BASE + 0x400UL));
	udelay(1100);

	for (t = 500; t > 0; t--) {
		if (readl((void __iomem *)(ZX_UNI_SERDES_BASE + lane_off + 0x94UL)) & BIT(23))
			break;
		udelay(1000);
	}
	if (!(readl((void __iomem *)(ZX_UNI_SERDES_BASE + lane_off + 0x94UL)) & BIT(23)))
		return -ETIMEDOUT;

	for (t = 25; t > 0; t--) {
		if ((readl((void __iomem *)(ZX_UNI_SERDES_BASE + lane_off + 0x6cUL)) & 0x5U) == 0x5U)
			break;
		udelay(1000);
	}
	return 0;
#elif BOARD_USES_PON_SERDES
	const u32 *tbl = (serdes_mode == 1) ? g_soc_serdes_2500basex : g_soc_serdes_sgmii;
	u32 val, st;
	int i, t;

	/* Enable PON SerDes PCLK gate (TOPCRM+0x44 BIT(0)) and switch PON PLL to ETH mode */
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44UL)) | BIT(0),
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x44UL));
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x10UL)) & ~(3U << 4),
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x10UL));
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0xc4UL)) | BIT(28),
	       (void __iomem *)(ZX_TOPCRM_BASE + 0xc4UL));
	val = readl((void __iomem *)(ZX_TOPCRM_BASE + 0xc0UL));
	writel((val & BIT(30)) | 0x20106454U, (void __iomem *)(ZX_TOPCRM_BASE + 0xc0UL));
	writel(0x04000000U, (void __iomem *)(ZX_TOPCRM_BASE + 0xc4UL));
	writel((readl((void __iomem *)(ZX_TOPCRM_BASE + 0x0cUL)) & ~(3U << 8)) | BIT(9),
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x0cUL));

	/* Reset PON SerDes + APB (LOCAL_RESET bits 0,1 in 0x10e10070) */
	writel(readl((void __iomem *)ZX_UNI_SERDES_RST_REG) & ~0x03U,
	       (void __iomem *)ZX_UNI_SERDES_RST_REG);
	udelay(10000);
	writel(readl((void __iomem *)ZX_UNI_SERDES_RST_REG) | 0x03U,
	       (void __iomem *)ZX_UNI_SERDES_RST_REG);
	udelay(10000);

	for (i = 0; i < 49; i++)
		writel(tbl[i], (void __iomem *)(ZX_PON_SERDES_BASE + (ulong)i * 4UL));

	writel((readl((void __iomem *)(ZX_PON_SERDES_BASE + 0x90UL)) & ~(3U << 13)) | BIT(14),
	       (void __iomem *)(ZX_PON_SERDES_BASE + 0x90UL));
	writel(readl((void __iomem *)(ZX_PON_SERDES_BASE + 0x40UL)) | BIT(15),
	       (void __iomem *)(ZX_PON_SERDES_BASE + 0x40UL));
	writel(readl((void __iomem *)(ZX_PON_SERDES_BASE + 0x54UL)) | BIT(0),
	       (void __iomem *)(ZX_PON_SERDES_BASE + 0x54UL));

	/* Match Linux phy-zx279133-pon-serdes.c: 0xd0 BIT(0) commonly stays 0
	 * in 2.5GBASE-X ETH mode (e.g. 0x21000782) — poll briefly as non-fatal.
	 */
	for (t = 50; t > 0; t--) {
		if (readl((void __iomem *)(ZX_PON_SERDES_BASE + 0xd0UL)) & BIT(0))
			break;
		udelay(1000);
	}

	st = readl((void __iomem *)(ZX_PON_SERDES_BASE + 0xe4UL));
	if (!(st & BIT(0))) {
		for (t = 200; t > 0; t--) {
			if (readl((void __iomem *)(ZX_PON_SERDES_BASE + 0xe4UL)) & BIT(1))
				break;
			udelay(1000);
		}
	}
	return 0;
#else
#if ZX_HAS_DIRECT_SOC_LAN1
	const u32 *tbl =
#if BOARD_HAS_ZX279201
		(serdes_mode == 0) ? g_zx_serdes_10gbaser :
#endif
		((serdes_mode == 1) ? g_soc_serdes_2500basex : g_soc_serdes_sgmii);
#else
	const u32 *tbl = g_zx_serdes_10gbaser;
#endif
	u32 st;
	int i, t;

	writel(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x54)) & ~1U,
	       (void __iomem *)(ZX_UNI_SERDES_BASE + 0x54));
	writel(readl((void __iomem *)ZX_UNI_SERDES_RST_REG) & ~0x30U,
	       (void __iomem *)ZX_UNI_SERDES_RST_REG);
	udelay(4500);
	writel(readl((void __iomem *)ZX_UNI_SERDES_RST_REG) | 0x30U,
	       (void __iomem *)ZX_UNI_SERDES_RST_REG);
	udelay(4500);

	for (i = 0; i < 49; i++)
		writel(tbl[i], (void __iomem *)(ZX_UNI_SERDES_BASE + (ulong)i * 4UL));

	writel(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x54)) | 1U,
	       (void __iomem *)(ZX_UNI_SERDES_BASE + 0x54));

	if (ZX_HAS_DIRECT_SOC_LAN1 && serdes_mode == 1) {
		for (t = 500; t > 0; t--) {
			if ((readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xcc)) & 0x7U) == 0x7U)
				break;
			udelay(1000);
		}
		if ((readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xcc)) & 0x7U) != 0x7U)
			return -ETIMEDOUT;
	} else {
		for (t = 500; t > 0; t--) {
			if (readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xd0)) & BIT(0))
				break;
			udelay(1000);
		}
		if (!(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xd0)) & BIT(0)))
			return -ETIMEDOUT;
	}

	st = readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xe4));
	if (!(st & BIT(0))) {
		for (t = 60; t > 0; t--) {
			if (readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xe4)) & BIT(1))
				break;
			udelay(1000);
		}
	}
	return 0;
#endif
}

static void zx_soc_route_xmac_to_xpcs(void)
{
#if BOARD_IS_ZX279132
	/* ZX279132: NEVER write TOPCRM+0x0c (read-only mux) or CPU133-only 0x19c / 0x2438 */
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44)) | 0x311U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x44));
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x48)) | 0x1fd7U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x48));
	writel(1U, (void __iomem *)ZX_PON_ROUTE_REG);
#else
#if BOARD_USES_PON_SERDES
	/* Route PON SerDes to XMAC1/XPCS1 (Linux zx279133-np.c zx279133_route_set(true)) */
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44)) | 0x311U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x44));
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x48)) | 0x1fd7U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x48));
	writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x019cUL)) | 1U,
	       (void __iomem *)(ZX_NPPT_BASE + 0x019cUL));
	writel(0U, (void __iomem *)ZX_PON_ROUTE_REG);
	writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x2438UL)) & ~4U,
	       (void __iomem *)(ZX_NPPT_BASE + 0x2438UL));
#else
	writel((readl((void __iomem *)(ZX_TOPCRM_BASE + 0x0c)) & ~0x07000000U) | 0x06000000U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x0c));
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44)) | 0x311U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x44));
	writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x48)) | 0x1fd7U,
	       (void __iomem *)(ZX_TOPCRM_BASE + 0x48));

	writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x019cUL)) & ~1U,
	       (void __iomem *)(ZX_NPPT_BASE + 0x019cUL));
	writel(1U, (void __iomem *)ZX_PON_ROUTE_REG);
	writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x2438UL)) | 4U,
	       (void __iomem *)(ZX_NPPT_BASE + 0x2438UL));
#endif
#endif
}

static void zx_soc_config_xmac_regs(u32 mode, u8 full_duplex)
{
	ulong xmac = ZX_NPPT_BASE + ZX_ACTIVE_XMAC_OFF;
	u32 r500 = readl((void __iomem *)(xmac + 0x500));

	writel((mode << 29) | 0x00010000U, (void __iomem *)(xmac + 0x00));
	if (full_duplex)
		r500 &= ~0x01000000U;
	else
		r500 |= 0x01000000U;
	writel(r500, (void __iomem *)(xmac + 0x500));
	/* 723: omit ZX279133_XMAC_RX_IPC (BIT(9) = 0x200) on ZX279132 XMAC1 */
	writel(BOARD_IS_ZX279132 ? 0x3e800086U : 0x3e800286U, (void __iomem *)(xmac + 0x10));
	writel(0x80000001U, (void __iomem *)(xmac + 0x20));
	writel(0x00000002U, (void __iomem *)(xmac + 0x280));
	writel(readl((void __iomem *)(xmac + 0x3400)) | 0x200U, (void __iomem *)(xmac + 0x3400));
}

#if ZX_HAS_DIRECT_SOC_LAN1
static void zx_soc_xpcs_apply_sgmii(u32 speed, u8 full_duplex, bool sgmii_an)
{
	u16 bmcr = full_duplex ? 0x0100U : 0x0000U;

	if (speed == 1000U)
		bmcr |= 0x0040U;
	else if (speed == 100U)
		bmcr |= 0x2000U;

	if (sgmii_an) {
		xpcs_write(0x1f, 0x8001, 0x0005);
		xpcs_write(0x1f, 0x8000, 0x2200);
		xpcs_write(0x1f, 0x0000, (u16)(bmcr | 0x1000U));
	} else {
		xpcs_write(0x1f, 0x8001, 0x0014);
		xpcs_write(0x1f, 0x8000, 0x2000);
		xpcs_write(0x1f, 0x0000, bmcr);
	}
}

static int zx_rtl822x_disable_serdes_an(u8 addr);
static void zx_yt8821_config_serdes(u8 addr, bool force_2500basex);

static int zx_soc_setup_direct_xmac(bool is_2500basex, u32 speed, u8 full_duplex)
{
	ulong xmac = ZX_NPPT_BASE + ZX_ACTIVE_XMAC_OFF;
	int serdes_mode = is_2500basex ? 1 : 2;
	bool sgmii_an = zx_phy_uses_sgmii_an(g_lan1.phy_kind);
	u16 pcs_bypass = BOARD_IS_ZX279132 ? 0x0000U : 0x0010U;
	u16 basex_an_ctrl = BOARD_IS_ZX279132 ? 0x0000U : 0x0004U;
	u32 b8_orig, f3f0;
	int attempt, t, ret = -ENOLINK;

	zx_soc_route_xmac_to_xpcs();

	writel(readl((void __iomem *)(xmac + 0x10)) & ~1U, (void __iomem *)(xmac + 0x10));
	writel(readl((void __iomem *)(xmac + 0x00)) & ~1U, (void __iomem *)(xmac + 0x00));
	b8_orig = readl((void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
	if (b8_orig & 0x10U)
		writel(b8_orig & ~0x10U, (void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
	writel(0, (void __iomem *)(ZX_NPPT_BASE + ZX_ACTIVE_SOPC_SEND));

	for (attempt = 0; attempt < 2; attempt++) {
		if (zx_phy_is_realtek(g_lan1.phy_kind)) {
			/*
			 * Match Linux 734 realtek_main.c: never re-run full
			 * zx_rtl822x_config_serdes() (PHY_HOLD / copper AN
			 * restart) after copper link is already up; only keep
			 * host-side SerDes in-band AN disabled (SDS 0x02=0x71d0)
			 * so RTL8221B/RTL8226B matches XPCS0 MLO_AN_PHY.
			 */
			if (attempt == 0)
				(void)zx_rtl822x_disable_serdes_an(g_lan1.phy_addr);
		} else if (g_lan1.phy_kind == PHY_KIND_MXL_GPY) {
			/*
			 * Match Linux mxl-gpy.c:628-631 + 711-net-phy-mxl-gpy-soft-reset.patch:
			 * AFTER copper link is up, disable host-side VSPEC1_SGMII_CTRL.ANEN on
			 * BOTH 2500BASE-X (BIT(12)) and 1G/100M/10M SGMII (BIT(12)|BIT(9)) so
			 * GPY211C matches XPCS0 MLO_AN_PHY (ANENABLE=0) instead of staying stuck
			 * transmitting Clause-37 AN /C/ ordered sets.
			 */
			u16 sg_clr = is_2500basex ? BIT(12) : (BIT(12) | BIT(9));

			(void)zx_mdio_c45_modify(g_lan1.phy_addr, 0x1e, 0x0008, sg_clr, 0);
		} else if (g_lan1.phy_kind == PHY_KIND_YT8821) {
			if (attempt == 0)
				zx_yt8821_config_serdes(g_lan1.phy_addr, false);
		}

		ret = zx_soc_uni_serdes_power_on(serdes_mode);
		if (ret)
			break;
		udelay(2000);
		zx_soc_xmac_reset();
		if (zx_soc_xpcs_init())
			break;

		xpcs_modify(0x1f, 0x0000, 0x1000, 0x0000);
		xpcs_modify(0x1f, 0x8001, 0x0011, 0x0000);
		xpcs_modify(0x1f, 0x8000, 0x0244, 0x0000);
		xpcs_modify(3, 0x8000, 0x0044, 0x0000);

		if (is_2500basex) {
			xpcs_write(3, 0x0007, 0x000e);
			xpcs_modify(1, 0x0000, 0x2000, 0x0000);
			xpcs_modify(1, 0x0000, 0x0800, 0x0800);
			udelay(1000);
			xpcs_modify(1, 0x0000, 0x0800, 0x0000);
			for (t = 120; t > 0; t--) {
				if ((xpcs_read(3, 0x8010) & 0x1cU) == 0x10U)
					break;
				udelay(250);
			}
			xpcs_modify(0x1f, 0x0000, 0x3140, 0x0140);
			xpcs_modify(0x1f, 0x8000, 0x2244, 0x2000);
			xpcs_modify(0x1f, 0x8001, 0x0017, basex_an_ctrl);
			xpcs_modify(3, 0x8005, 0x0010, pcs_bypass);
			zx_soc_config_xmac_regs(6U, 1U);
		} else {
			u32 xmac_mode = (speed == 1000U) ? 3U : ((speed == 100U) ? 4U : 7U);

			xpcs_write(3, 0x0007, 0x0001);
			xpcs_modify(3, 0x8004, 0x0001, 0x0000);
			xpcs_modify(1, 0x0000, 0x2000, 0x0000);
			xpcs_modify(3, 0x0000, 0x2000, 0x0000);
			xpcs_modify(0x1f, 0x0000, 0x2060, 0x0040);
			xpcs_modify(0x1f, 0x0000, 0x0100, 0x0100);
			for (t = 24; t > 0; t--) {
				if ((xpcs_read(3, 0x8010) & 0x1cU) == 0x10U)
					break;
				udelay(859);
			}
			/* Match Linux zx279133-mac.c:270-298: wait PSEQ != Power_Good while LOW_POWER=1 */
			xpcs_modify(3, 0x0000, 0x0800, 0x0800);
			for (t = 60; t > 0; t--) {
				udelay(859);
				if ((xpcs_read(3, 0x8010) & 0x1cU) != 0x10U)
					break;
			}
			xpcs_modify(3, 0x0000, 0x0800, 0x0000);
			for (t = 60; t > 0; t--) {
				if ((xpcs_read(3, 0x8010) & 0x1cU) == 0x10U)
					break;
				udelay(859);
			}
			xpcs_modify(0x1f, 0x8001, 0x0006, 0x0004);
			xpcs_modify(3, 0x8005, 0x0010, pcs_bypass);
			zx_soc_xpcs_apply_sgmii(speed, full_duplex, sgmii_an);
			zx_soc_config_xmac_regs(xmac_mode, full_duplex);
		}

		/* 734: 20ms zero-bounce fast path, then Uni-SerDes disable+power_on re-arm if NPPT+0x84 still 0 */
		for (t = 20; t > 0; t--) {
			(void)xpcs_read(3, 0x0001);
			(void)xpcs_read(0x1f, 0x0001);
			if (readl((void __iomem *)(ZX_NPPT_BASE + 0x84UL)) & ZX_ACTIVE_LINK_BIT)
				break;
			udelay(1000);
		}
		if (!(readl((void __iomem *)(ZX_NPPT_BASE + 0x84UL)) & ZX_ACTIVE_LINK_BIT)) {
			udelay(2000);
			zx_soc_uni_serdes_disable();
			if (zx_soc_uni_serdes_power_on(serdes_mode) == 0) {
				if (!is_2500basex)
					zx_soc_xpcs_apply_sgmii(speed, full_duplex, sgmii_an);
				udelay(2000);
				for (t = BOARD_IS_ZX279132 ? 500 : 220; t > 0; t--) {
					(void)xpcs_read(3, 0x0001);
					(void)xpcs_read(0x1f, 0x0001);
					if (readl((void __iomem *)(ZX_NPPT_BASE + 0x84UL)) & ZX_ACTIVE_LINK_BIT)
						break;
					udelay(1000);
				}
			}
		}
		if (readl((void __iomem *)(ZX_NPPT_BASE + 0x84UL)) & ZX_ACTIVE_LINK_BIT) {
			ret = 0;
			break;
		}
		ret = -ENOLINK;
	}

	if (ret) {
		if (b8_orig & 0x10U)
			writel(b8_orig, (void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
		return ret;
	}

	f3f0 = readl((void __iomem *)(ZX_NPPT_BASE + 0x343f0UL));
	if (full_duplex || is_2500basex)
		f3f0 &= ~ZX_ACTIVE_SOPC_DUP;
	else
		f3f0 |= ZX_ACTIVE_SOPC_DUP;
	writel(f3f0, (void __iomem *)(ZX_NPPT_BASE + 0x343f0UL));

	for (t = 10000; t > 0; t--) {
		if (readl((void __iomem *)(ZX_NPPT_BASE + ZX_ACTIVE_SOPC_RDY)) & BIT(0))
			break;
		udelay(1);
	}
	udelay(4350);

	writel(1U, (void __iomem *)(ZX_NPPT_BASE + ZX_ACTIVE_SOPC_SEND));
	writel(readl((void __iomem *)(xmac + 0x10)) | 1U, (void __iomem *)(xmac + 0x10));
	writel(readl((void __iomem *)(xmac + 0x00)) | 1U, (void __iomem *)(xmac + 0x00));
	if (!is_2500basex)
		zx_soc_xpcs_apply_sgmii(speed, full_duplex, sgmii_an);
	if (b8_orig & 0x10U)
		writel(b8_orig, (void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
	writel(readl((void __iomem *)(xmac + 0x1c0)) & ~0x2U, (void __iomem *)(xmac + 0x1c0));
	writel(readl((void __iomem *)(xmac + 0x240)) & ~0x1U, (void __iomem *)(xmac + 0x240));
	udelay(1000);
	return 0;
}
#endif /* ZX_HAS_DIRECT_SOC_LAN1 */

#if BOARD_HAS_ZX279201
static int zx_soc_init_10g_trunk(void)
{
	ulong xmac0 = ZX_NPPT_BASE + 0x140000UL;
	u32 b8_orig, b21 = 0;
	int attempt, t, ret = -ENOLINK;

	zx_soc_route_xmac_to_xpcs();

	writel(readl((void __iomem *)(xmac0 + 0x10)) & ~1U, (void __iomem *)(xmac0 + 0x10));
	writel(readl((void __iomem *)(xmac0 + 0x00)) & ~1U, (void __iomem *)(xmac0 + 0x00));
	b8_orig = readl((void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
	if (b8_orig & 0x10U)
		writel(b8_orig & ~0x10U, (void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
	writel(0, (void __iomem *)(ZX_NPPT_BASE + 0x342c0UL));

	for (attempt = 0; attempt < 2; attempt++) {
		(void)zx_soc_xpcs_init();
		writel(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x54)) & ~1U,
		       (void __iomem *)(ZX_UNI_SERDES_BASE + 0x54));
		zx_soc_xmac_reset();
		ret = zx_soc_uni_serdes_power_on(0);
		if (ret)
			break;
		udelay(2200);
		if (zx_soc_xpcs_init())
			break;

		xpcs_write(3, 0x0007, 0x0000);
		xpcs_modify(3, 0x0000, 0x0800, 0x0800);
		udelay(1050);
		xpcs_modify(3, 0x0000, 0x0800, 0x0000);
		xpcs_modify(3, 0x8005, 0x0010, 0x0010);
		zx_soc_config_xmac_regs(0U, 1U);

		for (t = (attempt ? 300 : 120); t > 0; t--) {
			(void)xpcs_read(3, 0x0001);
			if (readl((void __iomem *)(ZX_NPPT_BASE + 0x84UL)) & BIT(0))
				break;
			udelay(1000);
		}
		if (readl((void __iomem *)(ZX_NPPT_BASE + 0x84UL)) & BIT(0)) {
			ret = 0;
			break;
		}
		ret = -ENOLINK;
	}

	if (ret) {
		if (b8_orig & 0x10U)
			writel(b8_orig, (void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
		return ret;
	}

	for (t = 100; t > 0; t--) {
		if (zx201_read(0x000b0021U, &b21) == 0 && (b21 & BIT(0)))
			break;
		udelay(1000);
	}

	writel(readl((void __iomem *)(ZX_NPPT_BASE + 0x343f0UL)) & ~0x10U,
	       (void __iomem *)(ZX_NPPT_BASE + 0x343f0UL));
	for (t = 10000; t > 0; t--) {
		if (readl((void __iomem *)(ZX_NPPT_BASE + 0x342a4UL)) & BIT(0))
			break;
		udelay(1);
	}
	udelay(4350);

	writel(1U, (void __iomem *)(ZX_NPPT_BASE + 0x342c0UL));
	writel(readl((void __iomem *)(xmac0 + 0x10)) | 1U, (void __iomem *)(xmac0 + 0x10));
	writel(readl((void __iomem *)(xmac0 + 0x00)) | 1U, (void __iomem *)(xmac0 + 0x00));
	if (b8_orig & 0x10U)
		writel(b8_orig, (void __iomem *)(ZX_NPPT_BASE + 0xb8UL));
	writel(readl((void __iomem *)(xmac0 + 0x1c0)) & ~0x2U, (void __iomem *)(xmac0 + 0x1c0));
	writel(readl((void __iomem *)(xmac0 + 0x240)) & ~0x1U, (void __iomem *)(xmac0 + 0x240));
	udelay(2000);
	return 0;
}
#endif

static int zx_rtl822x_disable_serdes_an(u8 addr)
{
	int t, v;

	(void)zx_mdio_c45_write(addr, 0x1e, 0x7588, 0x0002);
	(void)zx_mdio_c45_write(addr, 0x1e, 0x7589, 0x71d0);
	(void)zx_mdio_c45_write(addr, 0x1e, 0x7587, 0x0003);
	for (t = 100; t > 0; t--) {
		v = zx_mdio_c45_read(addr, 0x1e, 0x7587);
		if (v >= 0 && !(v & 0x0001))
			return 0;
		udelay(1000);
	}
	return -ETIMEDOUT;
}

static void zx_yt8821_ext_modify(u8 addr, u16 ext_reg, u16 mask, u16 set)
{
	int cur;

	if (zx_mdio_c22_write_ext(addr, 0x1e, ext_reg))
		return;
	cur = zx_mdio_c22_diag_read(addr, 0x1f);
	if (cur >= 0 && cur < 0xffff)
		(void)zx_mdio_c22_write_ext(addr, 0x1f, (u16)(((u16)cur & ~mask) | set));
}

static void zx_yt8821_config_serdes(u8 addr, bool force_2500basex)
{
	int bmcr;

	/* Match Linux 7.3 motorcomm.c yt8821_config_init() + yt8821_serdes_init():
	 * 1) YT8521_CHIP_CONFIG_REG (0xA001)[2:0]: 1=FORCE_BX2500 (ZX279201), 0=AUTO_BX2500_SGMII
	 * 2) Select FIBER/SerDes space (0xA000 = 0x2), clear MII_BMCR.ANENABLE (BIT(12)) so
	 *    SerDes in-band AN is disabled (matching XPCS0 MLO_AN_PHY), enable SDS VCO_LDO (0x23)
	 * 3) Restore UTP space (0xA000 = 0x0) for copper status reads.
	 */
	zx_yt8821_ext_modify(addr, 0xa001U, 0x0007U, force_2500basex ? 0x0001U : 0x0000U);
	zx_yt8821_ext_modify(addr, 0xa000U, 0x0002U, 0x0002U);
	bmcr = zx_mdio_c22_diag_read(addr, 0x00);
	if (bmcr >= 0 && bmcr < 0xffff && (bmcr & BIT(12)))
		(void)zx_mdio_c22_write_ext(addr, 0x00, (u16)((u16)bmcr & ~BIT(12)));
	zx_yt8821_ext_modify(addr, 0x0023U, 0x8100U, 0x8000U);
	zx_yt8821_ext_modify(addr, 0xa000U, 0x0002U, 0x0000U);
}

static void zx_rtl822x_config_serdes(u8 addr, bool use_2500basex_ra)
{
	u16 target_697a = use_2500basex_ra ? 0x0002U : 0x0000U;
	int cur_697a, cur_75b5, cur_7580, pma;
	bool ctrl3_ok, opt_changed;
	u16 ctrl3_mode;
	int t;

	pma = zx_mdio_c45_read(addr, 0x01, 0x0000);
	if (pma >= 0 && (pma & 0x0800)) {
		(void)zx_mdio_c45_write(addr, 0x01, 0x0000, (u16)(pma & ~0x0800U));
		mdelay(20);
	}

	cur_697a = zx_mdio_c45_read(addr, 0x1e, 0x697a);
	cur_75b5 = zx_mdio_c45_read(addr, 0x1e, 0x75b5);
	cur_7580 = zx_mdio_c45_read(addr, 0x1e, 0x7580);

	opt_changed = (cur_697a < 0) || (((u16)cur_697a & 0x3fU) != target_697a);
	ctrl3_mode  = (cur_7580 >= 0) ? ((u16)cur_7580 & 0x3fU) : 0x12U;
	ctrl3_ok    = (ctrl3_mode == 0x16U) || (ctrl3_mode == 0x1fU) ||
		      (!use_2500basex_ra && ctrl3_mode == 0x02U);

	{
		int c75 = zx_mdio_c45_read(addr, 0x1e, 0x75f3);
		if (c75 >= 0 && c75 != 0xdead)
			(void)zx_mdio_c45_write(addr, 0x1e, 0x75f3, (u16)((u16)c75 & ~1U));
	}
	if (cur_697a >= 0 && cur_697a != 0xdead)
		(void)zx_mdio_c45_write(addr, 0x1e, 0x697a, (u16)(((u16)cur_697a & ~0x3fU) | target_697a));

	if (opt_changed || cur_75b5 < 0 || (((u16)cur_75b5 & 0x0fU) != 0x0008U) || !ctrl3_ok) {
		(void)zx_mdio_c45_modify(addr, 0x1f, 0xa400, BIT(14), BIT(14));
		for (t = 200; t > 0; t -= 10) {
			int a434 = zx_mdio_c45_read(addr, 0x1f, 0xa434);
			if (a434 >= 0 && (a434 & BIT(2)))
				break;
			mdelay(10);
		}
		(void)zx_mdio_c45_modify(addr, 0x1f, 0xa400, BIT(14), 0x0000);
		(void)zx_mdio_c45_modify(addr, 0x07, 0x0000, 0x0200, 0x0200);
		(void)zx_mdio_c45_modify(addr, 0x1e, 0x75b5, 0x000f, 0x0008);
	}

	(void)zx_mdio_c45_write(addr, 0x1e, 0x6a04, 0x0503);
	(void)zx_mdio_c45_write(addr, 0x1e, 0x6f10, 0xd455);
	(void)zx_mdio_c45_write(addr, 0x1e, 0x6f11, 0x8020);
	(void)zx_rtl822x_disable_serdes_an(addr);
}

static int zx_lan1_phy_init(void)
{
	u8 cand_addrs[9];
	int n_cand = 0, i, id1 = -1, id2 = -1, pma, an, st, a402;
	u8 addr = 1;
	bool is_zx051 = false;

	if (g_lan1.phy_ready)
		return 0;

	if (BOARD_EXT_PHY_ADDR < 32U)
		cand_addrs[n_cand++] = (u8)BOARD_EXT_PHY_ADDR;
	{
		static const u8 def_addrs[9] = { 1, 0, 2, 3, 4, 5, 6, 7, 10 };
		for (i = 0; i < 9; i++) {
			if (def_addrs[i] != BOARD_EXT_PHY_ADDR)
				cand_addrs[n_cand++] = def_addrs[i];
		}
	}

	for (i = 0; i < n_cand; i++) {
		addr = cand_addrs[i];
		id1 = zx_mdio_c45_read(addr, 1, 0x0002);
		id2 = zx_mdio_c45_read(addr, 1, 0x0003);
		if (id1 > 0 && id1 < 0xffff && id2 >= 0 && id2 < 0xffff) {
			/* ZTE ZX279051 carries 0x84b9 in MMD 7 DEVID1 (7.0002) */
			if (id1 != 0x001c && zx279051_detect(addr))
				is_zx051 = true;
			break;
		}
		if (zx279051_detect(addr)) {
			is_zx051 = true;
			id1 = 0x0000;
			id2 = (int)ZX279051_PHY_ID_VAL;
			break;
		}
		/* Clause-22 fallback for C22-strapped Motorcomm YT8821 (e.g. SG659HZ) */
		id1 = zx_mdio_c22_diag_read(addr, 0x02);
		id2 = zx_mdio_c22_diag_read(addr, 0x03);
		if (id1 == 0x4f51 && (id2 & 0xfff0) == 0xea10)
			break;
		id1 = -1;
	}
	if (!is_zx051 && (id1 <= 0 || id1 >= 0xffff || id2 < 0 || id2 >= 0xffff))
		return -ENODEV;

	g_lan1.phy_addr        = addr;
	g_lan1.phy_id          = ((u32)(id1 & 0xffff) << 16) | (u32)(id2 & 0xffff);
	g_lan1.zx051_host_code = 0xffU;

	if (is_zx051) {
		g_lan1.phy_kind = PHY_KIND_ZX279051;
		if (zx279051_init_hw(addr))
			return -EIO;
		g_lan1.phy_ready = true;
		return 0;
	}

	pma = zx_mdio_c45_read(addr, 0x01, 0x0000);
	if (pma >= 0 && (pma & 0x0800)) {
		(void)zx_mdio_c45_write(addr, 0x01, 0x0000, (u16)(pma & ~0x0800U));
		mdelay(20);
	}

	if (id1 == 0x001c && ((id2 & 0xfc00) == 0xc800)) {
		bool copper_up;

		g_lan1.phy_kind = ((id2 & 0xfff0) == 0xc830) ? PHY_KIND_RTL8226 : PHY_KIND_RTL8221B;
		if (g_lan1.topo_probed) {
			zx_rtl822x_config_serdes(addr, g_lan1.zx201_present);
			if (g_lan1.zx201_present) {
				(void)zx_mdio_c45_modify(addr, 0x01, 0x0000, 0x0800, 0x0800);
				mdelay(22);
				(void)zx_mdio_c45_modify(addr, 0x01, 0x0000, 0x0800, 0x0000);
				mdelay(20);
			}
		}

		(void)zx_mdio_c45_read(addr, 1, 0x0001);
		st   = zx_mdio_c45_read(addr, 1, 0x0001);
		a402 = zx_mdio_c45_read(addr, 0x1f, 0xa402);
		copper_up = ((st >= 0 && (st & BIT(2))) || (a402 >= 0 && (a402 & BIT(2))));

		an = zx_mdio_c45_read(addr, 0x07, 0x0000);
		if (!copper_up && ((pma >= 0 && (pma & 0x0800)) || (an >= 0 && !(an & 0x1000))))
			(void)zx_mdio_c45_modify(addr, 0x07, 0x0000, 0x1000, 0x1200);
	} else {
		if (id1 == 0x4f51 && (id2 & 0xfff0) == 0xea10) {
			g_lan1.phy_kind = PHY_KIND_YT8821;
			if (g_lan1.topo_probed)
				zx_yt8821_config_serdes(addr, g_lan1.zx201_present);
		} else if (id1 == 0x67c9 || id1 == 0xc133) {
			g_lan1.phy_kind = PHY_KIND_MXL_GPY;
		} else {
			g_lan1.phy_kind = PHY_KIND_GEN_C45;
		}

		(void)zx_mdio_c45_read(addr, 1, 0x0001);
		st = zx_mdio_c45_read(addr, 1, 0x0001);
		if (st < 0 || st >= 0xffff || !(st & BIT(2))) {
			(void)zx_mdio_c45_modify(addr, 0x07, 0x0000, 0x1200, 0x1200);
			if (g_lan1.phy_kind == PHY_KIND_YT8821) {
				int bmcr = zx_mdio_c22_diag_read(addr, 0x00);
				if (bmcr >= 0 && bmcr < 0xffff && ((bmcr & 0x0800) || !(bmcr & 0x1000)))
					(void)zx_mdio_c22_write_ext(addr, 0x00,
								    (u16)(((u16)bmcr & ~0x0800U) | 0x1200U));
			}
		}
	}

	g_lan1.phy_ready = true;
	return 0;
}

bool zx279201_lan1_probe_topology(void)
{
	if (!g_lan1.admin_enabled)
		return false;
	if (g_lan1.topo_probed)
		return g_lan1.zx201_present;

	g_lan1.topo_probed = true;
#if BOARD_HAS_ZX279201
	{
		static const u8 cfgs[2] = {
			BOARD_SSP0_CFG_DEFAULT,
			(BOARD_SSP0_CFG_DEFAULT == 0x7aU) ? 0x78U : 0x7aU
		};
		unsigned int i;

		g_lan1.zx201_present   = false;
		g_lan1.direct_soc_mode = false;

		for (i = 0; i < ARRAY_SIZE(cfgs); i++) {
			u32 r4c = 0;
			zx_ssp0_hw_init(cfgs[i]);
			if (zx201_read(0x4cU, &r4c) == 0)
				g_lan1.ssp_probe_4c[i] = r4c;
			if (!g_lan1.zx201_present && zx201_verify_read_path(r4c)) {
				(void)zx201_read(0x00U, &g_lan1.ssp_probe_00);
				(void)zx201_read(0x38U, &g_lan1.ssp_probe_38);
				(void)zx201_read(0x0700e4U, &g_lan1.ssp_probe_e4);
				zx201_disable_pon();
				g_lan1.zx201_present = true;
				break;
			}
		}

		if (!g_lan1.zx201_present) {
			u32 c1 = zx_board_stock_lsp1_14();

			writel(0, (void __iomem *)(ZX_SSP0_BASE + 0x04));
			writel(c1, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));
			/* Restore stock p1-0..p1-4 pinmux (protects GPIO16 PHY_RST on non-201 boards) */
			writel(zx_board_stock_pinctrl_mux(1U), (void __iomem *)(ZX_PINCTRL_BASE + 0x04));
			g_lan1.ssp_ready = false;
			g_ssp0_touched   = false;
#if ZX_HAS_DIRECT_SOC_LAN1
			g_lan1.direct_soc_mode = true;
#endif
		}
	}
#else
	g_lan1.zx201_present   = false;
	g_lan1.direct_soc_mode = true;
#endif

	if (g_lan1.phy_ready && zx_phy_is_realtek(g_lan1.phy_kind))
		zx_rtl822x_config_serdes(g_lan1.phy_addr, g_lan1.zx201_present);
	else if (g_lan1.phy_ready && g_lan1.phy_kind == PHY_KIND_YT8821)
		zx_yt8821_config_serdes(g_lan1.phy_addr, g_lan1.zx201_present);

	return g_lan1.zx201_present;
}

void zx279201_lan1_early_init(void)
{
	if (g_lan1.admin_enabled) {
		(void)zx279201_lan1_probe_topology();
		(void)zx_lan1_phy_init();
	}
}

static const char *zx_lan1_phy_name(u8 kind)
{
	switch (kind) {
	case PHY_KIND_RTL8226:  return "RTL8226";
	case PHY_KIND_RTL8221B: return "RTL8221B";
	case PHY_KIND_YT8821:   return "YT8821";
	case PHY_KIND_MXL_GPY:  return "MxL-GPY";
	case PHY_KIND_ZX279051: return "ZX279051";
	case PHY_KIND_GEN_C45:  return "C45-2G5";
	default:                return "none";
	}
}

static bool zx_lan1_poll_phy(u32 *speed_out, u8 *duplex_out, bool *is_2500basex_out)
{
	u8 addr = g_lan1.phy_addr;
	int st2;
	u32 speed = 1000;
	u8 duplex = 1;
	bool is_2g5 = false;

	if (g_lan1.phy_kind == PHY_KIND_ZX279051) {
		int ge_st = zx_mdio_c22_diag_read(addr, ZX279051_GE_STATUS_REG);
		u8 code;

		if (ge_st < 0 || !(ge_st & ZX279051_GE_LINK_BIT)) {
			if (g_lan1.zx051_host_code != 0xffU) {
				(void)zx279051_apb_write(addr, 84U, 1024U);
				g_lan1.zx051_host_code = 0xffU;
			}
			return false;
		}
		code = (u8)(((unsigned int)ge_st >> 7) & 0x7U);
		if (code > 6U)
			return false;
		/* ZX279051 has no rate-adapter: use real speed code (6=2500BASE-X, 0..5=1G SGMII) */
		if (g_lan1.zx051_host_code != code) {
			if (zx279051_host_bringup(addr, code))
				return false;
			g_lan1.zx051_host_code = code;
		}
		switch ((ge_st >> 7) & 0x7) {
		case 6:  speed = 2500; break;
		case 4:
		case 5:  speed = 1000; break;
		case 2:
		case 3:  speed = 100;  break;
		default: speed = 10;   break;
		}
		duplex = (((ge_st >> 7) & 1) || ((ge_st >> 7) & 7) == 6) ? 1U : 0U;
		is_2g5 = (code == 6U);
		*speed_out = speed;
		*duplex_out = duplex;
		*is_2500basex_out = is_2g5;
		return true;
	}

	(void)zx_mdio_c45_read(addr, 1, 0x0001);
	st2 = zx_mdio_c45_read(addr, 1, 0x0001);

	if (zx_phy_is_realtek(g_lan1.phy_kind)) {
		int r_a402 = zx_mdio_c45_read(addr, 0x1f, 0xa402);
		int r_a434, r_7580;

		if (r_a402 >= 0 && !(r_a402 & BIT(2)))
			r_a402 = zx_mdio_c45_read(addr, 0x1f, 0xa402);
		if ((st2 < 0 || !(st2 & BIT(2))) && (r_a402 < 0 || !(r_a402 & BIT(2))))
			return false;

		r_a434 = zx_mdio_c45_read(addr, 0x1f, 0xa434);
		if (r_a434 < 0)
			return false;

		duplex = (u8)((r_a434 >> 3) & 1);
		switch (r_a434 & 0x0630) {
		case 0x0210:
		case 0x0400:
			speed = 2500;
			is_2g5 = true;
			break;
		case 0x0020:
		case 0x0230:
			speed = 1000;
			is_2g5 = false;
			break;
		case 0x0010:
			speed = 100;
			is_2g5 = false;
			break;
		default:
			speed = 10;
			is_2g5 = false;
			break;
		}
		r_7580 = zx_mdio_c45_read(addr, 0x1e, 0x7580);
		if (r_7580 >= 0) {
			u16 m = (u16)(r_7580 & 0x3f);
			if (m == 0x12U || m == 0x16U || m == 0x1fU)
				is_2g5 = true;
			else if (m == 0x02U)
				is_2g5 = false;
			else if (g_lan1.zx201_present)
				is_2g5 = true;
		} else if (g_lan1.zx201_present) {
			is_2g5 = true;
		}
	} else if (g_lan1.phy_kind == PHY_KIND_MXL_GPY) {
		int bmsr, miistat;

		/* MxL GPY211C real negotiated link/speed/duplex is in C22 PHY_MIISTAT (0x18):
		 * BIT(10)=link, BIT(3)=full-duplex, [2:0]: 0=10M, 1=100M, 2=1000M, 4=2500M.
		 * Double-read C22 BMSR (0x01) as in Linux genphy_update_link().
		 */
		(void)zx_mdio_c22_diag_read(addr, 0x01);
		bmsr = zx_mdio_c22_diag_read(addr, 0x01);
		miistat = zx_mdio_c22_diag_read(addr, 0x18);
		if (miistat >= 0 && miistat < 0xffff) {
			bool up = !!(miistat & BIT(10));
			if (!up && bmsr >= 0 && bmsr < 0xffff && (bmsr & BIT(2)))
				up = true;
			if (!up)
				return false;
			duplex = (u8)((miistat >> 3) & 1);
			switch (miistat & 0x7) {
			case 4:
				speed = 2500;
				is_2g5 = true;
				break;
			case 2:
				speed = 1000;
				is_2g5 = false;
				break;
			case 1:
				speed = 100;
				is_2g5 = false;
				break;
			default:
				speed = 10;
				is_2g5 = false;
				break;
			}
		} else {
			if (st2 < 0 || !(st2 & BIT(2)))
				return false;
			speed = 2500;
			duplex = 1;
			is_2g5 = true;
		}
	} else if (g_lan1.phy_kind == PHY_KIND_YT8821) {
		int ssr;

		/* Motorcomm YT8821 negotiated copper status in UTP space (0xA000=0)
		 * C22 YTPHY_SPECIFIC_STATUS_REG (0x11): BIT(10)=link, BIT(13)=duplex,
		 * ((0x3<<14)|BIT(9)): BIT(9)=2500M, 2<<14=1000M, 1<<14=100M, 0=10M.
		 */
		zx_yt8821_ext_modify(addr, 0xa000U, 0x0002U, 0x0000U);
		ssr = zx_mdio_c22_diag_read(addr, 0x11);
		if (ssr >= 0 && ssr < 0xffff) {
			if (!(ssr & BIT(10)))
				return false;
			duplex = (u8)((ssr >> 13) & 1);
			switch (ssr & ((0x3 << 14) | BIT(9))) {
			case BIT(9):
				speed = 2500;
				is_2g5 = true;
				break;
			case (0x2 << 14):
				speed = 1000;
				is_2g5 = g_lan1.zx201_present;
				break;
			case (0x1 << 14):
				speed = 100;
				is_2g5 = g_lan1.zx201_present;
				break;
			default:
				speed = 10;
				is_2g5 = g_lan1.zx201_present;
				break;
			}
		} else {
			if (st2 < 0 || !(st2 & BIT(2)))
				return false;
			speed = 2500;
			duplex = 1;
			is_2g5 = true;
		}
	} else {
		int pma_ctrl;

		if (st2 < 0 || !(st2 & BIT(2)))
			return false;
		pma_ctrl = zx_mdio_c45_read(addr, 1, 0x0000);
		duplex = 1;
		is_2g5 = false;
		if (pma_ctrl >= 0) {
			if (((pma_ctrl & 0x2040) == 0x2040) && ((pma_ctrl & 0x207c) == 0x2058)) {
				speed = 2500;
				is_2g5 = true;
			} else if (pma_ctrl & BIT(6)) {
				speed = 1000;
			} else if (pma_ctrl & BIT(13)) {
				speed = 100;
			} else {
				speed = 10;
			}
		}
	}

	*speed_out = speed;
	*duplex_out = duplex;
	*is_2500basex_out = is_2g5;
	return true;
}

bool zx279201_lan1_sync(bool verbose, u32 *speed_out, u8 *duplex_out)
{
	u32 speed = 0;
	u8 duplex = 1;
	bool is_2g5 = false;

	if (!g_lan1.admin_enabled)
		return false;

	if (!g_lan1.topo_probed)
		(void)zx279201_lan1_probe_topology();

	if (!g_lan1.trunk_inited) {
		g_lan1.trunk_inited = true;
#if BOARD_HAS_ZX279201
		if (g_lan1.zx201_present) {
			(void)zx_lan1_phy_init();
			zx201_disable_pon();
			zx201_disable_ports();
			/* 10GBASE-R CPU trunk alone determines trunk_ready; RJ45 may be unplugged at cold boot */
			if (zx201_configure_cpu_port() == 0 &&
			    zx201_configure_rj45_port(true, 2500U, 1U, false, false) == 0 &&
			    zx_soc_init_10g_trunk() == 0) {
				g_lan1.trunk_ready     = true;
				g_lan1.xmac3_up        = false;
				g_lan1.xmac3_cfg_valid = true;
				g_lan1.is_2500basex    = true;
				g_lan1.xmac3_speed     = 2500U;
				g_lan1.xmac3_duplex    = 1U;
				printf("zx_eth: lan1 ZX279201(0x%04x,r00=0x%x,0x%x) 10G+UNI57 (%s@0x%x 0x%x)\n",
				       g_lan1.zx201_id, g_lan1.ssp_probe_00, g_lan1.ssp_cfg,
				       zx_lan1_phy_name(g_lan1.phy_kind),
				       g_lan1.phy_addr, g_lan1.phy_id);
			} else {
				zx201_disable_ports();
				return false;
			}
		} else
#endif
		{
#if ZX_HAS_DIRECT_SOC_LAN1
			if (zx_lan1_phy_init() == 0) {
				g_lan1.direct_soc_mode = true;
				g_lan1.trunk_ready     = true;
				printf("zx_eth: lan1 Direct-SoC (%s@0x%x 0x%x XMAC%u hw=%u)\n",
				       zx_lan1_phy_name(g_lan1.phy_kind), g_lan1.phy_addr,
				       g_lan1.phy_id, BOARD_PRIMARY_XMAC, BOARD_PRIMARY_HW_PORT);
			} else
#endif
			{
				return false;
			}
		}
	}

	if (!g_lan1.trunk_ready || !g_lan1.phy_ready)
		return false;

	if (!zx_lan1_poll_phy(&speed, &duplex, &is_2g5)) {
		zx_board_led_set_role(ZX_LED_LAN1, false);
		if (ZX_HAS_DIRECT_SOC_LAN1 && g_lan1.direct_soc_mode && g_lan1.xmac3_up) {
			ulong xmac = ZX_NPPT_BASE + ZX_ACTIVE_XMAC_OFF;
			writel(0, (void __iomem *)(ZX_NPPT_BASE + ZX_ACTIVE_SOPC_SEND));
			writel(readl((void __iomem *)(xmac + 0x10)) & ~1U, (void __iomem *)(xmac + 0x10));
			writel(readl((void __iomem *)(xmac + 0x00)) & ~1U, (void __iomem *)(xmac + 0x00));
		}
		g_lan1.xmac3_up = false;
		if (verbose)
			printf("  lan1 (2.5G %s/XMAC%u, hw=%u, %s@0x%x): down\n",
			       g_lan1.direct_soc_mode ? "Direct-SoC" : "ZX279201-UNI57",
			       BOARD_PRIMARY_XMAC, BOARD_PRIMARY_HW_PORT,
			       zx_lan1_phy_name(g_lan1.phy_kind), g_lan1.phy_addr);
		return false;
	}

	zx_board_led_set_role(ZX_LED_LAN1, true);

#if ZX_HAS_DIRECT_SOC_LAN1
	if (g_lan1.direct_soc_mode) {
		bool need_soc = (!g_lan1.xmac3_up || g_lan1.speed != speed ||
				 g_lan1.duplex != duplex || g_lan1.is_2500basex != is_2g5 ||
				 !(readl((void __iomem *)(ZX_NPPT_BASE + 0x84UL)) & ZX_ACTIVE_LINK_BIT));
		if (need_soc) {
			int sret = zx_soc_setup_direct_xmac(is_2g5, speed, duplex);
			if (sret) {
				g_lan1.xmac3_up = false;
				if (verbose)
					printf("  lan1 (Direct-SoC/XMAC%u, hw=%u): %s PCS lock failed (%d)\n",
					       BOARD_PRIMARY_XMAC, BOARD_PRIMARY_HW_PORT,
					       is_2g5 ? "2500base-x" : "sgmii", sret);
				return false;
			}
			g_lan1.xmac3_up = true;
		}
	} else
#endif
	{
#if BOARD_HAS_ZX279201
		u32 tgt_spd = is_2g5 ? 2500U : speed;
		u8  tgt_dup = is_2g5 ? 1U : duplex;
		bool sgmii_an = !is_2g5 && zx_phy_uses_sgmii_an(g_lan1.phy_kind);
		u32 b21 = 0;
		bool pcs_up = (zx201_read(0x000b0021U, &b21) == 0) && !!(b21 & BIT(1));
		bool changed = (!g_lan1.xmac3_cfg_valid || g_lan1.is_2500basex != is_2g5 ||
				g_lan1.xmac3_speed != tgt_spd || g_lan1.xmac3_duplex != tgt_dup);

		/* Match ZWRT zx201_rj45_sync_work_fn: re-arm on mode/speed change, PCS down, or SGMII reconnect */
		if (changed || !pcs_up || (!g_lan1.xmac3_up && !is_2g5)) {
			int xret = zx201_configure_rj45_port(is_2g5, tgt_spd, tgt_dup, sgmii_an, true);
			if (xret) {
				g_lan1.xmac3_up = false;
				zx_board_led_set_role(ZX_LED_LAN1, false);
				if (verbose)
					printf("  lan1 (ZX279201-UNI57): XMAC3 %s %uM/%s sync pending (%d)\n",
					       is_2g5 ? "2500base-x" : "sgmii", tgt_spd,
					       tgt_dup ? "Full" : "Half", xret);
				return false;
			}
			g_lan1.xmac3_cfg_valid = true;
			g_lan1.xmac3_speed     = tgt_spd;
			g_lan1.xmac3_duplex    = tgt_dup;
		}
		g_lan1.xmac3_up = true;
#endif
	}

	g_lan1.speed        = speed;
	g_lan1.duplex       = duplex;
	g_lan1.is_2500basex = is_2g5;

	if (speed_out)
		*speed_out = g_lan1.speed;
	if (duplex_out)
		*duplex_out = g_lan1.duplex;
	if (verbose)
		printf("  lan1 (2.5G %s/XMAC%u, hw=%u, %s@0x%x): UP %uM/%s (%s)\n",
		       g_lan1.direct_soc_mode ? "Direct-SoC" : "ZX279201-UNI57",
		       BOARD_PRIMARY_XMAC, BOARD_PRIMARY_HW_PORT,
		       zx_lan1_phy_name(g_lan1.phy_kind), g_lan1.phy_addr,
		       g_lan1.speed, g_lan1.duplex ? "Full" : "Half",
		       g_lan1.is_2500basex ? "2500base-x" : "sgmii");
	return true;
}

#if BOARD_HAS_ZX279201
static void zx_ssp0_wait_idle_and_drain(void)
{
	u32 n;
	int t;

	writel(0U, (void __iomem *)(ZX_SSP0_BASE + 0x04));
	dsb();
	for (t = 250; t > 0; t--) {
		if (!((readl((void __iomem *)(ZX_SSP0_BASE + 0x04)) |
		       readl((void __iomem *)(ZX_SSP0_BASE + 0x14))) & BIT(4)))
			break;
		udelay(1);
	}
	n = (readl((void __iomem *)(ZX_SSP0_BASE + 0x14)) >> 5) & 0x1fU;
	while (n--)
		(void)readb((void __iomem *)(ZX_SSP0_BASE + 0x0c));
	writel(0U, (void __iomem *)(ZX_SSP0_BASE + 0x04));
	dsb();
	udelay(50);
}

static void zx_ssp0_switch_crm_gated(u32 from_crm, u32 to_crm)
{
	writel(from_crm & ~0x02U, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));
	dsb();
	udelay(50);
	writel(to_crm & ~0x02U, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));
	dsb();
	udelay(50);
	writel(to_crm, (void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));
	dsb();
	udelay(100);
}

static noinline void zx_ssp0_align_fifo_mod32(void)
{
	int guard;

	if (!g_lan1.ssp_ready)
		return;
	zx_ssp0_wait_idle_and_drain();
	if (g_lan1.zx201_present && ((g_ssp0_tx_bytes & 0x7U) == 0U)) {
		for (guard = 0; guard < 4 && (g_ssp0_tx_bytes & 0x1fU) != 0U; guard++) {
			u32 dummy = 0;
			if (zx201_read(0x00000000U, &dummy))
				break;
		}
	}
	if ((g_ssp0_tx_bytes & 0x1fU) != 0U) {
		u32 rem = (32U - (g_ssp0_tx_bytes & 0x1fU)) & 0x1fU;
		zx_pinctrl_decouple_ssp0_pads();
		while (rem > 0U) {
			u32 step = (rem > 8U) ? 8U : rem;
			if (zx_ssp0_xfer_n(NULL, NULL, step))
				break;
			rem -= step;
		}
		zx_pinctrl_mux_ssp0();
	}
	zx_ssp0_wait_idle_and_drain();
}
#endif

static void zx_soc_xpcs_restore_por(bool pulse_10g_lpower)
{
	if (!(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44)) & ZX_ACTIVE_XPCS_CLK))
		return;
	(void)zx_soc_xpcs_init();
	xpcs_write(3, 0x8005, 0x0000);
	xpcs_modify(3, 0x8000, 0x0044, 0x0000);
	xpcs_modify(3, 0x8004, 0x0001, 0x0000);
	xpcs_modify(1, 0x0000, 0x2800, 0x0000);
	xpcs_write(0x1f, 0x8001, 0x0000);
	xpcs_write(0x1f, 0x8000, 0x0000);
	xpcs_write(0x1f, 0x0000, 0x0000);
	xpcs_write(3, 0x0007, 0x0000);
	if (pulse_10g_lpower) {
		xpcs_write(3, 0x0000, 0x0c40);
		udelay(1050);
	}
	xpcs_write(3, 0x0000, 0x0440);
	udelay(1000);
	(void)xpcs_read(3, 0x0001);
	(void)xpcs_read(3, 0x0001);
}

static noinline void zx279201_lan1_stop_hw(bool for_linux)
{
	ulong xmac = ZX_NPPT_BASE + ZX_ACTIVE_XMAC_OFF;
	bool keep_10g_serdes = false;
	u32 top44 = readl((void __iomem *)(ZX_TOPCRM_BASE + 0x44));
	u32 top48 = readl((void __iomem *)(ZX_TOPCRM_BASE + 0x48));

	if (((top44 & 0x11U) == 0x11U) && (top48 & ZX_ACTIVE_XMAC_RST)) {
		writel(0, (void __iomem *)(ZX_NPPT_BASE + ZX_ACTIVE_SOPC_SEND));
		writel(readl((void __iomem *)(xmac + 0x10)) & ~1U, (void __iomem *)(xmac + 0x10));
		writel(readl((void __iomem *)(xmac + 0x00)) & ~1U, (void __iomem *)(xmac + 0x00));
	}

	if (top44 & ZX_ACTIVE_XPCS_CLK)
		xpcs_modify(3, 0x8005, 0x0010, 0x0000);

	if (for_linux && g_lan1.phy_ready && g_lan1.phy_kind != PHY_KIND_ZX279051) {
		int pma = zx_mdio_c45_read(g_lan1.phy_addr, 0x01, 0x0000);
		if (pma >= 0 && (pma & 0x0800))
			(void)zx_mdio_c45_write(g_lan1.phy_addr, 0x01, 0x0000, (u16)(pma & ~0x0800U));
	}

#if BOARD_HAS_ZX279201
	if (for_linux && !g_lan1.topo_probed)
		(void)zx279201_lan1_probe_topology();
	if (g_lan1.ssp_ready && g_lan1.zx201_present) {
		zx201_disable_pon();
		if (for_linux && g_lan1.ssp_probe_38 != 0U)
			(void)zx201_write(0x00000038U, g_lan1.ssp_probe_38 & ~0x40U);
		zx201_disable_ports();
		(void)zx201_update_bits(0x00080054U, 1U, 0U);
		if (for_linux) {
			static const struct { u32 reg; u16 mask; } zpcs[] = {
				{ 0x01fc0000U, 0x1000U }, { 0x01fe0004U, 0x001fU },
				{ 0x01fe0000U, 0x0204U }, { 0x018e0000U, 0x0004U },
				{ 0x01840000U, 0x2800U }, { 0x018c0000U, 0x2800U },
			};
			u32 r54 = 0, rd0 = 0;
			unsigned int i;
			int t;

			for (i = 0; i < ARRAY_SIZE(zpcs); i++)
				(void)zx201_update_bits(zpcs[i].reg, zpcs[i].mask, 0U);

			zx_soc_route_xmac_to_xpcs();
			writel(0, (void __iomem *)(ZX_NPPT_BASE + 0x019cUL));
			writel(0x3U, (void __iomem *)(ZX_NPPT_BASE + 0x2438UL));
			if (((readl((void __iomem *)ZX_UNI_SERDES_RST_REG) & 0x30U) != 0x30U) ||
			    !(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x54)) & 1U) ||
			    !(readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xd0)) & 1U)) {
				(void)zx_soc_uni_serdes_power_on(0);
				udelay(2200);
			}
			if (zx201_read(0x00070054U, &r54) || zx201_read(0x000700d0U, &rd0) ||
			    !(r54 & 1U) || !(rd0 & 1U)) {
				(void)zx201_enable_cpu_10g_serdes();
			} else {
				(void)zx201_write(0x010c001cU, 0U);
				(void)zx201_pcs_restart(0x010c0000U);
			}
			for (t = 60; t > 0; t--) {
				if (zx201_read(0x000700e4U, &g_zx201_end_e4) == 0 && (g_zx201_end_e4 & BIT(1)))
					break;
				udelay(1000);
			}
			for (t = 40; t > 0; t--) {
				if (zx201_read(0x000b0021U, &g_zx201_end_b21) == 0 && (g_zx201_end_b21 & BIT(0)))
					break;
				udelay(1000);
			}
			zx_soc_xpcs_restore_por(true);
			keep_10g_serdes = true;
		} else {
			(void)zx201_update_bits(0x00070054U, 1U, 0U);
		}
	} else if (for_linux) {
		zx_soc_xpcs_restore_por(false);
	}
	if (g_lan1.ssp_ready && !for_linux)
		zx_ssp0_align_fifo_mod32();
	if (for_linux) {
		if (g_lan1.ssp_ready)
			zx_ssp0_wait_idle_and_drain();
		if (g_ssp0_touched) {
			u32 c25, c1;

			writel(readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38)) | 0x00b00000U,
			       (void __iomem *)(ZX_TOPCRM_BASE + 0x38));
			zx_pinctrl_mux_ssp0();
			if (g_lan1.ssp_ready)
				zx_ssp0_align_fifo_mod32();

			c25 = (readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x14)) &
			       ~(SSP0_CLK_MUX_BIT | SSP0_CLK_DIV_MASK)) | SSP0_CLK_DIV_500KHZ | 0x1bU;
			zx_ssp0_crm_pulse(c25, 0x18U, 400U);

			c1 = zx_board_stock_lsp1_14();
			zx_ssp0_switch_crm_gated(c25, c1);
			zx_ssp0_crm_pulse(c1, 0x18U, 400U);

			zx_ssp0_crm_pulse(c1, 0x10U, 400U);
			if (readl((void __iomem *)(ZX_SSP0_BASE + 0x14)) != 0x0000400aU)
				zx_ssp0_crm_pulse(c1, 0x18U, 400U);

			writel(0x00000070U, (void __iomem *)(ZX_SSP0_BASE + 0x08));
			writel(0x00000330U, (void __iomem *)(ZX_SSP0_BASE + 0x10));
			writel(0x00000004U, (void __iomem *)(ZX_SSP0_BASE + 0x04));
			dsb();
			udelay(20);
			g_ssp0_tx_bytes = 0U;
		}
		g_lan1.ssp_ready = false;
	}
#else
	if (for_linux)
		zx_soc_xpcs_restore_por(false);
#endif

	if (!keep_10g_serdes)
		zx_soc_uni_serdes_disable();

	zx_board_led_set_role(ZX_LED_LAN1, false);
	g_lan1.topo_probed     = false;
	g_lan1.trunk_inited    = false;
	g_lan1.zx201_present   = false;
	g_lan1.direct_soc_mode = false;
	g_lan1.trunk_ready     = false;
	g_lan1.phy_ready       = false;
	g_lan1.xmac3_up        = false;
	g_lan1.xmac3_cfg_valid = false;
	g_lan1.zx051_host_code = 0xffU;
}

void zx279201_format_ssp_diag(char *buf, size_t cap)
{
	u32 crm14 = readl((void __iomem *)(ZX_LSP1_CRM_BASE + 0x14));
#if BOARD_HAS_ZX279201
	if ((readl((void __iomem *)(ZX_TOPCRM_BASE + 0x38)) & BIT(23)) && ((crm14 & 0x11U) == 0x11U)) {
		snprintf(buf, cap,
			 "crm14=%08x ssp=%x/%x/%x/%x top70=%08x sd=%x z201=%x/%x",
			 crm14,
			 readl((void __iomem *)(ZX_SSP0_BASE + 0x04)),
			 readl((void __iomem *)(ZX_SSP0_BASE + 0x08)),
			 readl((void __iomem *)(ZX_SSP0_BASE + 0x10)),
			 readl((void __iomem *)(ZX_SSP0_BASE + 0x14)),
			 readl((void __iomem *)ZX_UNI_SERDES_RST_REG),
			 readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x54)),
			 g_zx201_end_e4, g_zx201_end_b21);
		return;
	}
#endif
	snprintf(buf, cap, "crm14=%08x", crm14);
}

void zx279201_lan1_quiesce_for_linux(void)
{
	g_lan1.admin_enabled = true;
	zx279201_lan1_stop_hw(true);
}

int zx279201_lan1_set_enabled(bool en)
{
	if (!en) {
		zx279201_lan1_stop_hw(false);
		g_lan1.admin_enabled = false;
		return 0;
	}
	g_lan1.admin_enabled = true;
	g_lan1.topo_probed   = false;
	g_lan1.trunk_inited  = false;
	return 0;
}

void zx279201_lan1_get_diag(struct zx_lan1_diag *out)
{
	if (!out)
		return;
	memset(out, 0, sizeof(*out));
	out->enabled         = g_lan1.admin_enabled;
	out->probed          = g_lan1.zx201_present;
	out->direct_soc      = g_lan1.direct_soc_mode;
	out->trunk_up        = g_lan1.trunk_ready;
	out->link_up         = g_lan1.xmac3_up;
	out->is_2500basex    = g_lan1.is_2500basex;
	out->phy_addr        = g_lan1.phy_addr;
	out->phy_kind        = g_lan1.phy_kind;
	out->ssp_cfg_used    = g_lan1.ssp_cfg;
	out->zx201_id        = g_lan1.zx201_id;
	out->phy_id          = g_lan1.phy_id;
	out->speed           = g_lan1.speed;
	out->duplex          = g_lan1.duplex;
	out->ssp_probe_4c[0] = g_lan1.ssp_probe_4c[0];
	out->ssp_probe_4c[1] = g_lan1.ssp_probe_4c[1];
	out->ssp_probe_4c[2] = g_lan1.ssp_probe_4c[2];
	out->ssp_probe_00    = g_lan1.ssp_probe_00;
	out->ssp_probe_38    = g_lan1.ssp_probe_38;
	out->ssp_probe_e4    = g_lan1.ssp_probe_e4;
#if BOARD_IS_ZX279132
	out->soc_serdes_cc   = readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x200));
	out->soc_serdes_pll  = readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x294));
	out->soc_serdes_cdr  = readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0x26c));
#else
	out->soc_serdes_cc   = readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xcc));
	out->soc_serdes_pll  = readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xd0));
	out->soc_serdes_cdr  = readl((void __iomem *)(ZX_UNI_SERDES_BASE + 0xe4));
#endif
	out->nppt_pcs_stat   = readl((void __iomem *)(ZX_NPPT_BASE + 0x84UL));
#if BOARD_HAS_ZX279201
	if (g_lan1.ssp_ready && g_lan1.zx201_present) {
		(void)zx201_read(0x000700d0U, &out->zx201_serdes_pll);
		(void)zx201_read(0x000700e4U, &out->zx201_serdes_cdr);
		(void)zx201_read(0x000b0021U, &out->zx201_link_stat);
	}
#endif
}
