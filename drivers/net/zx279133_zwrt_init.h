/* SPDX-License-Identifier: GPL-2.0+ */
/* Auto-extracted verbatim from ZWRT ZX279133 (patches 320..360 + 405 + 406 + 431) */
#ifndef _ZX279133_ZWRT_INIT_H_
#define _ZX279133_ZWRT_INIT_H_

#include <errno.h>
#include <malloc.h>
#include <net.h>
#include <div64.h>
#include <u-boot/crc.h>
#include <linux/types.h>
#include <linux/bitops.h>
#include <linux/bitfield.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <asm/io.h>
#include <asm/unaligned.h>
#include "../../board/zte/zx27913x/zx27913x.h"

#ifndef BIT_ULL
#define BIT_ULL(nr) (1ULL << (nr))
#endif
#ifndef GENMASK_ULL
#define GENMASK_ULL(h, l) (((~0ULL) - (1ULL << (l)) + 1) & (~0ULL >> (63 - (h))))
#endif
#ifndef DIV_ROUND_CLOSEST_ULL
#define DIV_ROUND_CLOSEST_ULL(x, divisor) (((unsigned long long)(x) + ((unsigned long long)(divisor) / 2ULL)) / (unsigned long long)(divisor))
#endif
#ifndef DIV_ROUND_UP_ULL
#define DIV_ROUND_UP_ULL(ll, d) (((unsigned long long)(ll) + (unsigned long long)(d) - 1ULL) / (unsigned long long)(d))
#endif
#ifndef upper_32_bits
#define upper_32_bits(n) ((u32)(((n) >> 16) >> 16))
#endif
#ifndef lower_32_bits
#define lower_32_bits(n) ((u32)((n) & 0xffffffffU))
#endif
#ifndef READ_ONCE
#define READ_ONCE(x) (x)
#endif
#ifndef WRITE_ONCE
#define WRITE_ONCE(x, val) ((x) = (val))
#endif
#ifndef rcu_access_pointer
#define rcu_access_pointer(p) (p)
#endif
#ifndef rcu_read_lock
#define rcu_read_lock() do { } while (0)
#endif
#ifndef rcu_read_unlock
#define rcu_read_unlock() do { } while (0)
#endif
#ifndef test_bit
#define test_bit(nr, addr) (((*(const unsigned long *)(addr)) >> (nr)) & 1UL)
#endif
#ifndef wmb
#define wmb() dsb()
#endif
#ifndef ESTALE
#define ESTALE 116
#endif
#ifndef ZX279133_FAST_STAT_COUNTERS
#define ZX279133_FAST_STAT_COUNTERS 2048
#endif
#ifndef ZX279133_WAN_PORT_NONE
#define ZX279133_WAN_PORT_NONE 0xffU
#endif

static noinline __maybe_unused u64 __zwrt_get_be64(const void *ptr)
{
	const u8 *b = (const u8 *)ptr;
	u64 v = 0;
	int i;
	for (i = 0; i < 8; i++)
		v = (v << 8) | b[i];
	return v;
}
#undef get_unaligned_be64
#define get_unaligned_be64(p) __zwrt_get_be64(p)

#undef iowrite16be
#define iowrite16be(v, addr) writew(__cpu_to_be16((u16)(v)), (void __iomem *)(addr))
#undef memset_io
#define memset_io(a, c, n)   memset((void *)(a), (c), (n))
#undef ether_addr_copy
#define ether_addr_copy(dst, src) memcpy((dst), (src), 6)
#undef is_valid_ether_addr
#define is_valid_ether_addr(a)    is_valid_ethaddr(a)
#undef ether_addr_equal
#define ether_addr_equal(a, b)    (memcmp((a), (b), 6) == 0)

static inline void eth_addr_inc(u8 *addr)
{
	u64 u = 0;
	int k;

	for (k = 0; k < 6; k++)
		u = (u << 8) | addr[k];
	u++;
	for (k = 5; k >= 0; k--) {
		addr[k] = (u8)(u & 0xffU);
		u >>= 8;
	}
}

#define usleep_range(a, b) udelay(a)
#define fsleep(a)          udelay(a)
#define msleep(a)          mdelay(a)
#define cond_resched()     zx_wdt_pet_all()
#define mutex_lock(x)      do { (void)(x); } while (0)
#define mutex_unlock(x)    do { (void)(x); } while (0)
#define spin_lock_bh(x)    do { (void)(x); } while (0)
#define spin_unlock_bh(x)  do { (void)(x); } while (0)
#define spin_lock(x)       do { (void)(x); } while (0)
#define spin_unlock(x)     do { (void)(x); } while (0)

#define dev_err(d, fmt, ...)             do { (void)(d); } while (0)
static inline int __zwrt_ep(int e) { return e; }
#define dev_err_probe(d, err, fmt, ...)  __zwrt_ep(err)
#define zx279133_bmu_restore(eth) do { (void)(eth); } while (0)
#define zx279133_dma_restore(eth) do { (void)(eth); } while (0)
#define zx279133_greg_restore(eth) do { (void)(eth); } while (0)
#define zx279133_np_reset_restore(eth) do { (void)(eth); } while (0)
#define zx279133_nppu_early_restore(eth) do { (void)(eth); } while (0)
#define zx279133_nppu_late_restore(eth) do { (void)(eth); } while (0)
#define zx279133_ppu_cluster_runtime_restore(eth) do { (void)(eth); } while (0)
#define zx279133_ppu_mcode_restore(eth) do { (void)(eth); } while (0)
#define zx279133_qmg_restore(eth) do { (void)(eth); } while (0)
#define zx279133_red_np1_restore(eth) do { (void)(eth); } while (0)
#define zx279133_red_restore(eth) do { (void)(eth); } while (0)
#define zx279133_sdet_restore(eth) do { (void)(eth); } while (0)
#define zx279133_se_frontend_restore(eth) do { (void)(eth); } while (0)
#define zx279133_sipc_final_restore(eth) do { (void)(eth); } while (0)
#define zx279133_smct_restore(eth) do { (void)(eth); } while (0)
#define zx279133_sopc_restore(eth) do { (void)(eth); } while (0)
#define zx279133_spa_restore(eth) do { (void)(eth); } while (0)
#define zx279133_ssch_restore(eth) do { (void)(eth); } while (0)
#define zx279133_uopc_restore(eth) do { (void)(eth); } while (0)
#define zx279133_usch_restore(eth) do { (void)(eth); } while (0)
#define zx279133_woe_sch_restore(eth) do { (void)(eth); } while (0)
#define zx279133_wsch_restore(eth) do { (void)(eth); } while (0)
#define zx279133_lan_port_bringup(eth) (0)
#define zx279133_lan_vport_bringup(eth) (0)
#define zx279133_ppu_rx_hash_prepare(...) (0)
#define zx279133_native_usch_sync_tcont0(eth, is_epon) (0)
#define zx279133_ppu_wifi_d15_prepare(eth, fw) (0)
#define zx279133_ppu_v6_vid_prepare(eth, fw) (0)
#define zx279133_ppu_sqm_hooks_set(eth, en) (0)
#define zx279133_np_l2br_runtime_sync(eth) (0)
#define zx279133_np_tun_runtime_sync(eth) (0)
#define zx279133_qos_enabled() (false)
#define netif_running(d) ((d) != NULL)
#define netif_carrier_ok(d) ((d) != NULL)
#define netif_is_bridge_port(d) (false)
#define dev_warn(d, fmt, ...)            do { (void)(d); } while (0)
#define dev_info(d, fmt, ...)            do { (void)(d); } while (0)
#define dev_dbg(d, fmt, ...)             do { (void)(d); } while (0)

#define kzalloc(sz, flg)         calloc(1, (sz))
#define kcalloc(n, sz, flg)      calloc((n), (sz))
#define kmalloc(sz, flg)         malloc(sz)
#ifndef GFP_KERNEL
#define GFP_KERNEL 0
#endif
#define kvzalloc(sz, flg)        calloc(1, (sz))
#define kvcalloc(n, sz, flg)     calloc((n), (sz))
#define kfree(p)                 free(p)
#define kvfree(p)                free(p)

static noinline __maybe_unused int __zwrt_poll_fn(
	const volatile void __iomem *addr, u32 *val_out,
	u32 mask, u32 want, bool nz_mode, u32 sleep_us, ulong tries)
{
	u32 v;
	for (;;) {
		v = readl(addr);
		if (nz_mode ? ((v & mask) != 0U) : ((v & mask) == want)) {
			*val_out = v;
			return 0;
		}
		if (!tries--)
			break;
		if (sleep_us)
			udelay(sleep_us);
	}
	*val_out = v;
	return -ETIMEDOUT;
}

#undef readl_poll_timeout
#define readl_poll_timeout(addr, val, cond, sleep_us, timeout_us) \
({ \
	ulong __tr = ((ulong)(timeout_us) / ((sleep_us) ? (sleep_us) : 1UL)) + 5UL; \
	for (;;) { \
		(val) = readl(addr); \
		if (cond) \
			break; \
		if (!__tr--) \
			break; \
		if (sleep_us) \
			udelay(sleep_us); \
	} \
	(cond) ? 0 : -ETIMEDOUT; \
})

#undef readl_poll_timeout_atomic
#define readl_poll_timeout_atomic readl_poll_timeout

#define crc32_le(seed, data, len) \
	(crc32(((u32)(seed)) ^ 0xffffffffU, (const unsigned char *)(data), (u32)(len)) ^ 0xffffffffU)

#pragma push_macro("writel")
#pragma push_macro("readl")
static noinline __maybe_unused void __zwrt_mmio_wl(u32 v, volatile void __iomem *a)
{
	writel(v, a);
}

static noinline __maybe_unused u32 __zwrt_mmio_rl(const volatile void __iomem *a)
{
	return readl(a);
}

#undef writel
#define writel(v, a) __zwrt_mmio_wl((u32)(v), (volatile void __iomem *)(a))
#undef readl
#define readl(a) __zwrt_mmio_rl((const volatile void __iomem *)(a))

static noinline __maybe_unused int regmap_write(ulong base, u32 reg, u32 val)
{
	if (base)
		writel(val, (void __iomem *)(base + reg));
	return 0;
}

static noinline __maybe_unused int regmap_update_bits(ulong base, u32 reg, u32 mask, u32 val)
{
	if (base) {
		u32 cur = readl((void __iomem *)(base + reg));
		writel((cur & ~mask) | (val & mask), (void __iomem *)(base + reg));
	}
	return 0;
}

static noinline __maybe_unused int regmap_read(ulong base, u32 reg, u32 *val)
{
	*val = base ? readl((void __iomem *)(base + reg)) : 0U;
	return 0;
}

struct firmware {
	size_t size;
	const u8 *data;
};

static bool g_zwrt_mcode_verified;
static const bool rx_hash = false;
static const bool rx_hash_ipv6 = false;
static const bool vlan_offload = false;
static const u8 pon_sdt_wan_port = 0U;

/*
 * Minimal open-source L2 pass-through PPU microcode (23 instructions, zero 0x533
 * fused lookups, zero bank2 accesses — natively ISA-compatible with both
 * ZX279133 and ZX279132 without runtime translation):
 *   - PC  0..8 : CPU TX (SPA mem 15) -> forwards frame to TX-descriptor hw_port
 *   - PC 16..22: Port RX (SPA mem 1..7) -> steers raw L2 frame (incl. 0x0703 tag) to CPU IDM (port 15)
 */
static const u32 zx27913x_open_ppu_ucode[23][2] = {
	{ 0x00080000U, 0x0408061fU },
	{ 0x00084000U, 0x0000041fU },
	{ 0x04000004U, 0x00000319U },
	{ 0x00180000U, 0x00000007U },
	{ 0x01080002U, 0x8001bfe0U },
	{ 0x04000000U, 0x00000fd9U },
	{ 0x00180000U, 0x00000001U },
	{ 0x04000008U, 0x000002f8U },
	{ 0x00180000U, 0x00000000U },
	{ 0x07000000U, 0x18280523U },
	{ 0x07004000U, 0x18300521U },
	{ 0x00000000U, 0x00000000U },
	{ 0x05000408U, 0x00000525U },
	{ 0x00000000U, 0x00000000U },
	{ 0x04000000U, 0x0000029bU },
	{ 0x00180000U, 0x00000000U },
	{ 0x07000000U, 0x18280523U },
	{ 0x07004000U, 0x18100523U },
	{ 0x01000400U, 0x1e000525U },
	{ 0x01004e03U, 0x26000528U },
	{ 0x04000000U, 0x0000029bU },
	{ 0x04000008U, 0x0000011bU },
	{ 0x00180000U, 0x00000000U },
};

struct net_device {
	unsigned char dev_addr[6];
};

#define ZX279133_PPU_SQM_PROG_START	10800U
#define ZX279133_PPU_SQM_PROG_END	11800U
#define ZX279133_PPU_SQM_D07_PC		10800U
#define ZX279133_PPU_SQM_D11_PC		10808U
#define ZX279133_PPU_TUN_PROG_START	11800U
#define ZX279133_PPU_TUN_PROG_END	12200U
#define ZX279133_PPU_L2BR_D13_PC		6896U
#define ZX279133_PPU_L2BR_D13_WORDS		128U
#define ZX279133_PPU_L2BR_D13_EXT_PC		7032U
#define ZX279133_PPU_L2BR_D13_EXT_WORDS		144U
#define ZX279133_MAX_L2_PON_BRIDGES		4U
#define ZX279133_PPU_TUN_D04_PC		11800U
#define ZX279133_PPU_TUN_D04_WORDS	56U
#define ZX279133_PPU_ESP_D10_PC		11856U
#define ZX279133_PPU_ESP_D10_WORDS	48U
#define ZX279133_PPU_META3_HASH_VALID	BIT(31)
#define ZX279133_PPU_META3_TUN_HINT	BIT(30)
#define ZX279133_PPU_META3_L3_UNFRAG	BIT(29)
#define ZX279133_PPU_META3_SQM_HINT	BIT(28)
#define ZX279133_PPU_META3_SQM_MASK	0x1fffU
#define ZX279133_TUN_BATCH_MAX		64U
#define ZX279133_MAX_TUN_DEVS		8U
#define ZX279133_TUN_MAX_BYPASS_PORTS	16U
#define ZX279133_TUN_MAX_BYPASS_IPS	16U
#define ZX279133_TUN_MAX_BYPASS_MACS	16U
#define ZX279133_TUN_MAX_LOCAL_IPS	16U
#define ZX279133_TUN_PROTO_TCP		BIT(0)
#define ZX279133_TUN_PROTO_UDP		BIT(1)
#define ZX279133_TUN_PROTO_BOTH		(ZX279133_TUN_PROTO_TCP | ZX279133_TUN_PROTO_UDP)
#define ZX279133_NUM_CLOCKS	6
#define ZX279133_NUM_IRQS	5
#define ZX279133_IDM_CPU_TX_FIRST	1
#define zx279133_tx_port		6
#define ZX279133_LAN_TX_PORT		5
#define ZX279133_LAN_RX_QUEUE_COUNT	8
#define ZX279133_LAN_TRANSPORT_VID_MIN	59
#define ZX279133_LAN_TRANSPORT_VID_MAX	62
#define ZX279133_LAN_INGRESS_VID	1
#define ZX279133_LAN_VID		62
#define ZX279133_TX_RECLAIM_DELAY_MS	10
#define ZX279133_MAX_PHYS_PORTS		4
#define ZX279133_ZX201_TAG_LEN		4
#define ZX279133_ZX201_TAG_TPID		0x0703U
#define ZX279133_ZX201_OMCI_TPID	0x0701U
#define ZX279133_ZX201_UNI_PORT		57U
#define ZX279133_ZX201_RJ45_RX_PORT	58U
#define ZX279133_DATAPATH_USER_WAN	BIT(0)
#define ZX279133_DATAPATH_USER_LAN	BIT(1)
#define ZX279133_DATAPATH_USER_PORT(p)	BIT(2 + (p))
#define ZX279133_DATAPATH_USER_PON	BIT(6)
#define ZX279133_SMAC_BASE(i)		(0x40000 * ((i) + 1))
#define ZX279133_SMAC_RESET_BIT(i)	BIT(i)
#define ZX279133_SMAC_SOPC_READY(i)	(0x34294 + 4 * (i))
#define ZX279133_SMAC_SOPC_SEND_ENABLE(i) (0x342b0 + 4 * (i))
#define ZX279133_SMAC_SOPC_DUPLEX_BIT(i) BIT(i)
#define ZX279133_GEPHY_REFCLK_REG	0x200018
#define ZX279133_GEPHY_REFCLK_25M	BIT(12)
#define zx279133_tx_selector		0x0f
#define zx279133_tx_word4_bit23		0
#define zx279133_tx_hw_csum		1
#define zx279133_idm_cfg_bit24		0
#define ZX279133_BMU_REQUIRED_SIZE	0x00ecc000
#define ZX279133_BMU_ONU_REQUIRED_SIZE	0x012db800
#define ZX279133_SE_HASH_REQUIRED_SIZE	0x01000000
#define ZX279133_BMU_BPPE_SIZE		0x00020000
#define ZX279133_BMU_NORMAL_COUNT	0x00001800
#define ZX279133_BMU_ONU_NORMAL_COUNT	0x00001fe0
#define ZX279133_BMU_SMCT_REF_COUNT	0x00002000
#define ZX279133_BMU_NORMAL_SIZE		0x00000840
#define ZX279133_BMU_JUMBO_COUNT		0x00000020
#define ZX279133_BMU_JUMBO_SIZE		0x00002600
#define ZX279133_BMU_DESC_SIZE		0x00200000
#define ZX279133_BMU_JUMBO_BPPE_OFFSET	0x00010000
#define ZX279133_ROUTE_CLK	0x019c
#define ZX279133_ROUTE_CTRL	0x2438
#define ZX279133_ROUTE_CLK_EN	BIT(0)
#define ZX279133_ROUTE_XMAC1	BIT(2)
#define ZX279133_IDM_CCI_VALUE	0x00200020
#define ZX279133_NP_READY		0x0080
#define ZX279133_NP_READY_MASK		0x01fd
#define ZX279133_GREG_BUFFER_SIZE	0x0068
#define ZX279133_GREG_BUFFER_USABLE	0x006c
#define ZX279133_GREG_RED_BUFFER_USABLE	0x20078
#define ZX279133_GREG_BUFFER_SIZE_VALUE	0x27800940
#define ZX279133_GREG_BUFFER_USABLE_VALUE 0x00000781
#define ZX279133_GREG_SMAC_RUNT_MASK	BIT(18)
#define ZX279133_GREG_SMAC6_RUNT_MASK	BIT(16)
#define ZX279133_GREG_XMAC_RUNT_MASK	0x00000410
#define ZX279133_GLOBAL_INIT_DONE	0x0080
#define ZX279133_GLOBAL_INIT_DONE_MASK	0x000001fd
#define ZX279133_SIPC_CFG		0x4000
#define ZX279133_SIPC_RX_SPA_MASK	GENMASK(2, 0)
#define ZX279133_SIPC_RX_SPA_VALUE	0x3
#define ZX279133_SIPC_SCH_MODE_SW	BIT(2)
#define ZX279133_SIPC_RX_GAP		0x4010
#define ZX279133_SIPC_RX_GAP_VALUE	0x1042
#define ZX279133_SYS_SOFT_RESET		0x2c0004
#define ZX279133_SYS_SDET_RESET_N	BIT(4)
#define ZX279133_SYS_PON_RESET_N		BIT(31)
#define ZX279133_DMA_AXI_MODE		0x38000
#define ZX279133_DMA_AXI_RID0		0x38080
#define ZX279133_DMA_AXI_RID1		0x38084
#define ZX279133_DMA_AXI_WID		0x38088
#define ZX279133_DMA_RDSE_GAP		0x38398
#define ZX279133_DMA_AXI_MODE_BIT	BIT(21)
#define ZX279133_DMA_RDSE_GAP_MASK	GENMASK(14, 10)
#define ZX279133_BMU_ENABLE		0x3c000
#define ZX279133_BMU_BPPI_THRESH		0x3c004
#define ZX279133_BMU_BPO_THRESH		0x3c008
#define ZX279133_BMU_BPPE_BASE		0x00054
#define ZX279133_BMU_JUMBO_BPPE_BASE	0x00058
#define ZX279133_BMU_DESC_BASE		0x0005c
#define ZX279133_BMU_NORMAL_BASE		0x00060
#define ZX279133_BMU_JUMBO_BASE		0x00064
#define ZX279133_BMU_BUFFER_SIZE		0x00068
#define ZX279133_BMU_NORMAL_CFG		0x3c048
#define ZX279133_BMU_JUMBO_CFG		0x3c04c
#define ZX279133_BMU_NORMAL_INDEX_MAX	0x3c058
#define ZX279133_BMU_JUMBO_INDEX_MAX	0x3c05c
#define ZX279133_BMU_NORMAL_RLS_CFG	0x3c060
#define ZX279133_BMU_JUMBO_RLS_CFG	0x3c064
#define ZX279133_BMU_NORMAL_COUNT_REG	0x20030
#define ZX279133_BMU_JUMBO_COUNT_REG	0x20034
#define ZX279133_BMU_USABLE_SIZE		0x20078
#define ZX279133_BMU_BPPI_PTR		0x3c040
#define ZX279133_BMU_BPPE_CNT		0x3c080
#define ZX279133_BMU_BPPI_CNT		0x3c088
#define ZX279133_BMU_FIFO_STATUS	0x3c164
#define ZX279133_QMG_RAM_REQ		0x24000
#define ZX279133_QMG_RAM_DONE		0x24004
#define ZX279133_QMG_WATERMARK		0x24014
#define ZX279133_QMG_DESC_OUT		0x24018
#define ZX279133_QMG_WOE_OUT		0x24020
#define ZX279133_QMG_DESC_IN		0x24060
#define ZX279133_QMG_VR_GAP		0x24068
#define ZX279133_QMG_WOE_RED_WATERMARK	0x20088
#define ZX279133_QMG_RAM_MASK		GENMASK(4, 0)
#define ZX279132_QMG_RAM_MASK		GENMASK(3, 0)
#define ZX279133_SMMU0_ERAM_START_BLOCK	12288U
#define ZX279132_SMMU0_ERAM_START_BLOCK	4096U
#define ZX279132_SMMU0_QMG_SKIP_START	12288U
#define ZX279132_SMMU0_QMG_SKIP_END	20480U
#define ZX279132_SMMU0_PRE_QMG_SHIFT	8192U
#define ZX279132_SMMU0_POST_QMG_SHIFT	3310U
#define ZX279133_WAN_PORT_NONE		0xffU
#define ZX279133_QMG_LOW16_MASK		GENMASK(15, 0)
#define ZX279133_QMG_HIGH16_MASK		GENMASK(31, 16)
#define ZX279133_QMG_ENABLE_BIT		BIT(31)
#define ZX279133_QMG_VR_TOTAL_MASK	GENMASK(26, 18)
#define ZX279133_QMG_VR_UP_MASK		GENMASK(17, 9)
#define ZX279133_QMG_VR_DOWN_MASK	GENMASK(8, 0)
#define ZX279133_SOPC_CRC_PADDING	0x343c4
#define ZX279133_SOPC_FIFO_THRESHOLD	0x343d0
#define ZX279133_SOPC_CRC_PADDING_MASK	GENMASK(13, 0)
#define ZX279133_SOPC_FIFO_THRESHOLD_MASK 0x00001f1f
#define ZX279133_SOPC_FIFO_THRESHOLD_VALUE 2056
#define ZX279133_RED_CFG			0x20004
#define ZX279133_RED_IN_SHARE_MAX	0x20040
#define ZX279132_RED_ALL_SHARE_MAX	0x20050
#define ZX279133_RED_UP_IN_SHARE_MAX	0x20060
#define ZX279133_RED_DOWN_IN_SHARE_MAX	0x20064
#define ZX279132_RED_CW_IN_SHARE_MAX	0x20068
#define ZX279133_RED_ALL_OUT_SHARE_MAX	0x2006c
#define ZX279133_RED_DOWN_OUT_MAX	0x20070
#define ZX279133_RED_UP_OUT_MAX		0x20074
#define ZX279133_RED_DESC_WATERMARK	0x20084
#define ZX279133_RED_IDM_DESC_WATERMARK	0x20088
#define ZX279133_RED_CPU133_CFG		0x2024c
#define ZX279133_RED_IDM_IN_SHARE_MAX	0x20344
#define ZX279133_RED_WOE_IN_SHARE_MAX	0x20348
#define ZX279133_RED_WOE_OUT_SHARE_MAX	0x2034c
#define ZX279133_RED_CFG_MASK		GENMASK(7, 0)
#define ZX279132_RED_CFG_MASK		GENMASK(4, 0)
#define ZX279132_RED_CFG_VALUE		0x16U
#define ZX279133_RED_SHARE14_MASK	GENMASK(13, 0)
#define ZX279133_RED_SHARE15_MASK	GENMASK(14, 0)
#define ZX279133_RED_LOW16_MASK		GENMASK(15, 0)
#define ZX279133_RED_NP1_QUEUE_COUNT	6
#define ZX279133_RED_NP1_Q0_TH		0x20010
#define ZX279133_RED_NP1_Q1_TH		0x20354
#define ZX279133_RED_NP1_DESC_WM	0x20368
#define ZX279133_RED_NP1_ISU_TH		0x20260
#define ZX279133_RED_NP1_LEFT_MASK	GENMASK(29, 16)
#define ZX279133_RED_NP1_TH_MASK	GENMASK(13, 0)
#define ZX279133_RED_NP1_DESC_MASK	GENMASK(15, 0)
#define ZX279133_RED_NP1_LEFT_VALUE	20
#define ZX279133_RED_NP1_TH_VALUE	272
#define ZX279133_RED_NP1_DESC_VALUE	0x100
#define ZX279133_RED_NP1_ISU_VALUE	0x100
#define ZX279133_RED_IND_CMD		0x20014
#define ZX279133_RED_IND_DONE		0x20018
#define ZX279133_RED_IND_DATA		0x2001c
#define ZX279133_RED_IND_DONE_BIT	BIT(0)
#define ZX279133_RED_IND_RAM_ID_MASK	GENMASK(24, 22)
#define ZX279133_RED_AUTO_GATE_REG	0x00b8
#define ZX279133_RED_AUTO_GATE_BIT	BIT(10)
#define ZX279133_RED_QUEUE_COUNT	401
#define ZX279133_SSCH_CFG		0x2c000
#define ZX279133_SSCH_AGING_TIME		0x2c004
#define ZX279133_SSCH_IND_CMD		0x2c014
#define ZX279133_SSCH_IND_DONE		0x2c018
#define ZX279133_SSCH_IND_DATA		0x2c01c
#define ZX279133_SSCH_SPEND_BYTE		0x2c024
#define ZX279133_SSCH_FILL_TIME		0x2c028
#define ZX279133_SSCH_MODE0		0x2c02c
#define ZX279133_SSCH_MODE1		0x2c030
#define ZX279133_SSCH_QUEUE_ENABLE0	0x2c060
#define ZX279133_SSCH_QUEUE_ENABLE1	0x2c064
#define ZX279133_SSCH_CFG_MASK		(BIT(13) | BIT(12) | BIT(1) | BIT(0))
#define ZX279133_SSCH_FLAT_CFG_MASK	GENMASK(13, 0)
#define ZX279133_SSCH_IND_CMD_MASK	0xffc0007fU
#define ZX279133_SSCH_IND_DONE_BIT	BIT(0)
#define ZX279133_SSCH_PORT_COUNT		9
#define ZX279133_SSCH_QUEUE_COUNT	72
#define ZX279133_SSCH_SPEND_BYTE_MASK	(GENMASK(15, 8) | GENMASK(5, 0))
#define ZX279133_SSCH_FILL_TIME_MASK	GENMASK(17, 0)
#define ZX279133_WSCH_CFG		0x2c400
#define ZX279133_WSCH_SPEND_BYTE	0x2c440
#define ZX279133_WSCH_FILL_TIME		0x2c444
#define ZX279133_WSCH_NP1_FILL(q)	(0x2c460 + 4 * (q))
#define ZX279133_WSCH_NP1_MAX(q)	(0x2c490 + 4 * (q))
#define ZX279133_WSCH_QUEUE_SHARP_MASK	GENMASK(13, 2)
#define ZX279133_WSCH_SHARP_ENABLE	BIT(1)
#define ZX279133_WSCH_SPEND_BYTE_MASK	GENMASK(15, 0)
#define ZX279133_WSCH_SPEND_BYTE_VALUE	0x1818
#define ZX279133_WSCH_FILL_TIME_MASK	GENMASK(17, 0)
#define ZX279133_WSCH_NP1_FILL_MASK	GENMASK(20, 0)
#define ZX279133_WSCH_NP1_MAX_MASK	GENMASK(21, 0)
#define ZX279133_WOE_SCH_CFG		0x2c800
#define ZX279133_WOE_SCH_FILL_TIME	0x2c828
#define ZX279133_WOE_SCH_SHARP_ENABLE	BIT(0)
#define ZX279133_WOE_SCH_FILL_TIME_MASK	GENMASK(17, 0)
#define ZX279133_USCH_CFG		0x28000
#define ZX279133_USCH_AGING_TIME		0x28004
#define ZX279133_USCH_SW_AGE_CFG	0x28008
#define ZX279133_USCH_IND_CMD		0x28014
#define ZX279133_USCH_IND_DONE		0x28018
#define ZX279133_USCH_IND_DATA		0x2801c
#define ZX279133_USCH_SPEND_BYTE	0x28024
#define ZX279133_USCH_FILL_TIME		0x28028
#define ZX279133_USCH_PON_SHARP_FILL	0x28034
#define ZX279133_USCH_PON_SHARP_MAX	0x28038
#define ZX279133_USCH_QUESCH_MOUNT(t)	(0x28340 + 4 * (t))
#define ZX279133_USCH_PQ_SHARP_EN	BIT(0)
#define ZX279133_USCH_DWRR_EN		BIT(1)
#define ZX279133_USCH_QUEUE_AGE_EN	BIT(2)
#define ZX279133_USCH_QUEUE_AGE_MODE	BIT(3)
#define ZX279133_USCH_TCONT_SHARP_EN	BIT(4)
#define ZX279133_USCH_QUESCH_SHARP_EN	BIT(5)
#define ZX279133_USCH_SECSCH_DWRR_EN	BIT(6)
#define ZX279133_USCH_PON_SHARP_EN	BIT(7)
#define ZX279133_USCH_CFG_MASK		GENMASK(6, 0)
#define ZX279133_USCH_FLAT_CFG_MASK	(ZX279133_USCH_SECSCH_DWRR_EN | \
					 ZX279133_USCH_QUEUE_AGE_MODE | \
					 ZX279133_USCH_QUEUE_AGE_EN | \
					 ZX279133_USCH_DWRR_EN)
#define ZX279133_USCH_SW_AGE_MASK	GENMASK(9, 0)
#define ZX279133_USCH_IND_CMD_MASK	0xffc001ffU
#define ZX279133_USCH_IND_DONE_BIT	BIT(0)
#define ZX279133_USCH_SPEND_BYTE_MASK	GENMASK(5, 0)
#define ZX279133_USCH_FILL_TIME_MASK	GENMASK(17, 0)
#define ZX279133_USCH_SHARP_FILL_MASK	GENMASK(20, 0)
#define ZX279133_USCH_SHARP_MAX_MASK	GENMASK(21, 0)
#define ZX279133_USCH_TCONT_COUNT	40
#define ZX279133_USCH_PQ_SHARP_TCONTS	16
#define ZX279133_USCH_SECSCH_COUNT	160
#define ZX279133_USCH_QUESCH_SHARP_COUNT 36
#define ZX279133_SCH_AUTO_GATE_REG	0x00b8
#define ZX279133_SCH_AUTO_GATE_BIT	BIT(6)
#define ZX279133_UOPC_TCONT_CMD		0x30000
#define ZX279133_UOPC_BURST_NUM		0x3004c
#define ZX279133_UOPC_GAP_MODE		0x30064
#define ZX279133_UOPC_FIFO_DEPTH		0x30200
#define ZX279133_UOPC_FIFO_ENABLE0	0x30204
#define ZX279133_UOPC_FIFO_ENABLE1	0x30208
#define ZX279133_UOPC_FIFO_SELECT0	0x3020c
#define ZX279133_UOPC_FIFO_SELECT1	0x30210
#define ZX279133_UOPC_FIFO_BASE0		0x30218
#define ZX279133_UOPC_FIFO_BASE1		0x3021c
#define ZX279133_UOPC_FIFO_BASE2		0x30220
#define ZX279133_UOPC_FIFO_BASE3		0x30224
#define ZX279133_UOPC_FIFO_BASE4		0x30228
#define ZX279133_UOPC_INFO_AFULL_GAP	0x30240
#define ZX279133_UOPC_PRE_AFULL_GAP0	0x30254
#define ZX279133_UOPC_PRE_AFULL_GAP1	0x30258
#define ZX279133_UOPC_TCONT_CMD_BIT	BIT(3)
#define ZX279133_UOPC_TCONT_MODE_MASK	GENMASK(5, 3)
#define ZX279133_UOPC_HIGH8_MASK		GENMASK(31, 24)
#define ZX279133_UOPC_LOW8_MASK		GENMASK(7, 0)
#define ZX279133_UOPC_LOW2_MASK		GENMASK(1, 0)
#define ZX279133_UOPC_INFO_GAP_MASK	GENMASK(4, 0)
#define ZX279133_UOPC_PRE_GAP_MASK	0x0fff0fff
#define ZX279133_UOPC_LOW12_MASK		GENMASK(11, 0)
#define ZX279133_SDET_FRAME_CFG		0x2040
#define ZX279133_SDET_DOWN_FRAME_CFG	0x2044
#define ZX279133_SDET_UP_MAX_LEN	2048
#define ZX279133_SDET_UP_MIN_LEN	12
#define ZX279133_SDET_DOWN_MAX_LEN	2048
#define ZX279133_SDET_DOWN_MIN_LEN	12
#define ZX279133_SDET_UP_MAX_SHIFT	14
#define ZX279133_SDET_DOWN_MAX_SHIFT	16
#define ZX279133_SMCT_SEL_CFG0		0xc000
#define ZX279133_SMCT_SEL_CFG1		0xc004
#define ZX279133_SMCT_CTRL		0xc008
#define ZX279133_SMCT_MC_TH		0xc038
#define ZX279133_SMCT_NP1_TH		0xc05c
#define ZX279133_SMCT_IDM_SSCH_TH	0xc060
#define ZX279133_SMCT_COS_TH0		0xc028
#define ZX279133_SMCT_INPORT_TH0	0xc03c
#define ZX279133_SMCT_SEL_CFG0_VALUE	0x1f00
#define ZX279133_SMCT_SEL_CFG1_VALUE	0x1fff
#define ZX279133_SMCT_CTRL_VALUE	0x9
#define ZX279133_SMCT_COS_TH_VALUE	0x1b00
#define ZX279133_SMCT_COS7_TH_VALUE	0x1d00
#define ZX279133_SMCT_COS_LAST_VALUE	0x1fff
#define ZX279133_SMCT_INPORT_TH_VALUE	0x1c00
#define ZX279133_SMCT_NP1_TH_VALUE	0x1a00
#define ZX279133_SMCT_MC_TH_VALUE	0x1c00
#define ZX279133_SMCT_MC_TH_MASK	GENMASK(13, 0)
#define ZX279133_SMCT_PAIR_PRESERVE_MASK	(GENMASK(31, 30) | GENMASK(15, 14))
#define ZX279133_SMCT_PAIR_HI_SHIFT	16
#define ZX279133_ISU_CFG		0x10000
#define ZX279133_ISU_INIT_REQ		0x10004
#define ZX279133_ISU_DWRR_WEIGHT	0x10040
#define ZX279133_ISU_RING_GAP		0x1010c
#define ZX279133_ODMA_ISU_SP_EN	0x14000
#define ZX279133_ISU_CFG_MASK		GENMASK(1, 0)
#define ZX279133_ISU_SPA_SP_EN		BIT(1)
#define ZX279133_ISU_INIT_REQ_MASK	GENMASK(2, 0)
#define ZX279133_ISU_INIT_REQ_VALUE	0x7
#define ZX279133_ISU_DWRR_WEIGHT_VALUE	0x01010202
#define ZX279133_ISU_RING_GAP_MASK	GENMASK(11, 0)
#define ZX279133_ISU_RING_GAP_VALUE	3
#define ZX279133_ODMA_ISU_SP_EN_BIT	BIT(0)
#define ZX279133_SPA_IPV6_CRC_MODE	0x8000
#define ZX279133_SPA_IPV6_CRC_BIT	BIT(31)
#define ZX279133_SPA_TCP_CTRL_MASK	GENMASK(19, 12)
#define ZX279133_SPA_TCP_CTRL_VALUE	0x7
#define ZX279133_SPA_TPID_BASE		0x8284
#define ZX279133_SPA_ONU_MAC_HI		0x8300
#define ZX279133_SPA_ONU_MAC_LO		0x8304
#define ZX279133_SPA_TRAP_ETH_TYPE	0x82e4
#define ZX279133_SPA_TRAP_DMAC_HI	0x8398
#define ZX279133_SPA_TRAP_DMAC_LO	0x839c
#define ZX279133_SPA_ONU_STRIDE		0x8
#define ZX279133_SPA_TRAP_DMAC_STRIDE	0x8
#define ZX279133_SPA_MAC_HI_VALUE	0xffffffff
#define ZX279133_SPA_MAC_LO_VALUE	0x7fff
#define ZX279133_SPA_MAC_LO_MASK	GENMASK(15, 0)
#define ZX279133_SPA_ONU_COUNT		16
#define ZX279133_SPA_ONU_MAC_SLOTS	8
#define ZX279133_SPA_TRAP_DMAC_COUNT	4
#define ZX279133_WANID_COUNT		32
#define ZX279133_WANID_CPU_MAC_COUNT	2
#define ZX279133_WANID_L3_MTU		1996
#define ZX279133_WANID_DOWNSTREAM	BIT(4)
#define ZX279133_GLB_OAM_EN		0x10
#define ZX279133_GLB_OAM_MASK		GENMASK(19, 14)
#define ZX279133_GLB_OAM_VALUE		0xf0000
#define ZX279133_GLB_OAM_SG351_VALUE	0xf8000
#define ZX279133_SE_PARSER_RAM_DONE	0x40008
#define ZX279133_SE_PARSER_DEBUG_CFG	0x400c0
#define ZX279133_SE_PARSER_G988_CFG	0x400cc
#define ZX279133_SE_SMMU0_RAM_DONE	0x48084
#define ZX279133_SE_STAT_RUNTIME_CFG	0x58520
#define ZX279133_SE_SMMU1_HASH_BASE	0x44000
#define ZX279133_SE_ALG_HASH_CRC	0x500c8
#define ZX279133_SE_ALG_HASH_BULK	0x50208
#define ZX279133_SE_ALG_HASH_DEPTH0	0x50280
#define ZX279133_SE_ALG_HASH_DEPTH1	0x50284
#define ZX279133_SE_PARSER_RAM_MASK	GENMASK(4, 0)
#define ZX279133_SE_PARSER_DEBUG_MASK	GENMASK(1, 0)
#define ZX279133_SE_SMMU0_RAM_MASK	BIT(0)
#define ZX279133_SE_STAT_RUNTIME_MASK	GENMASK(7, 0)
#define ZX279133_PPU_AGCLK_CFG		0x1c
#define ZX279133_PPU_CORE_AGCLK		BIT(3)
#define ZX279133_PPU_REORDER_AGCLK	BIT(12)
#define ZX279133_PPU_CLUSTER_PC		0x90d00
#define ZX279133_PPU_CLUSTER_RDY	0x90d04
#define ZX279133_PPU_CLUSTER_INST_LO	0x90d0c
#define ZX279133_PPU_CLUSTER_INST_HI	0x90d10
#define ZX279133_PPU_CLUSTER_ME_TABLE	0x90350
#define ZX279133_PPU_CLUSTER_ME_WORDS	16
#define ZX279133_PPU_CLUSTER_PKT_TYPE_DETAIL	0x9045c
#define ZX279133_PPU_CLUSTER_PC_MASK	GENMASK(12, 0)
#define ZX279133_PPU_CLUSTER_HI_MASK	GENMASK(26, 0)
#define ZX279133_PPU_IKEY_AFULL		0x9043c
#define ZX279133_PPU_IKEY_AFULL_MASK	GENMASK(4, 0)
#define ZX279133_PPU_BLOCK_RDY		0x800d0
#define ZX279133_PPU_BLOCK_INDEX	0x800d4
#define ZX279133_PPU_BLOCK_DATA	0x800d8
#define ZX279133_PPU_BLOCK_INDEX_MASK	GENMASK(6, 0)
#define ZX279133_PPU_BLOCK_DATA_MASK	GENMASK(23, 0)
#define ZX279133_SPA_IND_CMD		0x8054
#define ZX279133_SPA_IND_STATUS	0x8058
#define ZX279133_SPA_IND_DATA		0x805c
#define ZX279133_SMMU0_CMD		0x48004
#define ZX279133_SMMU0_ADDR		0x48008
#define ZX279133_SMMU0_WDATA		0x4800c
#define ZX279133_SMMU0_RAM_DONE	0x4801c
#define ZX279133_SMMU0_RDATA		0x48024
#define ZX279133_SMMU0_CMD_WRITE	0x8c000000
#define ZX279133_SMMU0_CMD_READ	0x0c000000
#define ZX279133_SMMU0_CMD_MASK	GENMASK(31, 11)
#define ZX279133_SMMU0_ADDR_MASK	GENMASK(27, 0)
#define ZX279133_SMMU0_RAM_MASK	GENMASK(1, 0)
#define ZX279133_SMMU0_WORDS		4
#define ZX279133_AGCLK_VALUE_MASK	GENMASK(12, 0)
#define ZX279133_SPA_AUTO_GATE		0xb8
#define ZX279133_SPA_AUTO_GATE_BIT	BIT(12)
#define ZX279133_SPA_IND_CMD_MASK	GENMASK(27, 0)
#define ZX279133_SPA_IND_READ		BIT(27)
#define ZX279133_MCODE_MAGIC		0xffffaaaa
#define ZX279133_MCODE_INST_NUM	12288
#define ZX279132_PPU_OEM_TAIL_START	16304U
#define ZX279132_PPU_SE_TRAMP_PC	6864U
#define ZX279132_PPU_SE_TRAMP_MAX	8U
#define ZX279133_MCODE_TAG_PKT_TYPE	0xbdbdbdbd
#define ZX279133_MCODE_TAG_DUP		0xcccccccc
#define ZX279133_MCODE_TAG_SKIP		0xdddddddd
#define ZX279133_MCODE_TAG_VERSION	0xaaaaaaaa
#define ZX279133_MCODE_TAG_PORT_FLOW	0xbbbbbbbb
#define ZX279133_IDM_BASE		0x280000
#define ZX279133_IDM_TX_BASE		0x0004
#define ZX279133_IDM_TX_DOORBELL_COUNT_SHIFT	17
#define ZX279133_IDM_TX_QUEUES		4
#define ZX279133_IDM_TX_DEPTH		1024
#define ZX279133_IDM_INT_MASK		0x0040
#define ZX279133_IDM_INT_CPU		0x0044
#define ZX279133_IDM_RX_RELEASE		0x0088
#define ZX279133_IDM_BP_REFILL		0x0100
#define ZX279133_IDM_LOCAL_MASK		(GENMASK(11, 8) | GENMASK(7, 4))
#define ZX279133_IDM_DIRECT_RX_MASK	(GENMASK(15, 0) & \
					 ~ZX279133_IDM_LOCAL_MASK)
#define ZX279133_IDM_NAPI_MASK		(ZX279133_IDM_DIRECT_RX_MASK | \
					 ZX279133_IDM_LOCAL_MASK)
#define ZX279133_IDM_RX_QUEUE		0
#define ZX279133_IDM_RX_QUEUES		24
#define ZX279133_IDM_CPU_RX_QUEUES	16
#define ZX279133_IDM_RX_RING_SIZE	2048
#define ZX279133_IDM_BP_RING_SIZE	4096
#define ZX279133_IDM_RX_BUFFER_COUNT	2048
#define ZX279133_IDM_RX_PAGE_MAP_BITS	12
#define ZX279133_IDM_RX_PAGE_MAP_SIZE	BIT(ZX279133_IDM_RX_PAGE_MAP_BITS)
#define ZX279133_IDM_RX_BUFFER_STRIDE	0x940
#define ZX279133_IDM_RX_BUFFER_SIZE	(ZX279133_IDM_RX_BUFFER_COUNT * \
					 ZX279133_IDM_RX_BUFFER_STRIDE)
#define ZX279133_MAX_MTU		ZX279133_LAN_USER_MAX_MTU
#define ZX279133_RX_PAGE_ORDER		0
#define ZX279133_RX_PAGE_SIZE		(PAGE_SIZE << ZX279133_RX_PAGE_ORDER)
#define ZX279133_RX_REFILL_RECOVERY_BATCH	64
#define ZX279133_RX_REFILL_RETRY_MS	100
#define ZX279133_IDM_FREE_RING_SIZE	0x4000
#define ZX279133_IDM_TX_FREE_RING_SIZE	0x40000
#define ZX279133_IDM_FREE_RING0	0x1a0000
#define ZX279133_IDM_FREE_RING1	(ZX279133_IDM_FREE_RING0 + 0x4000)
#define ZX279133_IDM_FREE_RING2	(ZX279133_IDM_FREE_RING1 + 0x4000)
#define ZX279133_IDM_FREE_RING3	(ZX279133_IDM_FREE_RING2 + 0x40000)
#define ZX279133_IDM_FREE_RING4	(ZX279133_IDM_FREE_RING3 + 0x40000)
#define ZX279133_IDM_REQUIRED_SIZE	(ZX279133_IDM_FREE_RING4 + \
					 ZX279133_IDM_TX_FREE_RING_SIZE)
#define ZX279133_IDM_TX_CONTROL		0x00400000
#define ZX279133_IDM_RX_QUEUE_DESC_DEPTH 2048
#define ZX279133_IDM_RX_CFG_DEPTH	1
#define ZX279133_IDM_DESC_MODE		0
#define ZX279133_IDM_TX_CFG_DEPTH	0
#define ZX279133_OMCI_TX_SLOTS		64
#define ZX279133_OMCI_TX_BUF_SIZE	2048
#define ZX279133_XMAC0_BASE	0x140000
#define ZX279133_XMAC1_BASE	0x180000
#define ZX279133_XMAC_MMC_BASE	0x50000
#define ZX279133_XMAC_TX_CTRL	0x0000
#define ZX279133_XMAC_RX_CTRL	0x0010
#define ZX279133_XMAC_RX_IPC	BIT(9)
#define ZX279133_XMAC_FRAME_CFG	0x0020
#define ZX279133_XMAC_MODE_CFG	0x0280
#define ZX279133_XMAC_DUPLEX	0x0500
#define ZX279133_XMAC_MISC_CFG	0x3400
#define ZX279133_XMAC_ENABLE	BIT(0)
#define ZX279133_XMAC_HALF_DUPLEX BIT(24)
#define ZX279133_XMAC_SPEED_MASK	GENMASK(31, 29)
#define ZX279133_XMAC_FLOW_CTRL	0x01c0
#define ZX279133_XMAC_TFE		BIT(1)
#define ZX279133_XMAC_PT_MASK		GENMASK(31, 16)
#define ZX279133_XMAC_PAUSE_TIME	0xffff
#define ZX279133_XMAC_RX_FLOW		0x0240
#define ZX279133_XMAC_RX_FLOW_EN	BIT(0)
#define ZX279133_XMAC_RESET_MASK	BIT(11)
#define ZX279133_XMAC1_EEE_CTRL		(ZX279133_XMAC1_BASE + 0x0340)
#define ZX279133_XMAC1_EEE_TIMER	(ZX279133_XMAC1_BASE + 0x0350)
#define ZX279133_XMAC_EEE_ENABLE_MASK	0x000b0000
#define ZX279133_XMAC_EEE_TIMER_MASK	GENMASK(31, 16)
#define ZX279133_XMAC_EEE_TIMER_ENABLE	BIT(5)
#define ZX279133_XMAC_STAT_TX_OCTETS	0x2050
#define ZX279133_XMAC_STAT_TX_FRAMES	0x2070
#define ZX279133_XMAC_STAT_TX_GOOD	0x20b0
#define ZX279133_XMAC_STAT_RX_FRAMES	0x2400
#define ZX279133_XMAC_STAT_RX_OCTETS	0x2420
#define ZX279133_SMAC_STAT_TX_OCTETS	0x0714
#define ZX279133_SMAC_STAT_TX_FRAMES	0x0718
#define ZX279133_SMAC_STAT_RX_FRAMES	0x0780
#define ZX279133_SMAC_STAT_RX_OCTETS	0x0784
#define ZX279133_PTP_AGC_CFG		0x2c0000
#define ZX279133_PTP_AGC_WORK_CLOCKS	GENMASK(1, 0)
#define ZX279133_PTP_TOD_NS		0x1c130
#define ZX279133_PTP_TOD_SEC		0x1c134
#define ZX279133_PTP_CTRL		0x1c138
#define ZX279133_PTP_COMPARE		0x1c13c
#define ZX279133_PTP_UPDATE		0x1c148
#define ZX279133_PTP_UPDATE_SEC		0x1c14c
#define ZX279133_PTP_UPDATE_NS		0x1c150
#define ZX279133_PTP_UPDATE_ENABLE	BIT(4)
#define ZX279133_PTP_COMPARE_TIME	GENMASK(31, 2)
#define ZX279133_PTP_COMPARE_MODE	GENMASK(1, 0)
#define ZX279133_PTP_UPDATE_SIGN	BIT(2)
#define ZX279133_PTP_UPDATE_PULSE	BIT(1)
#define ZX279133_PTP_UPDATE_STATUS	BIT(0)
#define ZX279133_PTP_NOMINAL_COMPARE	(NSEC_PER_SEC - 8)
#define ZX279133_NPPT_XMAC_ERR		0x00fc
#define ZX279133_SMCT_DONE		0xc0f0
#define ZX279133_SSCH5			0x2c054
#define ZX279133_SOPC_RR5		0x340bc
#define ZX279133_SOPC_TO_SMAC5		0x34108
#define ZX279133_SOPC_REQ_SMAC5		0x34134
#define ZX279133_XMAC1_SOPC_READY	0x342a8
#define ZX279133_XMAC1_SOPC_SEND_ENABLE	0x342c4
#define ZX279133_XMAC1_SOPC_DUPLEX_MASK	BIT(5)
#define ZX279133_XMAC1_SGMII_SPEED	3
#define ZX279133_XPCS_BYPASS_REG	0x8005
#define ZX279133_XPCS_BYPASS_EN	BIT(4)
#define ZX279133_L2BR_MAX_HW_PORT	7
#define ZX279133_MAX_L2BR_DIAGS		8
#define ZX279133_L2BR_OBS_CACHE_SZ		64U
#define ZX279133_MF_ERAM_BASE_BLOCK	17106
#define ZX279133_VLAN_ERAM_BASE_BLOCK	12288
#define ZX279133_GLOBAL_ERAM_BASE_BLOCK	16384
#define ZX279133_WANID_BASE_BLOCK	16386
#define ZX279133_NAT66_SIP_BASE_BLOCK	16418
#define ZX279133_NAT66_DIP_BASE_BLOCK	16450
#define ZX279133_DSLITE_HL_BASE_BLOCK	16482
#define ZX279133_DSLITE_HL_HOPLIMIT	GENMASK(31, 24)
#define ZX279133_DSLITE_HL_FLOWLABEL	GENMASK(31, 12)
#define ZX279133_DSLITE_HL_TCLASS	GENMASK(11, 4)
#define ZX279133_WANID_PPPOE_SID	GENMASK(31, 16)
#define ZX279133_WANID_4IN6_MODE	GENMASK(31, 30)
#define ZX279133_WANID_VXLAN_MODE	GENMASK(25, 24)
#define ZX279133_WANID_PPPOE_MODE	GENMASK(27, 26)
#define ZX279133_WANID_NAT_MASK		(ZX279133_WANID_USER_SNAT | \
					 ZX279133_WANID_USER_SNAT6 | \
					 ZX279133_WANID_USER_DNAT6 | \
					 ZX279133_WANID_USER_4IN6)
#define ZX279133_FAST_IKEY_BASE_BLOCK	23186
#define ZX279133_FAST_STAT_BASE_BLOCK	0x9081
#define ZX279133_FAST_STAT_ENTRY_STRIDE	64
#define ZX279133_SMMU0_CMD_READ64	0x08000000
#define ZX279133_SMMU0_CMD_READ_CLEAR	0x40000000
#define ZX279133_PRO_ERAM_BASE_BLOCK	21266
#define ZX279133_PRO_BLOCKS_PER_PORT	16
#define ZX279133_LAN_INGRESS_PPU_PORT	0
#define ZX279133_LAN_PPU_PORT		5
#define ZX279133_WAN_PPU_PORT		6
#define ZX279133_LAN_COMPANION_PORT	10
#define ZX279133_LAN_VPORT_FIRST	ZX279133_LAN_TRANSPORT_VID_MIN
#define ZX279133_LAN_VPORT_LAST		ZX279133_LAN_TRANSPORT_VID_MAX
#define ZX279133_PORT_TYPE_ERAM_BASE_BLOCK	23026
#define ZX279133_PORT_TYPE_LAN			BIT(31)
#define ZX279133_LAN_VPORT_MF_WAN_FLIP		0x08020800
#define ZX279133_PPU_PC6004_ORIG	0x01080c3c0bbaa8c0ULL
#define ZX279133_PPU_PC6004_HOOK	0x010817280bbaa8c0ULL
#define ZX279133_PPU_PC6292_ORIG	0x01080ccf0c4aa8c0ULL
#define ZX279133_PPU_PC6292_HOOK	0x0108172e0c4aa8c0ULL
#define ZX279133_PPU_PC6596_ORIG	0x01080d2e8ce2a8c0ULL
#define ZX279133_PPU_PC6596_HOOK	0x010817340ce2a8c0ULL
#define ZX279133_PPU_PC6635_ORIG	0x01080cf60d06a860ULL
#define ZX279133_PPU_PC6635_HOOK	0x01080cf6170c0520ULL
#define ZX279133_PPU_PC6739_CLEAR_TUN	0x0107fa0008000522ULL
#define ZX279133_PPU_PC6739_KEEP_TUN	0x0107fe0002000520ULL
#define ZX279133_PPU_OEM_TAIL_START	12208U
#define ZX279133_PPU_PC289_ORIG		0x029064efc0000020ULL
#define ZX279133_PPU_PC806_ORIG		0x029062e7c0036020ULL
#define ZX279133_PPU_PC2334_ORIG	0x050640e680008524ULL
#define ZX279133_PPU_PC2334_HOOK	0x0108048f95180520ULL
#define ZX279133_PPU_PC607_BLK_PC	604U
#define ZX279133_PPU_PC607_BLK_IDX	3U
#define ZX279133_PPU_PC607_ORIG		0x0290128c00144127ULL
#define ZX279133_PPU_PC607_HOOK		0x010801300d780520ULL
#define ZX279133_PPU_COMP_D19_PC		7764U
#define ZX279133_PPU_COMP_D20_PC		7796U
#define ZX279133_PPU_COMP_D20_STUB_C_PC		7840U
#define ZX279133_PPU_PC590_ORIG			0x0110000004db31e0ULL
#define ZX279133_PPU_PC590_D19_HOOK		0x010801278f2a0520ULL
#define ZX279133_PPU_PC344_ORIG			0x0298967800055607ULL
#define ZX279133_PPU_PC344_D20_HOOK		0x010800ac8f3a0520ULL
#define ZX279133_PPU_PC921_ORIG			0x0298967800055607ULL
#define ZX279133_PPU_PC921_D20_HOOK		0x010801cd0f3e0520ULL
#define ZX279133_LAN_MAX_MTU		(ZX279133_MAX_MTU + VLAN_HLEN)
#define ZX279133_IDM_RX_PAYLOAD_OFFSET	XDP_PACKET_HEADROOM
#define ZX279133_IDM_RX_FRAME_LIMIT	(ZX279133_MAX_MTU + ETH_HLEN + \
					 VLAN_HLEN)
#define ZX279132_PPU_PROLOG_SUB_PC	7936U
#define ZX279132_PPU_PROLOG_STUB_PC	7952U
#define ZX279133_PPU_IDLE_INSN	0x0018000000000040ULL

struct zx279133_wanid_slot {
	u32 saved[16];
	unsigned int users;
};

struct zx279133_eth {
	u8 active_global_wan_port;
	void __iomem *base;
	phys_addr_t bmu_base;
	void __iomem *bmu_mem;
	u32 bmu_normal_count;
	bool bmu_prepared;
	u32 bmu_saved[18];
	u8 brought_up_port_mask;
	void *dev;
	bool dma_prepared;
	u32 dma_saved[5];
	bool epon_1g_cap_applied;
	bool epon_usch_quiesced;
	bool greg_prepared;
	u32 greg_saved[10];
	bool hardware_prepared;
	bool has_pon_port;
	bool ipv6_vid_key_active;
	u8 l2br_pon_active_count;
	bool multi_port_mode;
	unsigned long multi_wan_ports;
	struct net_device *ndev;
	int np_ind_lock;
	bool np_reset_prepared;
	bool nppu_early_prepared;
	u32 nppu_early_saved[5];
	bool nppu_late_prepared;
	u32 nppu_late_saved[2];
	struct { struct net_device *ndev; u8 hw_port; u8 mac_index; bool link_up; } phys_ports[4];
	u8 pon_mode;
	struct net_device *pon_ndev;
	ulong pon_route;
	void __iomem *pps_base;
	u32 ppu_cluster_me_saved[ZX279133_PPU_CLUSTER_ME_WORDS];
	u32 ppu_cluster_pkt_type_saved;
	bool ppu_cluster_runtime_prepared;
	u32 ppu_firmware_crc32;
	u64 ppu_l2br_d13_prog[ZX279133_PPU_L2BR_D13_WORDS +
			      ZX279133_PPU_L2BR_D13_EXT_WORDS];
	bool ppu_l2br_ext_active;
	bool ppu_mcode_prepared;
	bool ppu_sqm_ext_active;
	bool ppu_sqm_ext_loaded;
	u64 ppu_tun_d04_prog[ZX279133_PPU_TUN_D04_WORDS];
	bool ppu_tun_ext_active;
	u32 ppu_version_major;
	u32 ppu_version_minor;
	bool ppu_version_valid;
	u8 primary_hw_port;
	bool primary_link_up;
	u8 primary_xmac_index;
	u8 programmed_port_wan_mask;
	bool qmg_prepared;
	u32 qmg_saved[7];
	u32 red_132_saved[2];
	u32 red_np1_saved[18];
	bool red_prepared;
	u32 red_saved[13];
	bool rx_hash_active;
	bool rx_hash_esp_active;
	bool rx_hash_ipv6_active;
	u32 rx_hash_loads;
	bool sdet_prepared;
	u32 sdet_saved[2];
	bool se_age_done;
	bool se_frontend_prepared;
	u32 se_hash_alg_bulk_saved;
	u32 se_hash_alg_crc_saved;
	u32 se_hash_alg_depth_saved[2];
	phys_addr_t se_hash_base;
	u32 se_hash_id_map[4];
	void __iomem *se_hash_mem;
	bool se_hash_prepared;
	phys_addr_t se_hash_size;
	u32 se_hash_smmu1_saved[8];
	u32 se_multi_idx_map;
	u32 se_parser_debug_saved;
	bool sipc_final_prepared;
	u32 sipc_saved[2];
	bool smct_prepared;
	u32 smct_saved[18];
	bool sopc_prepared;
	u32 sopc_saved[2];
	bool spa_prepared;
	u32 spa_saved[47];
	bool ssch_prepared;
	u32 ssch_saved[8];
	bool uopc_prepared;
	u32 uopc_saved[15];
	u32 usch_mount_saved[ZX279133_USCH_TCONT_COUNT];
	bool usch_prepared;
	u32 usch_saved[7];
	bool vid_key_active;
	struct zx279133_wanid_slot wanid[ZX279133_WANID_COUNT];
	int wanid_lock;
	bool woe_sch_prepared;
	u32 woe_sch_saved[2];
	bool wsch_prepared;
	u32 wsch_saved[15];
	bool zx201_tagging;
	bool ppu_prolog_active;
	bool ppu_usb_d22_loaded;
	bool companion_miniolt;
	bool usch_epon_layout;
};

/* Exact ZWRT 431 companion pacing for woe1-wclk = 0x18d5d42a (416,666,666 Hz -> 225,501) */
static inline u32 zx279133_ssch_companion_fill(struct zx279133_eth *eth)
{
	u64 clock = (0x18d5d42aULL * 768ULL) / 1000ULL;

	(void)eth;
	return (u32)DIV_ROUND_UP_ULL(2200000ULL * 32000ULL * 1025ULL, clock);
}

static __maybe_unused void zx279133_program_spa_uc_macs(struct zx279133_eth *eth);
static __maybe_unused u8 zx279133_multi_active_wan_port(const struct zx279133_eth *eth);

static inline u32 zx279133_smmu0_eram_start(const struct zx279133_eth *eth)
{
	return (BOARD_IS_ZX279132 != 0) ?
	       ZX279132_SMMU0_ERAM_START_BLOCK :
	       ZX279133_SMMU0_ERAM_START_BLOCK;
}

static inline u32 zx279133_smmu0_eram_alloc(const struct zx279133_eth *eth,
					    u32 *cursor, u32 depth)
{
	u32 base = *cursor;

	if ((BOARD_IS_ZX279132 != 0) &&
	    base < ZX279132_SMMU0_QMG_SKIP_END &&
	    base + depth > ZX279132_SMMU0_QMG_SKIP_START)
		base = ZX279132_SMMU0_QMG_SKIP_END;

	*cursor = base + depth;
	return base;
}

static inline u32 zx279133_eram_pre_qmg_block(const struct zx279133_eth *eth,
					      u32 blk133)
{
	return (BOARD_IS_ZX279132 != 0) ?
	       (blk133 - ZX279132_SMMU0_PRE_QMG_SHIFT) : blk133;
}

static inline u32 zx279133_eram_post_qmg_block(const struct zx279133_eth *eth,
					       u32 blk133)
{
	return (BOARD_IS_ZX279132 != 0) ?
	       (blk133 + ZX279132_SMMU0_POST_QMG_SHIFT) : blk133;
}

static inline u8 zx279133_pon_hw_port(const struct zx279133_eth *eth)
{
	return eth->primary_hw_port == 6 ? 0U : 6U;
}

static inline void zx279133_vlan_board_words(const struct zx279133_eth *eth,
					     u32 words[ZX279133_SMMU0_WORDS])
{
	words[0] = 0xffc00000U;
	words[1] = 0x0000ffffU;
	words[2] = 0xffffffffU;
	words[3] = 0x00003fffU;
	if (eth && ((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging))
		words[0] |= 0x000c0000U;
}

static inline bool zx279133_is_pon_hw_port(const struct zx279133_eth *eth,
					   u8 hw_port)
{
	return false && hw_port == zx279133_pon_hw_port(eth);
}

static __maybe_unused int zx279133_np_reset_prepare(struct zx279133_eth *eth)
{
	u32 value;
	int ret;

	value = readl(eth->base + ZX279133_SYS_SOFT_RESET);
	value &= ~ZX279133_SYS_SDET_RESET_N;
	writel(value, eth->base + ZX279133_SYS_SOFT_RESET);
	usleep_range(400, 450);

	value &= ~ZX279133_SYS_PON_RESET_N;
	writel(value, eth->base + ZX279133_SYS_SOFT_RESET);
	usleep_range(400, 450);
	value |= ZX279133_SYS_PON_RESET_N;
	writel(value, eth->base + ZX279133_SYS_SOFT_RESET);

	eth->sipc_saved[0] = readl(eth->base + ZX279133_SIPC_CFG);
	eth->sipc_saved[1] = readl(eth->base + ZX279133_SIPC_RX_GAP);
	eth->np_reset_prepared = true;
	writel((eth->sipc_saved[0] & ~ZX279133_SIPC_RX_SPA_MASK) |
	       ZX279133_SIPC_RX_SPA_VALUE, eth->base + ZX279133_SIPC_CFG);
	writel(ZX279133_SIPC_RX_GAP_VALUE, eth->base + ZX279133_SIPC_RX_GAP);

	ret = __zwrt_poll_fn(eth->base + ZX279133_GLOBAL_INIT_DONE, &value, (ZX279133_GLOBAL_INIT_DONE_MASK), (ZX279133_GLOBAL_INIT_DONE_MASK), false, 100, (((ulong)(40000) / ((100) ? (100) : 1UL)) + 5UL));
	usleep_range(200, 250);
	value = readl(eth->base + ZX279133_SYS_SOFT_RESET);
	writel(value | ZX279133_SYS_SDET_RESET_N,
	       eth->base + ZX279133_SYS_SOFT_RESET);
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "NPPT global initialization timed out: %#x\n",
				     value);

	return 0;
}

static noinline __maybe_unused void zx279133_save_offs(
	const void __iomem *base, const u32 *offs, u32 *dst, unsigned int n)
{
	unsigned int i;
	for (i = 0; i < n; i++)
		dst[i] = readl((const u8 __iomem *)base + offs[i]);
}


static __maybe_unused const u32 zx279133_greg_offsets[] = {
	ZX279133_GREG_BUFFER_SIZE,
	ZX279133_GREG_BUFFER_USABLE,
	ZX279133_GREG_RED_BUFFER_USABLE,
	0x0034,
	0x0038,
	0x003c,
	0x0040,
	0x004c,
	0x00d0,
	0x00d4,
};

static __maybe_unused void zx279133_greg_prepare(struct zx279133_eth *eth)
{
	unsigned int i;

	zx279133_save_offs(eth->base, zx279133_greg_offsets, eth->greg_saved, ARRAY_SIZE(zx279133_greg_offsets));

	writel(ZX279133_GREG_BUFFER_SIZE_VALUE,
	       eth->base + ZX279133_GREG_BUFFER_SIZE);
	writel(ZX279133_GREG_BUFFER_USABLE_VALUE,
	       eth->base + ZX279133_GREG_BUFFER_USABLE);
	writel(ZX279133_GREG_BUFFER_USABLE_VALUE,
	       eth->base + ZX279133_GREG_RED_BUFFER_USABLE);
	for (i = 3; i < 7; i++)
		writel(eth->greg_saved[i] | ZX279133_GREG_SMAC_RUNT_MASK,
		       eth->base + zx279133_greg_offsets[i]);
	writel(eth->greg_saved[7] | ZX279133_GREG_SMAC6_RUNT_MASK,
	       eth->base + zx279133_greg_offsets[7]);
	for (i = 8; i < ARRAY_SIZE(zx279133_greg_offsets); i++)
		writel(eth->greg_saved[i] | ZX279133_GREG_XMAC_RUNT_MASK,
		       eth->base + zx279133_greg_offsets[i]);
	eth->greg_prepared = true;
}

static __maybe_unused const u32 zx279133_dma_offsets[] = {
	ZX279133_DMA_AXI_MODE,
	ZX279133_DMA_AXI_RID0,
	ZX279133_DMA_AXI_RID1,
	ZX279133_DMA_AXI_WID,
	ZX279133_DMA_RDSE_GAP,
};

static __maybe_unused void zx279133_dma_prepare(struct zx279133_eth *eth)
{
	unsigned int i;

	(void)i;
	zx279133_save_offs(eth->base, zx279133_dma_offsets, eth->dma_saved, ARRAY_SIZE(zx279133_dma_offsets));

	writel(eth->dma_saved[0] & ~ZX279133_DMA_AXI_MODE_BIT,
	       eth->base + ZX279133_DMA_AXI_MODE);
	writel(0x000c0b0a, eth->base + ZX279133_DMA_AXI_RID0);
	writel(0x000f0e0d, eth->base + ZX279133_DMA_AXI_RID1);
	writel(0x000e0c0b, eth->base + ZX279133_DMA_AXI_WID);
	writel((eth->dma_saved[4] & ~ZX279133_DMA_RDSE_GAP_MASK) |
	       FIELD_PREP(ZX279133_DMA_RDSE_GAP_MASK, 8),
	       eth->base + ZX279133_DMA_RDSE_GAP);
	eth->dma_prepared = true;
}

static __maybe_unused const u32 zx279133_bmu_offsets[] = {
	ZX279133_BMU_ENABLE,
	ZX279133_BMU_BPPI_THRESH,
	ZX279133_BMU_BPO_THRESH,
	ZX279133_BMU_BPPE_BASE,
	ZX279133_BMU_JUMBO_BPPE_BASE,
	ZX279133_BMU_DESC_BASE,
	ZX279133_BMU_NORMAL_BASE,
	ZX279133_BMU_JUMBO_BASE,
	ZX279133_BMU_BUFFER_SIZE,
	ZX279133_BMU_NORMAL_CFG,
	ZX279133_BMU_JUMBO_CFG,
	ZX279133_BMU_NORMAL_INDEX_MAX,
	ZX279133_BMU_JUMBO_INDEX_MAX,
	ZX279133_BMU_NORMAL_RLS_CFG,
	ZX279133_BMU_JUMBO_RLS_CFG,
	ZX279133_BMU_NORMAL_COUNT_REG,
	ZX279133_BMU_JUMBO_COUNT_REG,
	ZX279133_BMU_USABLE_SIZE,
};

static __maybe_unused void zx279133_bmu_prepare(struct zx279133_eth *eth)
{
	u32 normal_count = eth->bmu_normal_count ?: ZX279133_BMU_NORMAL_COUNT;
	phys_addr_t normal_base = eth->bmu_base + ZX279133_BMU_BPPE_SIZE;
	phys_addr_t jumbo_base = normal_base +
		(phys_addr_t)normal_count * ZX279133_BMU_NORMAL_SIZE;
	phys_addr_t desc_base = jumbo_base +
		ZX279133_BMU_JUMBO_COUNT * ZX279133_BMU_JUMBO_SIZE;
	unsigned int i;

	(void)eth->bmu_saved;

	writel(0, eth->base + ZX279133_BMU_ENABLE);
	for (i = 0; i < normal_count; i++)
		iowrite16be(i, eth->bmu_mem + 2 * i);
	for (i = 0; i < ZX279133_BMU_JUMBO_COUNT; i++)
		iowrite16be(i, eth->bmu_mem + ZX279133_BMU_JUMBO_BPPE_OFFSET +
			    2 * i);
	/* Publish both BPPE tables before enabling the BMU. */
	wmb();

	writel(0x0104c040, eth->base + ZX279133_BMU_BPPI_THRESH);
	writel(0x0104c040, eth->base + ZX279133_BMU_BPO_THRESH);
	writel(lower_32_bits(eth->bmu_base),
	       eth->base + ZX279133_BMU_BPPE_BASE);
	writel(lower_32_bits(eth->bmu_base + ZX279133_BMU_JUMBO_BPPE_OFFSET),
	       eth->base + ZX279133_BMU_JUMBO_BPPE_BASE);
	writel(lower_32_bits(desc_base), eth->base + ZX279133_BMU_DESC_BASE);
	writel(lower_32_bits(normal_base), eth->base + ZX279133_BMU_NORMAL_BASE);
	writel(lower_32_bits(jumbo_base), eth->base + ZX279133_BMU_JUMBO_BASE);
	writel(ZX279133_BMU_NORMAL_SIZE |
	       ZX279133_BMU_JUMBO_SIZE << 16,
	       eth->base + ZX279133_BMU_BUFFER_SIZE);
	writel(normal_count << 16,
	       eth->base + ZX279133_BMU_NORMAL_CFG);
	writel(ZX279133_BMU_JUMBO_COUNT << 16,
	       eth->base + ZX279133_BMU_JUMBO_CFG);
	writel((normal_count >> 5) - 1,
	       eth->base + ZX279133_BMU_NORMAL_INDEX_MAX);
	writel((ZX279133_BMU_JUMBO_COUNT >> 5) - 1,
	       eth->base + ZX279133_BMU_JUMBO_INDEX_MAX);
	writel(normal_count << 16,
	       eth->base + ZX279133_BMU_NORMAL_RLS_CFG);
	writel(ZX279133_BMU_JUMBO_COUNT << 16,
	       eth->base + ZX279133_BMU_JUMBO_RLS_CFG);
	writel(normal_count,
	       eth->base + ZX279133_BMU_NORMAL_COUNT_REG);
	writel(ZX279133_BMU_JUMBO_COUNT,
	       eth->base + ZX279133_BMU_JUMBO_COUNT_REG);
	writel(ZX279133_GREG_BUFFER_USABLE_VALUE,
	       eth->base + ZX279133_BMU_USABLE_SIZE);
	writel(1, eth->base + ZX279133_BMU_ENABLE);
	/*
	 * ZX279132 BMU_BPPI_THRESH (0x3c004) has 8-bit [7:0]/[15:8] fields
	 * (vs 9-bit on ZX279133); vendor tm_bmu_init keeps 0x0104c040 and
	 * never writes 0x01058080 (which collapses low==high==0x80 and sets
	 * reserved BIT(16)).
	 */
	if (!(BOARD_IS_ZX279132 != 0))
		writel(0x01058080, eth->base + ZX279133_BMU_BPPI_THRESH);
	eth->bmu_prepared = true;
}

static __maybe_unused const u32 zx279133_qmg_offsets[] = {
	ZX279133_QMG_WOE_RED_WATERMARK,
	ZX279133_QMG_WATERMARK,
	ZX279133_QMG_DESC_OUT,
	ZX279133_QMG_WOE_OUT,
	ZX279133_QMG_DESC_IN,
	ZX279133_QMG_VR_GAP,
	ZX279133_QMG_RAM_REQ,
};

static __maybe_unused int zx279133_qmg_prepare(struct zx279133_eth *eth)
{
	u32 ram_mask = (BOARD_IS_ZX279132 != 0) ?
		       ZX279132_QMG_RAM_MASK : ZX279133_QMG_RAM_MASK;
	u32 woe_red_wm = (BOARD_IS_ZX279132 != 0) ? 0x4e00 :
			 ((BOARD_WOE_EXT_32B != 0) ? 0x3e00 : 0x5e00);
	u32 wm_hi = (BOARD_IS_ZX279132 != 0) ? 0x4800 :
		    ((BOARD_WOE_EXT_32B != 0) ? 0x4bb8 : 0x2bb8);
	u32 wm_lo = (BOARD_IS_ZX279132 != 0) ? 0x4e00 :
		    ((BOARD_WOE_EXT_32B != 0) ? 0x4fa0 : 0x2fa0);
	u32 desc_out = (BOARD_IS_ZX279132 != 0) ? 0x3000 :
		       ((BOARD_WOE_EXT_32B != 0) ? 0x3e00 : 0x4e00);
	u32 woe_out = (BOARD_WOE_EXT_32B != 0) ? 0 : 0x0fa0;
	u32 desc_in_hi = (BOARD_WOE_EXT_32B != 0) ? 0x5000 : 0x4000;
	u32 desc_in_lo = ((BOARD_IS_ZX279132 != 0) || (BOARD_WOE_EXT_32B != 0)) ?
			 0x5000 : 0x3000;
	u32 value;
	unsigned int i;
	int ret;

	for (i = 0; i < ARRAY_SIZE(zx279133_qmg_offsets); i++) {
		if ((BOARD_IS_ZX279132 != 0) &&
		    zx279133_qmg_offsets[i] == ZX279133_QMG_WOE_OUT) {
			eth->qmg_saved[i] = 0;
			continue;
		}
		eth->qmg_saved[i] = readl(eth->base + zx279133_qmg_offsets[i]);
	}
	eth->qmg_prepared = true;

	writel((eth->qmg_saved[0] & ~ZX279133_QMG_HIGH16_MASK) |
	       FIELD_PREP(ZX279133_QMG_HIGH16_MASK, woe_red_wm),
	       eth->base + ZX279133_QMG_WOE_RED_WATERMARK);
	writel(FIELD_PREP(ZX279133_QMG_HIGH16_MASK, wm_hi) |
	       FIELD_PREP(ZX279133_QMG_LOW16_MASK, wm_lo),
	       eth->base + ZX279133_QMG_WATERMARK);
	writel((eth->qmg_saved[2] &
		~(ZX279133_QMG_ENABLE_BIT | ZX279133_QMG_LOW16_MASK)) |
	       ZX279133_QMG_ENABLE_BIT |
	       FIELD_PREP(ZX279133_QMG_LOW16_MASK, desc_out),
	       eth->base + ZX279133_QMG_DESC_OUT);
	if (!(BOARD_IS_ZX279132 != 0))
		writel((eth->qmg_saved[3] &
			~(ZX279133_QMG_ENABLE_BIT | ZX279133_QMG_LOW16_MASK)) |
		       ZX279133_QMG_ENABLE_BIT |
		       FIELD_PREP(ZX279133_QMG_LOW16_MASK, woe_out),
		       eth->base + ZX279133_QMG_WOE_OUT);
	writel(FIELD_PREP(ZX279133_QMG_HIGH16_MASK, desc_in_hi) |
	       FIELD_PREP(ZX279133_QMG_LOW16_MASK, desc_in_lo),
	       eth->base + ZX279133_QMG_DESC_IN);
	writel(FIELD_PREP(ZX279133_QMG_VR_TOTAL_MASK, 70) |
	       FIELD_PREP(ZX279133_QMG_VR_UP_MASK, 20) |
	       FIELD_PREP(ZX279133_QMG_VR_DOWN_MASK, 50),
	       eth->base + ZX279133_QMG_VR_GAP);
	writel((eth->qmg_saved[6] & ~ram_mask) | ram_mask,
	       eth->base + ZX279133_QMG_RAM_REQ);

	ret = __zwrt_poll_fn(eth->base + ZX279133_QMG_RAM_DONE, &value, (ram_mask), (ram_mask), false, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		dev_err(eth->dev, "QMG RAM initialization timed out: %#x\n",
			value);

	return ret;
}

static __maybe_unused void zx279133_sopc_prepare(struct zx279133_eth *eth)
{
	eth->sopc_saved[0] = readl(eth->base + ZX279133_SOPC_CRC_PADDING);
	if (!(BOARD_IS_ZX279132 != 0))
		eth->sopc_saved[1] = readl(eth->base + ZX279133_SOPC_FIFO_THRESHOLD);

	writel(eth->sopc_saved[0] & ~ZX279133_SOPC_CRC_PADDING_MASK,
	       eth->base + ZX279133_SOPC_CRC_PADDING);
	if (!(BOARD_IS_ZX279132 != 0))
		writel((eth->sopc_saved[1] & ~ZX279133_SOPC_FIFO_THRESHOLD_MASK) |
		       (ZX279133_SOPC_FIFO_THRESHOLD_VALUE &
			ZX279133_SOPC_FIFO_THRESHOLD_MASK),
		       eth->base + ZX279133_SOPC_FIFO_THRESHOLD);
	eth->sopc_prepared = true;
}

static __maybe_unused const u32 zx279133_red_offsets[] = {
	ZX279133_RED_CFG,
	ZX279133_RED_IN_SHARE_MAX,
	ZX279133_RED_CPU133_CFG,
	ZX279133_RED_IDM_IN_SHARE_MAX,
	ZX279133_RED_WOE_IN_SHARE_MAX,
	ZX279133_RED_UP_IN_SHARE_MAX,
	ZX279133_RED_DOWN_IN_SHARE_MAX,
	ZX279133_RED_UP_OUT_MAX,
	ZX279133_RED_DOWN_OUT_MAX,
	ZX279133_RED_ALL_OUT_SHARE_MAX,
	ZX279133_RED_WOE_OUT_SHARE_MAX,
	ZX279133_RED_DESC_WATERMARK,
	ZX279133_RED_IDM_DESC_WATERMARK,
};

static __maybe_unused const u32 zx279133_red_np1_offsets[] = {
	ZX279133_RED_NP1_Q0_TH,
	ZX279133_RED_NP1_Q1_TH + 0x00,
	ZX279133_RED_NP1_Q1_TH + 0x04,
	ZX279133_RED_NP1_Q1_TH + 0x08,
	ZX279133_RED_NP1_Q1_TH + 0x0c,
	ZX279133_RED_NP1_Q1_TH + 0x10,
	ZX279133_RED_NP1_DESC_WM + 0x00,
	ZX279133_RED_NP1_DESC_WM + 0x04,
	ZX279133_RED_NP1_DESC_WM + 0x08,
	ZX279133_RED_NP1_DESC_WM + 0x0c,
	ZX279133_RED_NP1_DESC_WM + 0x10,
	ZX279133_RED_NP1_DESC_WM + 0x14,
	ZX279133_RED_NP1_ISU_TH + 0x00,
	ZX279133_RED_NP1_ISU_TH + 0x04,
	ZX279133_RED_NP1_ISU_TH + 0x08,
	ZX279133_RED_NP1_ISU_TH + 0x0c,
	ZX279133_RED_NP1_ISU_TH + 0x10,
	ZX279133_RED_NP1_ISU_TH + 0x14,
};

/* red_ind_write(): gate the auto-gate, wait idle, command, data words. */
static noinline __maybe_unused void zx279133_red_ind_write(struct zx279133_eth *eth, u32 ram_id,
				   u32 addr, const u32 *data, unsigned int count)
{
	u32 gate = readl(eth->base + ZX279133_RED_AUTO_GATE_REG);
	u32 val;
	unsigned int i;

	if (gate & ZX279133_RED_AUTO_GATE_BIT)
		writel(gate & ~ZX279133_RED_AUTO_GATE_BIT,
		       eth->base + ZX279133_RED_AUTO_GATE_REG);

	__zwrt_poll_fn(eth->base + ZX279133_RED_IND_DONE, &val, (ZX279133_RED_IND_DONE_BIT), 0U, true, 10, (((ulong)(200) / ((10) ? (10) : 1UL)) + 5UL));

	writel(addr | FIELD_PREP(ZX279133_RED_IND_RAM_ID_MASK, ram_id),
	       eth->base + ZX279133_RED_IND_CMD);
	for (i = count; i > 0; i--)
		writel(data[i - 1],
		       eth->base + ZX279133_RED_IND_DATA + 4 * (i - 1));

	writel(gate, eth->base + ZX279133_RED_AUTO_GATE_REG);
}

/*
 * F7005MV3 np.ko red_init (0xdb7b0) + red_np1_config(256, 256) (0x54134):
 * program all 6 NP1 loopback queues (0..5) with Q_TH = 272, DESC_WM = 0x100,
 * and LEFT_ISU_TH = (20 << 16) | 0x100 so IPv6 SDT 0x0d Pass 1 (QID 7 ->
 * RED 399) never deadlocks on cold-reset-zero descriptor watermarks.
 */
static __maybe_unused void zx279133_red_np1_prepare(struct zx279133_eth *eth)
{
	unsigned int i, q;

	for (i = 0; i < ARRAY_SIZE(zx279133_red_np1_offsets); i++)
		eth->red_np1_saved[i] =
			readl(eth->base + zx279133_red_np1_offsets[i]);

	writel((eth->red_np1_saved[0] & ~ZX279133_RED_NP1_TH_MASK) |
	       ZX279133_RED_NP1_TH_VALUE,
	       eth->base + ZX279133_RED_NP1_Q0_TH);
	for (q = 1; q < ZX279133_RED_NP1_QUEUE_COUNT; q++)
		writel((eth->red_np1_saved[q] & ~ZX279133_RED_NP1_TH_MASK) |
		       ZX279133_RED_NP1_TH_VALUE,
		       eth->base + ZX279133_RED_NP1_Q1_TH + 4 * (q - 1));
	for (q = 0; q < ZX279133_RED_NP1_QUEUE_COUNT; q++)
		writel((eth->red_np1_saved[6 + q] &
			~ZX279133_RED_NP1_DESC_MASK) |
		       ZX279133_RED_NP1_DESC_VALUE,
		       eth->base + ZX279133_RED_NP1_DESC_WM + 4 * q);
	for (q = 0; q < ZX279133_RED_NP1_QUEUE_COUNT; q++)
		writel((eth->red_np1_saved[12 + q] &
			~(ZX279133_RED_NP1_LEFT_MASK |
			  ZX279133_RED_NP1_TH_MASK)) |
		       FIELD_PREP(ZX279133_RED_NP1_LEFT_MASK,
				  ZX279133_RED_NP1_LEFT_VALUE) |
		       ZX279133_RED_NP1_ISU_VALUE,
		       eth->base + ZX279133_RED_NP1_ISU_TH + 4 * q);
}

/* tm_red_buffer_initial(): 401-queue RED buffer configuration. */
static __maybe_unused void zx279133_red_buffer_prepare(struct zx279133_eth *eth)
{
	static const u32 buffer_cfg[4] = {
		0xff803fff, 0x0100ff80, 0x00100200, 0x00000020,
	};
	u32 in_guard;
	u32 in_max;
	u32 out_max;
	u32 word;
	unsigned int q;

	for (q = 0; q < ZX279133_RED_QUEUE_COUNT - 1; q++) {
		in_guard = 0x20;
		in_max = 0x0834;
		out_max = 0x0c00;
		if (q >= 320 && q < 360) {
			in_guard = 0x40;
			in_max = 0x0200;
			out_max = 0x0e00;
		} else if (q >= 360 && q < 376) {
			in_guard = 0x80;
			in_max = 0x0400;
			out_max = 0x0e00;
		}

		word = 0x20 | (out_max << 12);
		zx279133_red_ind_write(eth, 0, q, &word, 1);
		word = in_guard | (in_max << 14);
		zx279133_red_ind_write(eth, 2, q, &word, 1);
		zx279133_red_ind_write(eth, 4, q, buffer_cfg, 4);
	}

	q = ZX279133_RED_QUEUE_COUNT - 1;
	word = 0x0080 << 12;
	zx279133_red_ind_write(eth, 0, q, &word, 1);
	word = 0x20 | (0x0400 << 14);
	zx279133_red_ind_write(eth, 2, q, &word, 1);
	zx279133_red_ind_write(eth, 4, q, buffer_cfg, 4);
}

static __maybe_unused bool zx279132_red_skip_reg(u32 off)
{
	return off == ZX279133_RED_CPU133_CFG ||
	       off == ZX279133_RED_IDM_IN_SHARE_MAX ||
	       off == ZX279133_RED_WOE_IN_SHARE_MAX ||
	       off == ZX279133_RED_WOE_OUT_SHARE_MAX;
}

static __maybe_unused void zx279133_red_prepare(struct zx279133_eth *eth)
{
	u32 normal_count = eth->bmu_normal_count ?: ZX279133_BMU_NORMAL_COUNT;
	u32 in_share_max = (normal_count < ZX279133_BMU_ONU_NORMAL_COUNT) ?
			   0x1000 : 0x1400;
	u32 up_in_share_max = (normal_count < ZX279133_BMU_ONU_NORMAL_COUNT) ?
			      0x0e00 : 0x1200;
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(zx279133_red_offsets); i++) {
		if ((BOARD_IS_ZX279132 != 0) &&
		    zx279132_red_skip_reg(zx279133_red_offsets[i])) {
			eth->red_saved[i] = 0;
			continue;
		}
		eth->red_saved[i] = readl(eth->base + zx279133_red_offsets[i]);
	}

	if ((BOARD_IS_ZX279132 != 0)) {
		/*
		 * G7615 np.ko red_init (0xa2a60): RED_CFG=0x16 (cfg_enable=2 |
		 * share_mode | open_out_en), ALL_SHARE_MAX (0x20050)=0x5800,
		 * CW_IN_SHARE_MAX (0x20068)=0x500 (CPU/IDM + WOE admission),
		 * and 0x20088 = (0x20 << 16) | 0x400 (np1/cw desc watermarks).
		 * Skip CPU133-only 0x2024c/0x20260..74/0x20344..7c.
		 */
		eth->red_132_saved[0] =
			readl(eth->base + ZX279132_RED_ALL_SHARE_MAX);
		eth->red_132_saved[1] =
			readl(eth->base + ZX279132_RED_CW_IN_SHARE_MAX);

		writel((eth->red_saved[0] & ~ZX279132_RED_CFG_MASK) |
		       ZX279132_RED_CFG_VALUE,
		       eth->base + ZX279133_RED_CFG);
		writel((eth->red_132_saved[0] & ~ZX279133_RED_LOW16_MASK) |
		       0x5800U, eth->base + ZX279132_RED_ALL_SHARE_MAX);
		writel((eth->red_saved[1] & ~ZX279133_RED_SHARE14_MASK) |
		       in_share_max, eth->base + ZX279133_RED_IN_SHARE_MAX);
		writel((eth->red_132_saved[1] & ~ZX279133_RED_SHARE14_MASK) |
		       0x500U, eth->base + ZX279132_RED_CW_IN_SHARE_MAX);
		writel((eth->red_saved[5] & ~ZX279133_RED_SHARE14_MASK) |
		       up_in_share_max, eth->base + ZX279133_RED_UP_IN_SHARE_MAX);
		writel((eth->red_saved[6] & ~ZX279133_RED_SHARE14_MASK) | 0x400,
		       eth->base + ZX279133_RED_DOWN_IN_SHARE_MAX);
		writel((eth->red_saved[7] & ~ZX279133_RED_LOW16_MASK) | 0x1000,
		       eth->base + ZX279133_RED_UP_OUT_MAX);
		writel((eth->red_saved[8] & ~ZX279133_RED_LOW16_MASK) | 0x3000,
		       eth->base + ZX279133_RED_DOWN_OUT_MAX);
		writel((eth->red_saved[9] & ~ZX279133_RED_LOW16_MASK) | 0x4000,
		       eth->base + ZX279133_RED_ALL_OUT_SHARE_MAX);
		writel(0x60002000, eth->base + ZX279133_RED_DESC_WATERMARK);
		writel(0x00200400, eth->base + ZX279133_RED_IDM_DESC_WATERMARK);
		zx279133_red_buffer_prepare(eth);
		eth->red_prepared = true;
		return;
	}

	writel((eth->red_saved[0] & ~ZX279133_RED_CFG_MASK) | 0x7e,
	       eth->base + ZX279133_RED_CFG);
	writel((eth->red_saved[1] & ~ZX279133_RED_SHARE14_MASK) | in_share_max,
	       eth->base + ZX279133_RED_IN_SHARE_MAX);
	writel(0x000a0001, eth->base + ZX279133_RED_CPU133_CFG);
	writel((eth->red_saved[3] & ~ZX279133_RED_SHARE15_MASK) | 0x500,
	       eth->base + ZX279133_RED_IDM_IN_SHARE_MAX);
	writel((eth->red_saved[4] & ~ZX279133_RED_SHARE15_MASK) | 0x500,
	       eth->base + ZX279133_RED_WOE_IN_SHARE_MAX);
	writel((eth->red_saved[5] & ~ZX279133_RED_SHARE14_MASK) |
	       up_in_share_max, eth->base + ZX279133_RED_UP_IN_SHARE_MAX);
	writel((eth->red_saved[6] & ~ZX279133_RED_SHARE14_MASK) | 0x400,
	       eth->base + ZX279133_RED_DOWN_IN_SHARE_MAX);
	writel((eth->red_saved[7] & ~ZX279133_RED_LOW16_MASK) | 0x1000,
	       eth->base + ZX279133_RED_UP_OUT_MAX);
	writel((eth->red_saved[8] & ~ZX279133_RED_LOW16_MASK) | 0x3000,
	       eth->base + ZX279133_RED_DOWN_OUT_MAX);
	writel((eth->red_saved[9] & ~ZX279133_RED_LOW16_MASK) | 0x4000,
	       eth->base + ZX279133_RED_ALL_OUT_SHARE_MAX);
	writel((eth->red_saved[10] & ~ZX279133_RED_SHARE15_MASK) | 0x3000,
	       eth->base + ZX279133_RED_WOE_OUT_SHARE_MAX);
	writel(0x60002000, eth->base + ZX279133_RED_DESC_WATERMARK);
	writel((eth->red_saved[12] & ~ZX279133_RED_LOW16_MASK) | 0x500,
	       eth->base + ZX279133_RED_IDM_DESC_WATERMARK);
	zx279133_red_np1_prepare(eth);
	zx279133_red_buffer_prepare(eth);
	eth->red_prepared = true;
}

static __maybe_unused const u32 zx279133_ssch_offsets[] = {
	ZX279133_SSCH_CFG,
	ZX279133_SSCH_SPEND_BYTE,
	ZX279133_SSCH_FILL_TIME,
	ZX279133_SSCH_AGING_TIME,
	ZX279133_SSCH_MODE0,
	ZX279133_SSCH_MODE1,
	ZX279133_SSCH_QUEUE_ENABLE0,
	ZX279133_SSCH_QUEUE_ENABLE1,
};

/*
 * OEM np.ko:ssch_ind_write (0x5ae14): command precedes data (poll 0x2c018
 * BIT(0) -> write 0x2c014 -> poll 0x2c018 BIT(0) -> write 0x2c01c), serialized
 * under np_ind_lock with 0x00b8 BIT(6) scheduler auto-gate cleared.
 */
static noinline __maybe_unused int zx279133_ssch_ind_write_locked(struct zx279133_eth *eth, u8 ram,
					  u8 index, u32 val)
{
	u32 cmd, status;
	int ret;

	ret = __zwrt_poll_fn(eth->base + ZX279133_SSCH_IND_DONE, &status, (ZX279133_SSCH_IND_DONE_BIT), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return ret;

	cmd = (readl(eth->base + ZX279133_SSCH_IND_CMD) &
	       ~ZX279133_SSCH_IND_CMD_MASK) |
	      ((u32)(ram & 0xfU) << 22) | (index & 0x7fU);
	writel(cmd, eth->base + ZX279133_SSCH_IND_CMD);

	ret = __zwrt_poll_fn(eth->base + ZX279133_SSCH_IND_DONE, &status, (ZX279133_SSCH_IND_DONE_BIT), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return ret;

	writel(val, eth->base + ZX279133_SSCH_IND_DATA);
	return 0;
}

static __maybe_unused int zx279133_ssch_prepare(struct zx279133_eth *eth)
{
	u32 comp_fill = ((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) ?
			zx279133_ssch_companion_fill(eth) : 0x1fffffffU;
	unsigned int i;
	u32 gate;
	int ret = 0;

	zx279133_save_offs(eth->base, zx279133_ssch_offsets, eth->ssch_saved, ARRAY_SIZE(zx279133_ssch_offsets));
	eth->ssch_prepared = true;

	/*
	 * SoC-level cold-start initialization across all boards (SR1010,
	 * SR1010 Max, and PON ONUs) without relying on U-Boot residuals:
	 *  - Quiesce global shaper BIT(0)=0 and clear all per-port/per-queue
	 *    shapers (0x2c000 BIT(11:2)=0, 0x2c060=0, 0x2c064=0) while loading
	 *    indirect RAMs, with SP mode cleared (MODE0=0, MODE1=0 = pure DWRR).
	 *  - Program MTU-safe uniform 0x1000 (4096 B >= 1536 B) DWRR quantum
	 *    across all physical UNI/WAN queues Q0..Q63 (ports 0..7), while
	 *    preserving OEM 0x100 on Port 8 (Q64..71 = RED 384..391 CPU RX).
	 */
	writel((eth->ssch_saved[0] & ~ZX279133_SSCH_FLAT_CFG_MASK) | 0x3002U,
	       eth->base + ZX279133_SSCH_CFG);
	writel(0, eth->base + ZX279133_SSCH_MODE0);
	writel(0, eth->base + ZX279133_SSCH_MODE1);
	writel(0, eth->base + ZX279133_SSCH_QUEUE_ENABLE0);
	writel(0, eth->base + ZX279133_SSCH_QUEUE_ENABLE1);

	mutex_lock(&eth->np_ind_lock);
	gate = readl(eth->base + ZX279133_SCH_AUTO_GATE_REG);
	if (gate & ZX279133_SCH_AUTO_GATE_BIT)
		writel(gate & ~ZX279133_SCH_AUTO_GATE_BIT,
		       eth->base + ZX279133_SCH_AUTO_GATE_REG);

	for (i = 0; i < ZX279133_SSCH_QUEUE_COUNT; i++) {
		u32 ssch_q_weight = (i < 64U) ? 0x1000U : 0x100U;

		ret = zx279133_ssch_ind_write_locked(eth, 0, i, ssch_q_weight);
		if (ret)
			goto out_gate;
		ret = zx279133_ssch_ind_write_locked(eth, 3, i, 0x1fffffffU);
		if (ret)
			goto out_gate;
		ret = zx279133_ssch_ind_write_locked(eth, 4, i, 0x1fffffU);
		if (ret)
			goto out_gate;
	}
	for (i = 0; i < ZX279133_SSCH_PORT_COUNT; i++) {
		bool pace_comp = ((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) && i == 4U &&
				 comp_fill < 0x1fffffffU;

		ret = zx279133_ssch_ind_write_locked(eth, 1, i,
						     pace_comp ? comp_fill : 0x1fffffffU);
		if (ret)
			goto out_gate;
		ret = zx279133_ssch_ind_write_locked(eth, 2, i,
						     pace_comp ? 2560U : 0x1fffffU);
		if (ret)
			goto out_gate;
	}

out_gate:
	if (gate & ZX279133_SCH_AUTO_GATE_BIT) {
		u32 cur = readl(eth->base + ZX279133_SCH_AUTO_GATE_REG);

		writel(cur | ZX279133_SCH_AUTO_GATE_BIT,
		       eth->base + ZX279133_SCH_AUTO_GATE_REG);
	}
	mutex_unlock(&eth->np_ind_lock);
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "SSCH indirect RAM init timed out\n");

	writel((eth->ssch_saved[1] & ~ZX279133_SSCH_SPEND_BYTE_MASK) | 0x814U,
	       eth->base + ZX279133_SSCH_SPEND_BYTE);
	writel((eth->ssch_saved[2] & ~ZX279133_SSCH_FILL_TIME_MASK) | 0x400U,
	       eth->base + ZX279133_SSCH_FILL_TIME);
	writel(250000000, eth->base + ZX279133_SSCH_AGING_TIME);
	writel((eth->ssch_saved[0] & ~ZX279133_SSCH_FLAT_CFG_MASK) |
	       (((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) ? 0x3043U :
		(zx279133_qos_enabled() ? 0x3003U : 0x3002U)),
	       eth->base + ZX279133_SSCH_CFG);
	return 0;
}

static __maybe_unused const u32 zx279133_wsch_offsets[] = {
	ZX279133_WSCH_CFG,
	ZX279133_WSCH_SPEND_BYTE,
	ZX279133_WSCH_FILL_TIME,
	ZX279133_WSCH_NP1_FILL(0),
	ZX279133_WSCH_NP1_FILL(1),
	ZX279133_WSCH_NP1_FILL(2),
	ZX279133_WSCH_NP1_FILL(3),
	ZX279133_WSCH_NP1_FILL(4),
	ZX279133_WSCH_NP1_FILL(5),
	ZX279133_WSCH_NP1_MAX(0),
	ZX279133_WSCH_NP1_MAX(1),
	ZX279133_WSCH_NP1_MAX(2),
	ZX279133_WSCH_NP1_MAX(3),
	ZX279133_WSCH_NP1_MAX(4),
	ZX279133_WSCH_NP1_MAX(5),
};

/*
 * F7005MV3 np.ko wschRegTable (.data+0xaf50) + tm_wsch_initial (0xdaf34):
 * clear per-queue shaper gates [13:2], set woe/np1 spend_byte = 24 (0x1818),
 * fill_time = 0x400, and open all 6 NP1 loopback queue token buckets to max.
 */
static __maybe_unused void zx279133_wsch_prepare(struct zx279133_eth *eth)
{
	unsigned int i, q;

	/* WSCH (0x2c400..0x2c4a4) is a ZX279133-only scheduler block. */
	if ((BOARD_IS_ZX279132 != 0))
		return;

	(void)i;
	zx279133_save_offs(eth->base, zx279133_wsch_offsets, eth->wsch_saved, ARRAY_SIZE(zx279133_wsch_offsets));

	for (q = 0; q < ZX279133_RED_NP1_QUEUE_COUNT; q++) {
		writel((eth->wsch_saved[3 + q] & ~ZX279133_WSCH_NP1_FILL_MASK) |
		       ZX279133_WSCH_NP1_FILL_MASK,
		       eth->base + ZX279133_WSCH_NP1_FILL(q));
		writel((eth->wsch_saved[9 + q] & ~ZX279133_WSCH_NP1_MAX_MASK) |
		       ZX279133_WSCH_NP1_MAX_MASK,
		       eth->base + ZX279133_WSCH_NP1_MAX(q));
	}
	writel((eth->wsch_saved[1] & ~ZX279133_WSCH_SPEND_BYTE_MASK) |
	       ZX279133_WSCH_SPEND_BYTE_VALUE,
	       eth->base + ZX279133_WSCH_SPEND_BYTE);
	writel((eth->wsch_saved[2] & ~ZX279133_WSCH_FILL_TIME_MASK) | 0x400,
	       eth->base + ZX279133_WSCH_FILL_TIME);
	writel((eth->wsch_saved[0] & ~ZX279133_WSCH_QUEUE_SHARP_MASK) |
	       ZX279133_WSCH_SHARP_ENABLE,
	       eth->base + ZX279133_WSCH_CFG);
	eth->wsch_prepared = true;
}

static __maybe_unused void zx279133_woe_sch_prepare(struct zx279133_eth *eth)
{
	eth->woe_sch_saved[0] = readl(eth->base + ZX279133_WOE_SCH_CFG);
	eth->woe_sch_saved[1] = readl(eth->base + ZX279133_WOE_SCH_FILL_TIME);

	writel(eth->woe_sch_saved[0] | ZX279133_WOE_SCH_SHARP_ENABLE,
	       eth->base + ZX279133_WOE_SCH_CFG);
	writel((eth->woe_sch_saved[1] & ~ZX279133_WOE_SCH_FILL_TIME_MASK) |
	       0x400, eth->base + ZX279133_WOE_SCH_FILL_TIME);
	eth->woe_sch_prepared = true;
}

static __maybe_unused const u32 zx279133_usch_offsets[] = {
	ZX279133_USCH_CFG,
	ZX279133_USCH_AGING_TIME,
	ZX279133_USCH_SPEND_BYTE,
	ZX279133_USCH_FILL_TIME,
	ZX279133_USCH_PON_SHARP_FILL,
	ZX279133_USCH_PON_SHARP_MAX,
	ZX279133_USCH_SW_AGE_CFG,
};

/*
 * OEM np.ko:usch_ind_write (0x5ec6c) + usch_set_indirect_rw_cmd (0x5e920):
 * command precedes data (poll 0x28018 BIT(0) -> write 0x28014 -> poll 0x28018
 * BIT(0) -> write 0x2801c), serialized under np_ind_lock with 0x00b8 BIT(6)
 * scheduler auto-gate cleared across the transaction.
 */
static noinline __maybe_unused int zx279133_usch_ind_write_locked(struct zx279133_eth *eth, u8 ram,
					  u16 index, u32 val)
{
	u32 cmd, status;
	int ret;

	ret = __zwrt_poll_fn(eth->base + ZX279133_USCH_IND_DONE, &status, (ZX279133_USCH_IND_DONE_BIT), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return ret;

	cmd = (readl(eth->base + ZX279133_USCH_IND_CMD) &
	       ~ZX279133_USCH_IND_CMD_MASK) |
	      ((u32)(ram & 0xfU) << 22) | (index & 0x1ffU);
	writel(cmd, eth->base + ZX279133_USCH_IND_CMD);

	ret = __zwrt_poll_fn(eth->base + ZX279133_USCH_IND_DONE, &status, (ZX279133_USCH_IND_DONE_BIT), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return ret;

	writel(val, eth->base + ZX279133_USCH_IND_DATA);
	return 0;
}

static __maybe_unused int zx279133_usch_prepare(struct zx279133_eth *eth)
{
	unsigned int i, tcont, q;
	u32 gate;
	int ret = 0;

	zx279133_save_offs(eth->base, zx279133_usch_offsets, eth->usch_saved, ARRAY_SIZE(zx279133_usch_offsets));
	for (tcont = 0; tcont < ZX279133_USCH_TCONT_COUNT; tcont++)
		eth->usch_mount_saved[tcont] =
			readl(eth->base + ZX279133_USCH_QUESCH_MOUNT(tcont));
	eth->usch_prepared = true;

	/*
	 * SoC-level cold-start initialization across all boards (SR1010,
	 * SR1010 Max, and PON ONUs) without relying on U-Boot residuals:
	 *  1. Quiesce USCH_CFG (0x28000) and clear USCH_SW_AGE_CFG (0x28008).
	 *  2. Mount all 8 queues Q0..Q7 onto stage-2 secsch 0 (0x000000ff) at
	 *     0x28340 + 4*tcont for all 40 T-CONTs per OEM switch.ko:sw_qos_init
	 *     (0xb0e0..0xb1a4) + np.ko:usch_set_quesch_mount_tcont_que (0x5f4a8).
	 *  3. Initialize all 10 writable USCH indirect RAMs (RAM 0..3, 5..10)
	 *     and enable DWRR + secsch DWRR + non-drop aging (USCH_CFG = 0x4e,
	 *     all four pon/quesch/tcont/pq shaper bits [7,5,4,0] = 0).
	 */
	writel(eth->usch_saved[0] &
	       ~(ZX279133_USCH_PON_SHARP_EN | ZX279133_USCH_CFG_MASK),
	       eth->base + ZX279133_USCH_CFG);
	writel(eth->usch_saved[6] & ~ZX279133_USCH_SW_AGE_MASK,
	       eth->base + ZX279133_USCH_SW_AGE_CFG);
	for (tcont = 0; tcont < ZX279133_USCH_TCONT_COUNT; tcont++)
		writel(0x000000ffU,
		       eth->base + ZX279133_USCH_QUESCH_MOUNT(tcont));

	mutex_lock(&eth->np_ind_lock);
	gate = readl(eth->base + ZX279133_SCH_AUTO_GATE_REG);
	if (gate & ZX279133_SCH_AUTO_GATE_BIT)
		writel(gate & ~ZX279133_SCH_AUTO_GATE_BIT,
		       eth->base + ZX279133_SCH_AUTO_GATE_REG);

	for (tcont = 0; tcont < ZX279133_USCH_TCONT_COUNT; tcont++) {
		ret = zx279133_usch_ind_write_locked(eth, 0, tcont, 0x00U);
		if (ret)
			goto out_gate;
		ret = zx279133_usch_ind_write_locked(eth, 5, tcont, 0x1fffffU);
		if (ret)
			goto out_gate;
		ret = zx279133_usch_ind_write_locked(eth, 6, tcont, 0x3fffffU);
		if (ret)
			goto out_gate;
		ret = zx279133_usch_ind_write_locked(eth, 7, tcont, 0x00U);
		if (ret)
			goto out_gate;

		for (q = 0; q < 8; q++) {
			u16 qidx = tcont * 8 + q;
			u32 usch_q_weight = (tcont >= 1U) ? 0x1000U : 0x100U;

			ret = zx279133_usch_ind_write_locked(eth, 1, qidx,
							     usch_q_weight);
			if (ret)
				goto out_gate;
			if (tcont < ZX279133_USCH_PQ_SHARP_TCONTS) {
				ret = zx279133_usch_ind_write_locked(
					eth, 2, qidx, 0x1fffffU);
				if (ret)
					goto out_gate;
				ret = zx279133_usch_ind_write_locked(
					eth, 3, qidx, 0x3fffffU);
				if (ret)
					goto out_gate;
			}
		}
	}

	for (i = 0; i < ZX279133_USCH_SECSCH_COUNT; i++) {
		ret = zx279133_usch_ind_write_locked(eth, 8, i, 0x100U);
		if (ret)
			goto out_gate;
		if (i < ZX279133_USCH_QUESCH_SHARP_COUNT) {
			ret = zx279133_usch_ind_write_locked(eth, 9, i,
							     0x1fffffU);
			if (ret)
				goto out_gate;
			ret = zx279133_usch_ind_write_locked(eth, 10, i,
							     0x3fffffU);
			if (ret)
				goto out_gate;
		}
	}

out_gate:
	if (gate & ZX279133_SCH_AUTO_GATE_BIT) {
		u32 cur = readl(eth->base + ZX279133_SCH_AUTO_GATE_REG);

		writel(cur | ZX279133_SCH_AUTO_GATE_BIT,
		       eth->base + ZX279133_SCH_AUTO_GATE_REG);
	}
	mutex_unlock(&eth->np_ind_lock);
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "USCH indirect RAM init timed out\n");

	writel((eth->usch_saved[2] & ~ZX279133_USCH_SPEND_BYTE_MASK) | 20U,
	       eth->base + ZX279133_USCH_SPEND_BYTE);
	writel((eth->usch_saved[3] & ~ZX279133_USCH_FILL_TIME_MASK) | 0x400U,
	       eth->base + ZX279133_USCH_FILL_TIME);
	writel((eth->usch_saved[4] & ~ZX279133_USCH_SHARP_FILL_MASK) |
	       0x1fffffU, eth->base + ZX279133_USCH_PON_SHARP_FILL);
	writel((eth->usch_saved[5] & ~ZX279133_USCH_SHARP_MAX_MASK) |
	       0x3fffffU, eth->base + ZX279133_USCH_PON_SHARP_MAX);
	writel(250000000, eth->base + ZX279133_USCH_AGING_TIME);
	writel((eth->usch_saved[0] &
		~(ZX279133_USCH_PON_SHARP_EN | ZX279133_USCH_CFG_MASK)) |
	       ZX279133_USCH_FLAT_CFG_MASK, eth->base + ZX279133_USCH_CFG);
	return 0;
}

static __maybe_unused const u32 zx279133_uopc_offsets[] = {
	ZX279133_UOPC_BURST_NUM,
	ZX279133_UOPC_FIFO_DEPTH,
	ZX279133_UOPC_FIFO_ENABLE0,
	ZX279133_UOPC_FIFO_ENABLE1,
	ZX279133_UOPC_FIFO_SELECT0,
	ZX279133_UOPC_FIFO_SELECT1,
	ZX279133_UOPC_FIFO_BASE0,
	ZX279133_UOPC_FIFO_BASE1,
	ZX279133_UOPC_FIFO_BASE2,
	ZX279133_UOPC_FIFO_BASE3,
	ZX279133_UOPC_FIFO_BASE4,
	ZX279133_UOPC_INFO_AFULL_GAP,
	ZX279133_UOPC_PRE_AFULL_GAP0,
	ZX279133_UOPC_PRE_AFULL_GAP1,
	ZX279133_UOPC_GAP_MODE,
};

static __maybe_unused int zx279133_uopc_set_tcont_mode(struct zx279133_eth *eth)
{
	u32 value;
	int ret;

	ret = __zwrt_poll_fn(eth->base + ZX279133_UOPC_TCONT_CMD, &value, (ZX279133_UOPC_TCONT_CMD_BIT), 0U, false, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "UOPC tcont command remained busy: %#x\n",
				     value);

	/* OEM np.ko:uopc_set_tcont_mode(0) clears mode bits without pulsing BIT(3) */
	writel(value & ~ZX279133_UOPC_TCONT_MODE_MASK,
	       eth->base + ZX279133_UOPC_TCONT_CMD);
	return 0;
}

static __maybe_unused int zx279133_uopc_command(struct zx279133_eth *eth)
{
	u32 value;
	int ret;

	ret = __zwrt_poll_fn(eth->base + ZX279133_UOPC_TCONT_CMD, &value, (ZX279133_UOPC_TCONT_CMD_BIT), 0U, false, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "UOPC tcont command remained busy: %#x\n",
				     value);

	writel(value | ZX279133_UOPC_TCONT_CMD_BIT,
	       eth->base + ZX279133_UOPC_TCONT_CMD);

	ret = __zwrt_poll_fn(eth->base + ZX279133_UOPC_TCONT_CMD, &value, (ZX279133_UOPC_TCONT_CMD_BIT), 0U, false, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "UOPC tcont command timed out: %#x\n",
				     value);

	return 0;
}

/*
 * Apply exact F7005MV3 np.ko:tm_uopc_initial (0xdb06c..0xdb4b4) 160-cell SRAM
 * allocation:
 *  - EPON / 10G-EPON WAN (modes 0/1/4): 8 FIFOs x 20 cells = 160,
 *    FIFO_SELECT0 = 0x0000a954.
 *  - GPON / XG-PON / XGS-PON WAN (modes 6/7/8) or Ethernet UNI WAN:
 *    17 FIFOs (8 + 8*10 + 8*9 = 160), FIFO_SELECT0 = 0xaaa95554.
 *  - PRE_AFULL_GAP0/1 (0x30254/258): OEM checks g_pon_work_mode & 0x500
 *    (10G US: 10G-EPON Sym mode 4 & XGS-PON mode 8) -> 0x00100010; all other
 *    modes (including 10G-EPON Asym mode 1 & 1G-EPON mode 0) -> 0x00110011.
 *  - UOPC_GAP_MODE (0x30064) is programmed BEFORE the single INIT_TCONT_REQ
 *    pulse, followed by UOPC_INFO_AFULL_GAP (0x30250) = 10.
 */
static __maybe_unused int zx279133_uopc_apply_wan_mode(struct zx279133_eth *eth, bool pon_wan)
{
	u8 pon_mode = READ_ONCE(eth->pon_mode);
	bool is_epon = pon_wan && false &&
		       (pon_mode == 0 || pon_mode == 1 || pon_mode == 4);
	bool is_10g_us = pon_wan && false &&
			 (pon_mode == 4 || pon_mode == 8);
	u32 pre_gap = is_10g_us ? 0x00100010U : 0x00110011U;
	int ret;

	if (!eth->uopc_prepared)
		return 0;

	if (eth->usch_prepared) {
		u32 live_sharp;

		(void)zx279133_native_usch_sync_tcont0(eth, is_epon);
		mutex_lock(&eth->np_ind_lock);
		live_sharp = readl(eth->base + ZX279133_USCH_CFG) &
			     (ZX279133_USCH_TCONT_SHARP_EN |
			      ZX279133_USCH_PQ_SHARP_EN);
		if (!zx279133_qos_enabled()) {
			if (!READ_ONCE(eth->epon_1g_cap_applied))
				live_sharp &= ~ZX279133_USCH_TCONT_SHARP_EN;
			if (!READ_ONCE(eth->epon_usch_quiesced))
				live_sharp &= ~ZX279133_USCH_PQ_SHARP_EN;
		}
		if (is_epon && READ_ONCE(eth->epon_usch_quiesced))
			live_sharp |= ZX279133_USCH_PQ_SHARP_EN;
		writel((eth->usch_saved[0] &
			~(ZX279133_USCH_PON_SHARP_EN | ZX279133_USCH_CFG_MASK)) |
		       ZX279133_USCH_FLAT_CFG_MASK | live_sharp,
		       eth->base + ZX279133_USCH_CFG);
		mutex_unlock(&eth->np_ind_lock);
	}

	ret = zx279133_uopc_set_tcont_mode(eth);
	if (ret)
		return ret;

	writel(pon_wan ? (eth->uopc_saved[14] | BIT(0)) :
			 (eth->uopc_saved[14] & ~BIT(0)),
	       eth->base + ZX279133_UOPC_GAP_MODE);

	writel(0x06060606U, eth->base + ZX279133_UOPC_BURST_NUM);
	writel(eth->uopc_saved[3] & ~ZX279133_UOPC_LOW8_MASK,
	       eth->base + ZX279133_UOPC_FIFO_ENABLE1);

	if (is_epon) {
		writel(0x08141414U, eth->base + ZX279133_UOPC_FIFO_DEPTH);
		writel(0x000000ffU, eth->base + ZX279133_UOPC_FIFO_ENABLE0);
		writel((eth->uopc_saved[4] & 0xffff0000U) | 0x0000a954U,
		       eth->base + ZX279133_UOPC_FIFO_SELECT0);
		writel(eth->uopc_saved[5] & ~ZX279133_UOPC_LOW2_MASK,
		       eth->base + ZX279133_UOPC_FIFO_SELECT1);
		writel(0x3c281400U, eth->base + ZX279133_UOPC_FIFO_BASE0);
		writel(0x8c786450U, eth->base + ZX279133_UOPC_FIFO_BASE1);
		writel(0x00000000U, eth->base + ZX279133_UOPC_FIFO_BASE2);
		writel(0x00000000U, eth->base + ZX279133_UOPC_FIFO_BASE3);
		writel(eth->uopc_saved[10] & ~ZX279133_UOPC_LOW8_MASK,
		       eth->base + ZX279133_UOPC_FIFO_BASE4);
	} else {
		writel(0x08090a08U, eth->base + ZX279133_UOPC_FIFO_DEPTH);
		writel(0x0001ffffU, eth->base + ZX279133_UOPC_FIFO_ENABLE0);
		writel(0xaaa95554U, eth->base + ZX279133_UOPC_FIFO_SELECT0);
		writel((eth->uopc_saved[5] & ~ZX279133_UOPC_LOW2_MASK) | 2U,
		       eth->base + ZX279133_UOPC_FIFO_SELECT1);
		writel(0x1c120800U, eth->base + ZX279133_UOPC_FIFO_BASE0);
		writel(0x443a3026U, eth->base + ZX279133_UOPC_FIFO_BASE1);
		writel(0x6a61584eU, eth->base + ZX279133_UOPC_FIFO_BASE2);
		writel(0x8e857c73U, eth->base + ZX279133_UOPC_FIFO_BASE3);
		writel((eth->uopc_saved[10] & ~ZX279133_UOPC_LOW8_MASK) | 0x97U,
		       eth->base + ZX279133_UOPC_FIFO_BASE4);
	}

	writel((eth->uopc_saved[12] & ~ZX279133_UOPC_PRE_GAP_MASK) |
	       pre_gap, eth->base + ZX279133_UOPC_PRE_AFULL_GAP0);
	writel((eth->uopc_saved[13] & ~ZX279133_UOPC_PRE_GAP_MASK) |
	       pre_gap, eth->base + ZX279133_UOPC_PRE_AFULL_GAP1);

	ret = zx279133_uopc_command(eth);
	if (ret)
		return ret;

	writel((eth->uopc_saved[11] & ~ZX279133_UOPC_INFO_GAP_MASK) | 10U,
	       eth->base + ZX279133_UOPC_INFO_AFULL_GAP);
	return 0;
}

static __maybe_unused int zx279133_uopc_prepare(struct zx279133_eth *eth)
{
	unsigned int i;

	(void)i;
	zx279133_save_offs(eth->base, zx279133_uopc_offsets, eth->uopc_saved, ARRAY_SIZE(zx279133_uopc_offsets));
	eth->uopc_prepared = true;

	return zx279133_uopc_apply_wan_mode(
		eth, true &&
		     zx279133_is_pon_hw_port(eth,
					     ZX279133_WAN_PORT_NONE));
}

static __maybe_unused int zx279133_se_frontend_prepare(struct zx279133_eth *eth)
{
	u32 value;
	int ret;

	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_SE_PARSER_RAM_DONE, &value, (ZX279133_SE_PARSER_RAM_MASK), (ZX279133_SE_PARSER_RAM_MASK), false, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "SE parser RAM initialization timed out: %#x\n",
				     value);

	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_SE_SMMU0_RAM_DONE, &value, (ZX279133_SE_SMMU0_RAM_MASK), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "SE SMMU0 RAM initialization timed out: %#x\n",
				     value);

	eth->se_parser_debug_saved = readl(eth->pps_base +
					 ZX279133_SE_PARSER_DEBUG_CFG);
	eth->se_frontend_prepared = true;
	writel((eth->se_parser_debug_saved & ~ZX279133_SE_PARSER_DEBUG_MASK) | 1,
	       eth->pps_base + ZX279133_SE_PARSER_DEBUG_CFG);

	return 0;
}

/*
 * SDT14's 512-bit table IDs are in bulk 0.  Configure one 16 MiB, depth-18
 * external hash table; later bulks remain available for independent hashes.
 */
static __maybe_unused int zx279133_se_hash_prepare(struct zx279133_eth *eth)
{
	u32 base = (u32)(eth->se_hash_base >> 12);
	u32 crc, bulk;
	unsigned int i;

	if (eth->se_hash_size < ZX279133_SE_HASH_REQUIRED_SIZE)
		return -EINVAL;

	for (i = 0; i < ARRAY_SIZE(eth->se_hash_smmu1_saved); i++)
		eth->se_hash_smmu1_saved[i] = readl(eth->pps_base +
						    ZX279133_SE_SMMU1_HASH_BASE +
						    i * sizeof(u32));
	eth->se_hash_alg_crc_saved = readl(eth->pps_base +
						 ZX279133_SE_ALG_HASH_CRC);
	eth->se_hash_alg_bulk_saved = readl(eth->pps_base +
						  ZX279133_SE_ALG_HASH_BULK);
	eth->se_hash_alg_depth_saved[0] = readl(eth->pps_base +
						       ZX279133_SE_ALG_HASH_DEPTH0);
	eth->se_hash_alg_depth_saved[1] = readl(eth->pps_base +
						       ZX279133_SE_ALG_HASH_DEPTH1);

	memset_io(eth->se_hash_mem, 0, ZX279133_SE_HASH_REQUIRED_SIZE);
	/* Publish the empty hash window before enabling hardware lookups. */
	wmb();

	for (i = 0; i < ARRAY_SIZE(eth->se_hash_smmu1_saved); i++)
		writel(i ? 0 : base,
		       eth->pps_base + ZX279133_SE_SMMU1_HASH_BASE +
		       i * sizeof(u32));

	/* CRC32 0x04c11db7, 512-bit buckets, 2^18 entries in bulk 0. */
	crc = eth->se_hash_alg_crc_saved & ~GENMASK(15, 0);
	/* The register descriptor shifts the eight logical bulk bits by one. */
	bulk = (eth->se_hash_alg_bulk_saved & ~GENMASK(8, 1)) | BIT(1);
	writel(crc, eth->pps_base + ZX279133_SE_ALG_HASH_CRC);
	writel(bulk, eth->pps_base + ZX279133_SE_ALG_HASH_BULK);
	writel(18, eth->pps_base + ZX279133_SE_ALG_HASH_DEPTH0);
	writel(0, eth->pps_base + ZX279133_SE_ALG_HASH_DEPTH1);
	eth->se_hash_prepared = true;

	return 0;
}

static __maybe_unused int zx279133_tm_prepare(struct zx279133_eth *eth)
{
	int ret;

	ret = zx279133_np_reset_prepare(eth);
	if (ret)
		goto err_np_reset_restore;
	zx279133_greg_prepare(eth);
	zx279133_dma_prepare(eth);
	zx279133_bmu_prepare(eth);
	ret = zx279133_qmg_prepare(eth);
	if (ret)
		goto err_qmg_restore;
	zx279133_sopc_prepare(eth);
	zx279133_red_prepare(eth);
	ret = zx279133_ssch_prepare(eth);
	if (ret)
		goto err_ssch_restore;
	zx279133_wsch_prepare(eth);
	zx279133_woe_sch_prepare(eth);
	ret = zx279133_usch_prepare(eth);
	if (ret)
		goto err_usch_restore;
	ret = zx279133_uopc_prepare(eth);
	if (ret)
		goto err_uopc_restore;
	ret = zx279133_se_frontend_prepare(eth);
	if (ret)
		goto err_se_frontend_restore;
	ret = zx279133_se_hash_prepare(eth);
	if (ret)
		goto err_se_hash_restore;

	return 0;

err_se_hash_restore:
	zx279133_se_frontend_restore(eth);
err_se_frontend_restore:
	zx279133_uopc_restore(eth);
err_uopc_restore:
err_usch_restore:
	zx279133_usch_restore(eth);
	zx279133_woe_sch_restore(eth);
	zx279133_wsch_restore(eth);
err_ssch_restore:
	zx279133_ssch_restore(eth);
	zx279133_red_restore(eth);
	zx279133_sopc_restore(eth);
err_qmg_restore:
	zx279133_qmg_restore(eth);
	zx279133_bmu_restore(eth);
	zx279133_dma_restore(eth);
	zx279133_greg_restore(eth);
err_np_reset_restore:
	zx279133_np_reset_restore(eth);
	return ret;
}

static __maybe_unused bool lan_up_port_zero_based = true;

static __maybe_unused void zx279133_route_set(struct zx279133_eth *eth, bool enabled)
{
	u32 value;

#if BOARD_USES_PON_SERDES
	(void)enabled;
	value = readl(eth->base + ZX279133_ROUTE_CLK);
	writel(value | ZX279133_ROUTE_CLK_EN,
	       eth->base + ZX279133_ROUTE_CLK);
	regmap_write(eth->pon_route, 0, 0);
	value = readl(eth->base + ZX279133_ROUTE_CTRL);
	writel(value & ~ZX279133_ROUTE_XMAC1,
	       eth->base + ZX279133_ROUTE_CTRL);
	return;
#endif
	if (true) {
		/*
		 * Direct multi-port mode (np_133.ko:ponserdes_to_xmac1_en_set(0) @ 0x1c4):
		 *  - On ZX279133: greg_sdet_share_clk_cfg (0x1900019c BIT(0)) = 0;
		 *    on boards with an active PON port, route PON SerDes to PON MAC:
		 *    pon_glb + 0x80 = 1 and sdet_pon_select (0x19002438 BIT(2)) = 1.
		 *  - On ZX279132: XMAC1 and PON SerDes are physically separate;
		 *    0x1900019c and 0x19002438 BIT(2) are CPU133-only mux bits.
		 */
		if ((BOARD_IS_ZX279132 != 0)) {
			if (false)
				regmap_write(eth->pon_route, 0, 1);
			return;
		}
		value = readl(eth->base + ZX279133_ROUTE_CLK);
		writel(value & ~ZX279133_ROUTE_CLK_EN,
		       eth->base + ZX279133_ROUTE_CLK);
		if (false) {
			regmap_write(eth->pon_route, 0, 1);
			value = readl(eth->base + ZX279133_ROUTE_CTRL);
			writel(value | BIT(2), eth->base + ZX279133_ROUTE_CTRL);
		}
		return;
	}

	value = readl(eth->base + ZX279133_ROUTE_CLK);
	writel(enabled ? value | ZX279133_ROUTE_CLK_EN :
			 value & ~ZX279133_ROUTE_CLK_EN,
	       eth->base + ZX279133_ROUTE_CLK);

	regmap_write(eth->pon_route, 0, enabled ? 0 : 1);

	value = readl(eth->base + ZX279133_ROUTE_CTRL);
	writel(enabled ? value & ~ZX279133_ROUTE_XMAC1 :
			 value | ZX279133_ROUTE_XMAC1,
	       eth->base + ZX279133_ROUTE_CTRL);
}

static __maybe_unused const u32 zx279133_smct_offsets[] = {
	ZX279133_SMCT_SEL_CFG0,
	ZX279133_SMCT_SEL_CFG1,
	ZX279133_SMCT_CTRL,
	ZX279133_SMCT_COS_TH0,
	ZX279133_SMCT_COS_TH0 + 0x4,
	ZX279133_SMCT_COS_TH0 + 0x8,
	ZX279133_SMCT_COS_TH0 + 0xc,
	ZX279133_SMCT_INPORT_TH0,
	ZX279133_SMCT_INPORT_TH0 + 0x4,
	ZX279133_SMCT_INPORT_TH0 + 0x8,
	ZX279133_SMCT_INPORT_TH0 + 0xc,
	ZX279133_SMCT_INPORT_TH0 + 0x10,
	ZX279133_SMCT_INPORT_TH0 + 0x14,
	ZX279133_SMCT_INPORT_TH0 + 0x18,
	ZX279133_SMCT_INPORT_TH0 + 0x1c,
	ZX279133_SMCT_MC_TH,
	ZX279133_SMCT_NP1_TH,
	ZX279133_SMCT_IDM_SSCH_TH,
};

static inline u32 zx279133_smct_scale_th(u32 base_th, u32 delta)
{
	if (delta >= base_th || base_th - delta < 0x100U)
		return 0x100U;
	return (base_th - delta) & ZX279133_SMCT_MC_TH_MASK;
}

/*
 * F7005MV3 np.ko smct_init (0xd3a4..0xd698):
 *  - On 8,192-buffer BMU pools (delta = 0), program exact OEM watermarks
 *    (0x1a00..0x1fff).
 *  - On smaller BMU pools (e.g. 6,144 buffers, delta = 0x800), shift all
 *    14-bit watermarks down by delta (0x1200..0x17ff) so tail-drop always
 *    fires strictly before exhausting the physical BMU pool.
 */
static __maybe_unused void zx279133_smct_prepare(struct zx279133_eth *eth)
{
	u32 normal_count = eth->bmu_normal_count ?: ZX279133_BMU_NORMAL_COUNT;
	u32 delta = (normal_count < ZX279133_BMU_SMCT_REF_COUNT) ?
		    (ZX279133_BMU_SMCT_REF_COUNT - normal_count) : 0;
	u32 sel_cfg0 = zx279133_smct_scale_th(ZX279133_SMCT_SEL_CFG0_VALUE,
					      delta);
	u32 sel_cfg1 = zx279133_smct_scale_th(ZX279133_SMCT_SEL_CFG1_VALUE,
					      delta);
	u32 cos_th = zx279133_smct_scale_th(ZX279133_SMCT_COS_TH_VALUE, delta);
	u32 cos7_th = zx279133_smct_scale_th(ZX279133_SMCT_COS7_TH_VALUE,
					     delta);
	u32 cos_last = zx279133_smct_scale_th(ZX279133_SMCT_COS_LAST_VALUE,
					      delta);
	u32 inport_th = zx279133_smct_scale_th(ZX279133_SMCT_INPORT_TH_VALUE,
					       delta);
	u32 mc_th = zx279133_smct_scale_th(ZX279133_SMCT_MC_TH_VALUE, delta);
	u32 np1_th = zx279133_smct_scale_th(ZX279133_SMCT_NP1_TH_VALUE, delta);
	u32 cos_pairs[4] = {
		cos_th | cos_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		cos_th | cos_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		cos_th | cos_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		cos_last | cos7_th << ZX279133_SMCT_PAIR_HI_SHIFT,
	};
	u32 inport_pairs[8] = {
		inport_th | inport_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		inport_th | inport_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		inport_th | inport_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		inport_th | inport_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		cos7_th | inport_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		inport_th | cos7_th << ZX279133_SMCT_PAIR_HI_SHIFT,
		cos_last | cos_last << ZX279133_SMCT_PAIR_HI_SHIFT,
		cos_last | inport_th << ZX279133_SMCT_PAIR_HI_SHIFT,
	};
	unsigned int i;

	zx279133_save_offs(eth->base, zx279133_smct_offsets, eth->smct_saved, ARRAY_SIZE(zx279133_smct_offsets));

	writel((eth->smct_saved[0] & ~ZX279133_SMCT_MC_TH_MASK) | sel_cfg0,
	       eth->base + ZX279133_SMCT_SEL_CFG0);
	writel((eth->smct_saved[1] & ~ZX279133_SMCT_MC_TH_MASK) | sel_cfg1,
	       eth->base + ZX279133_SMCT_SEL_CFG1);
	writel(ZX279133_SMCT_CTRL_VALUE, eth->base + ZX279133_SMCT_CTRL);
	for (i = 0; i < ARRAY_SIZE(cos_pairs); i++)
		writel((eth->smct_saved[3 + i] &
			ZX279133_SMCT_PAIR_PRESERVE_MASK) | cos_pairs[i],
		       eth->base + ZX279133_SMCT_COS_TH0 + 4 * i);
	for (i = 0; i < ARRAY_SIZE(inport_pairs); i++)
		writel((eth->smct_saved[7 + i] &
			ZX279133_SMCT_PAIR_PRESERVE_MASK) | inport_pairs[i],
		       eth->base + ZX279133_SMCT_INPORT_TH0 + 4 * i);
	writel((eth->smct_saved[15] & ~ZX279133_SMCT_MC_TH_MASK) | mc_th,
	       eth->base + ZX279133_SMCT_MC_TH);
	writel((eth->smct_saved[16] & ~ZX279133_SMCT_MC_TH_MASK) | np1_th,
	       eth->base + ZX279133_SMCT_NP1_TH);
	writel((eth->smct_saved[17] & ZX279133_SMCT_PAIR_PRESERVE_MASK) |
	       np1_th | np1_th << ZX279133_SMCT_PAIR_HI_SHIFT,
	       eth->base + ZX279133_SMCT_IDM_SSCH_TH);
	eth->smct_prepared = true;
}

static noinline __maybe_unused int zx279133_ppu_inst_block(struct zx279133_eth *eth, u32 pc, const u32 *lo, const u32 *hi)
{
	u32 value;
	int ret;
	int i;

	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_PPU_CLUSTER_RDY, &value, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "PPU cluster not ready: %#x\n", value);
	for (i = 0; i < 4; i++) {
		writel(lo[i],
		       eth->pps_base + ZX279133_PPU_CLUSTER_INST_LO + 8 * i);
		writel((readl(eth->pps_base + ZX279133_PPU_CLUSTER_INST_HI +
			      8 * i) & ~ZX279133_PPU_CLUSTER_HI_MASK) | hi[i],
		       eth->pps_base + ZX279133_PPU_CLUSTER_INST_HI + 8 * i);
	}
	writel((readl(eth->pps_base + ZX279133_PPU_CLUSTER_PC) &
		~ZX279133_PPU_CLUSTER_PC_MASK) | pc >> 2,
	       eth->pps_base + ZX279133_PPU_CLUSTER_PC);
	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_PPU_CLUSTER_PC, &value, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "PPU instruction block timeout: %#x\n",
				     value);

	return 0;
}

/*
 * CPU133's factory PPU image assigns every fourth flow to ME0.  The reset
 * value leaves the cluster with no executable ME for the CPU-TX flow, which
 * is reported later as a DMA drop.  This is the runtime table used by
 * ppu_cluster_set_me_val_by_flow_num(), not PPU microcode.
 */
static __maybe_unused void zx279133_ppu_cluster_runtime_prepare(struct zx279133_eth *eth)
{
	unsigned int i;

	/*
	 * PPU_CLUSTER_ME_TABLE (0x90350..0x9038c) and PKT_TYPE_DETAIL
	 * (0x9045c) are ZX279133-only registers absent from ZX279132.
	 */
	if ((BOARD_IS_ZX279132 != 0))
		return;

	for (i = 0; i < ZX279133_PPU_CLUSTER_ME_WORDS; i++)
		eth->ppu_cluster_me_saved[i] =
			readl(eth->pps_base + ZX279133_PPU_CLUSTER_ME_TABLE + 4 * i);
	eth->ppu_cluster_pkt_type_saved =
		readl(eth->pps_base + ZX279133_PPU_CLUSTER_PKT_TYPE_DETAIL);

	for (i = 0; i < ZX279133_PPU_CLUSTER_ME_WORDS; i++)
		writel(0x00000001,
		       eth->pps_base + ZX279133_PPU_CLUSTER_ME_TABLE + 4 * i);
	writel(1, eth->pps_base + ZX279133_PPU_CLUSTER_PKT_TYPE_DETAIL);
	eth->ppu_cluster_runtime_prepared = true;
}

static __maybe_unused const u16 zx279132_ppu_entry_pcs[] = {
	0, 4, 5, 10, 546, 556, 561, 1802, 2056, 3270,
	3878, 3980, 4713, 4948, 5174, 6828, 6848, 7296, 7636, 7876,
};

static __maybe_unused u16 zx279132_ppu_entry_remap(const struct zx279133_eth *eth, u16 pc)
{
	unsigned int i;

	if (!((BOARD_IS_ZX279132 != 0) && eth->ppu_prolog_active))
		return pc;
	for (i = 0; i < ARRAY_SIZE(zx279132_ppu_entry_pcs); i++) {
		if (zx279132_ppu_entry_pcs[i] == pc)
			return ZX279132_PPU_PROLOG_STUB_PC + 4U * i;
	}
	return pc;
}

static __maybe_unused int __zx279133_spa_indirect_write(struct zx279133_eth *eth, u32 mem_id,
					 u32 addr, u32 value)
{
	u32 gate, status;
	int ret;

	if (((BOARD_IS_ZX279132 != 0) && eth->ppu_prolog_active)) {
		if (mem_id < 64 && addr == 0 && (value & BIT(0))) {
			u16 pc = (value >> 1) & 0x3fffU;
			u16 tpc = zx279132_ppu_entry_remap(eth, pc);

			if (tpc != pc)
				value = (value & ~GENMASK(14, 1)) |
					((u32)tpc << 1);
		} else if (mem_id == 64 && (value & BIT(23))) {
			u16 pc = value & 0x3fffU;
			u16 tpc = zx279132_ppu_entry_remap(eth, pc);

			if (tpc != pc)
				value = (value & ~GENMASK(13, 0)) | tpc;
		}
	}

	gate = readl(eth->base + ZX279133_SPA_AUTO_GATE);
	if (gate & ZX279133_SPA_AUTO_GATE_BIT)
		writel(gate & ~ZX279133_SPA_AUTO_GATE_BIT,
		       eth->base + ZX279133_SPA_AUTO_GATE);

	ret = __zwrt_poll_fn(eth->base + ZX279133_SPA_IND_STATUS, &status, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret) {
		dev_err_probe(eth->dev, ret,
			      "SPA indirect access not done: %#x\n", status);
		goto out;
	}
	writel((readl(eth->base + ZX279133_SPA_IND_CMD) &
		~ZX279133_SPA_IND_CMD_MASK) |
	       mem_id << 20 | addr,
	       eth->base + ZX279133_SPA_IND_CMD);
	writel(value, eth->base + ZX279133_SPA_IND_DATA);

out:
	if (gate & ZX279133_SPA_AUTO_GATE_BIT)
		writel(gate, eth->base + ZX279133_SPA_AUTO_GATE);
	return ret;
}

static noinline __maybe_unused int zx279133_spa_indirect_write(struct zx279133_eth *eth, u32 mem_id,
				       u32 addr, u32 value)
{
	int ret;

	mutex_lock(&eth->np_ind_lock);
	ret = __zx279133_spa_indirect_write(eth, mem_id, addr, value);
	mutex_unlock(&eth->np_ind_lock);

	return ret;
}

static __maybe_unused int __zx279133_spa_indirect_read(struct zx279133_eth *eth, u32 mem_id,
					u32 addr, u32 *value)
{
	u32 gate, status;
	int ret;

	gate = readl(eth->base + ZX279133_SPA_AUTO_GATE);
	if (gate & ZX279133_SPA_AUTO_GATE_BIT)
		writel(gate & ~ZX279133_SPA_AUTO_GATE_BIT,
		       eth->base + ZX279133_SPA_AUTO_GATE);

	ret = __zwrt_poll_fn(eth->base + ZX279133_SPA_IND_STATUS, &status, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret) {
		dev_err_probe(eth->dev, ret,
			      "SPA indirect access not done: %#x\n", status);
		goto out;
	}
	writel((readl(eth->base + ZX279133_SPA_IND_CMD) &
		~ZX279133_SPA_IND_CMD_MASK) |
	       ZX279133_SPA_IND_READ | mem_id << 20 | addr,
	       eth->base + ZX279133_SPA_IND_CMD);
	ret = __zwrt_poll_fn(eth->base + ZX279133_SPA_IND_STATUS, &status, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret) {
		dev_err_probe(eth->dev, ret,
			      "SPA indirect read not done: %#x\n", status);
		goto out;
	}
	*value = readl(eth->base + ZX279133_SPA_IND_DATA);

out:
	if (gate & ZX279133_SPA_AUTO_GATE_BIT)
		writel(gate, eth->base + ZX279133_SPA_AUTO_GATE);
	return ret;
}

static noinline __maybe_unused int zx279133_spa_indirect_read(struct zx279133_eth *eth, u32 mem_id,
				      u32 addr, u32 *value)
{
	int ret;

	mutex_lock(&eth->np_ind_lock);
	ret = __zx279133_spa_indirect_read(eth, mem_id, addr, value);
	mutex_unlock(&eth->np_ind_lock);

	return ret;
}

/*
 * SE SMMU0 indirect RAM access, recovered from np.ko se_smmu0_read()/
 * se_smmu0_write(): address, four data words and command live in the PPS
 * block; every transfer first polls the RAM-done status, and the SE i-key
 * auto-gate clock is quiesced around the access when enabled, exactly
 * like the vendor driver does.
 */
static __maybe_unused int zx279133_smmu0_wait(struct zx279133_eth *eth)
{
	u32 status;

	return __zwrt_poll_fn(eth->pps_base + ZX279133_SMMU0_RAM_DONE, &status, (ZX279133_SMMU0_RAM_MASK), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
}

static __maybe_unused int __zx279133_smmu0_read_active(struct zx279133_eth *eth, u32 addr_ind,
				 u32 *data, u32 words, u32 cmd)
{
	u32 reg;
	int ret;
	int i;

	ret = zx279133_smmu0_wait(eth);
	if (ret)
		goto out;

	reg = readl(eth->pps_base + ZX279133_SMMU0_ADDR);
	writel((addr_ind & ZX279133_SMMU0_ADDR_MASK) |
	       (reg & ~ZX279133_SMMU0_ADDR_MASK),
	       eth->pps_base + ZX279133_SMMU0_ADDR);
	reg = readl(eth->pps_base + ZX279133_SMMU0_CMD);
	writel((cmd & ZX279133_SMMU0_CMD_MASK) |
	       (reg & ~ZX279133_SMMU0_CMD_MASK),
	       eth->pps_base + ZX279133_SMMU0_CMD);
	ret = zx279133_smmu0_wait(eth);
	if (ret)
		goto out;
	for (i = 0; i < ZX279133_SMMU0_WORDS; i++)
		data[i] = readl(eth->pps_base + ZX279133_SMMU0_RDATA +
				4 * (ZX279133_SMMU0_WORDS - 1 - i));

out:
	return ret;
}

static __maybe_unused bool zx279133_smmu0_clock_pause(struct zx279133_eth *eth)
{
	bool paused = (readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) &
		       ZX279133_AGCLK_VALUE_MASK) == 1;

	if (paused)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) & ~BIT(0),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);
	return paused;
}

static __maybe_unused void zx279133_smmu0_clock_resume(struct zx279133_eth *eth, bool paused)
{
	if (paused)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) | BIT(0),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);
}

static __maybe_unused int __zx279133_smmu0_read(struct zx279133_eth *eth, u32 addr_ind,
			       u32 *data, u32 words, u32 cmd)
{
	bool paused = zx279133_smmu0_clock_pause(eth);
	int ret;

	ret = __zx279133_smmu0_read_active(eth, addr_ind, data, words, cmd);
	zx279133_smmu0_clock_resume(eth, paused);
	return ret;
}

static noinline __maybe_unused int zx279133_smmu0_read(struct zx279133_eth *eth, u32 addr_ind,
			       u32 *data, u32 words, u32 cmd)
{
	int ret;

	mutex_lock(&eth->np_ind_lock);
	ret = __zx279133_smmu0_read(eth, addr_ind, data, words, cmd);
	mutex_unlock(&eth->np_ind_lock);

	return ret;
}

static __maybe_unused int __zx279133_smmu0_write(struct zx279133_eth *eth, u32 addr_ind,
				  const u32 *data, u32 words, u32 cmd)
{
	u32 agclk = readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) &
		    ZX279133_AGCLK_VALUE_MASK;
	u32 reg;
	int ret;
	int i;

	if (agclk == 1)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) &
		       ~BIT(0), eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	ret = zx279133_smmu0_wait(eth);
	if (ret)
		goto out;

	reg = readl(eth->pps_base + ZX279133_SMMU0_ADDR);
	writel((addr_ind & ZX279133_SMMU0_ADDR_MASK) |
	       (reg & ~ZX279133_SMMU0_ADDR_MASK),
	       eth->pps_base + ZX279133_SMMU0_ADDR);
	for (i = words - 1; i >= 0; i--)
		writel(data[i], eth->pps_base + ZX279133_SMMU0_WDATA + 4 * i);
	reg = readl(eth->pps_base + ZX279133_SMMU0_CMD);
	writel((cmd & ZX279133_SMMU0_CMD_MASK) |
	       (reg & ~ZX279133_SMMU0_CMD_MASK),
	       eth->pps_base + ZX279133_SMMU0_CMD);
	ret = zx279133_smmu0_wait(eth);

out:
	if (agclk == 1)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) | BIT(0),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	return ret;
}

static noinline __maybe_unused int zx279133_smmu0_write(struct zx279133_eth *eth, u32 addr_ind,
				const u32 *data, u32 words, u32 cmd)
{
	int ret;

	mutex_lock(&eth->np_ind_lock);
	ret = __zx279133_smmu0_write(eth, addr_ind, data, words, cmd);
	mutex_unlock(&eth->np_ind_lock);

	return ret;
}

static __maybe_unused void zx279133_spa_onu_mac_write(struct zx279133_eth *eth,
				       unsigned int slot, const u8 *addr)
{
	void __iomem *lo = eth->base + ZX279133_SPA_ONU_MAC_LO +
			   ZX279133_SPA_ONU_STRIDE * slot;

	writel(addr ? get_unaligned_be32(addr + 2) : ZX279133_SPA_MAC_HI_VALUE,
	       eth->base + ZX279133_SPA_ONU_MAC_HI +
	       ZX279133_SPA_ONU_STRIDE * slot);
	writel((readl(lo) & ~ZX279133_SPA_MAC_LO_MASK) |
	       (addr ? get_unaligned_be16(addr) : ZX279133_SPA_MAC_LO_VALUE),
	       lo);
}

static __maybe_unused void zx279133_program_spa_cpu_mac(struct zx279133_eth *eth, const u8 *addr)
{
	u8 cpu_mac[ETH_ALEN];
	unsigned int i, count;

	count = true ? 1 : ZX279133_WANID_CPU_MAC_COUNT;
	ether_addr_copy(cpu_mac, addr);
	for (i = 0; i < count; i++) {
		zx279133_spa_onu_mac_write(eth, i, cpu_mac);
		eth_addr_inc(cpu_mac);
	}
}

static __maybe_unused int __zx279133_program_one_wanid_cpu_mac(struct zx279133_eth *eth,
						unsigned int wanid,
						const u8 *addr)
{
	struct zx279133_wanid_slot *slot = &eth->wanid[wanid];
	u32 data[4];
	int ret;

	/* Flows own the MAC of a lent entry; change what it returns to. */
	if (slot->users) {
		slot->saved[2] = get_unaligned_be32(addr + 2);
		slot->saved[3] = (slot->saved[3] & ~GENMASK(15, 0)) |
				 get_unaligned_be16(addr);
		return 0;
	}
	ret = zx279133_smmu0_read(eth,
				  (zx279133_eram_pre_qmg_block(eth, ZX279133_WANID_BASE_BLOCK) +
				   wanid) << 7,
				  data, 4, ZX279133_SMMU0_CMD_READ);
	if (ret)
		return ret;
	data[2] = get_unaligned_be32(addr + 2);
	data[3] = (data[3] & ~GENMASK(15, 0)) | get_unaligned_be16(addr);
	return zx279133_smmu0_write(eth,
				    (zx279133_eram_pre_qmg_block(eth, ZX279133_WANID_BASE_BLOCK) +
				     wanid) << 7,
				    data, 4, ZX279133_SMMU0_CMD_WRITE);
}

static __maybe_unused int zx279133_program_one_wanid_cpu_mac(struct zx279133_eth *eth,
					      unsigned int wanid,
					      const u8 *addr)
{
	int ret;

	mutex_lock(&eth->wanid_lock);
	ret = __zx279133_program_one_wanid_cpu_mac(eth, wanid, addr);
	mutex_unlock(&eth->wanid_lock);

	return ret;
}

static __maybe_unused int zx279133_program_wanid_cpu_mac(struct zx279133_eth *eth, const u8 *addr)
{
	u8 cpu_mac[ETH_ALEN];
	int i, ret;

	ether_addr_copy(cpu_mac, addr);
	for (i = 0; i < ZX279133_WANID_CPU_MAC_COUNT; i++) {
		ret = zx279133_program_one_wanid_cpu_mac(eth, i, cpu_mac);
		if (ret)
			return ret;
		eth_addr_inc(cpu_mac);
	}

	/* WAN-to-LAN routes select WANID16. */
	return zx279133_program_one_wanid_cpu_mac(eth, 16, addr);
}

static __maybe_unused int zx279133_vlan_runtime_prepare(struct zx279133_eth *eth)
{
	u32 vlan_base = zx279133_eram_pre_qmg_block(eth,
						    ZX279133_VLAN_ERAM_BASE_BLOCK);
	u16 vid;
	int ret;

	/*
	 * On ZX279132, ERAM SDT0 (blocks 4096..8191) is not zeroed by hardware
	 * or U-Boot; clear stale VID 1..4095 rows so br-lan PVID/VLAN admission
	 * does not fail with -EBUSY on stale non-zero ERAM rows.
	 */
	if ((BOARD_IS_ZX279132 != 0)) {
		static const u32 zero_row[ZX279133_SMMU0_WORDS] = { 0, 0, 0, 0 };
		bool paused;

		mutex_lock(&eth->np_ind_lock);
		paused = zx279133_smmu0_clock_pause(eth);
		ret = 0;
		for (vid = 1; vid < 4096; vid++) {
			ret = __zx279133_smmu0_write(eth,
						     (vlan_base + vid) << 7,
						     zero_row,
						     ZX279133_SMMU0_WORDS,
						     ZX279133_SMMU0_CMD_WRITE);
			if (ret)
				break;
		}
		zx279133_smmu0_clock_resume(eth, paused);
		mutex_unlock(&eth->np_ind_lock);
		if (ret)
			return ret;
	}

	/* SDT0 is a 4096-entry, 128-bit VLAN action table. Apply the board-proven
	 * port policy to VID 0 and, on DSA-switched boards, to VIDs 59..62.
	 */
	{
		u32 vlan0_entry[ZX279133_SMMU0_WORDS];

		zx279133_vlan_board_words(eth, vlan0_entry);
		ret = zx279133_smmu0_write(eth,
					  vlan_base << 7,
					  vlan0_entry,
					  ARRAY_SIZE(vlan0_entry),
					  ZX279133_SMMU0_CMD_WRITE);
		if (ret || true)
			return ret;

		for (vid = ZX279133_LAN_TRANSPORT_VID_MIN;
		     vid <= ZX279133_LAN_TRANSPORT_VID_MAX; vid++) {
			ret = zx279133_smmu0_write(eth,
						  (vlan_base << 7) + vid * 128,
						  vlan0_entry,
						  ARRAY_SIZE(vlan0_entry),
						  ZX279133_SMMU0_CMD_WRITE);
			if (ret)
				return ret;
		}
	}

	return 0;
}

static __maybe_unused int zx279133_np_ppu_init_tail(struct zx279133_eth *eth)
{
	/*
	 * Full-application runtime image from global_table_print() and a
	 * byte-exact factory SMMU0 capture. Besides the 1996-byte L2 MTU it
	 * selects switch UNI5/memory 6 as the external WAN input.
	 */
	/*
	 * se_smmu0_write() maps data[0..3] to WDATA0..3.  RDATA is exposed
	 * in reverse order from WDATA.  global_mf_cnt is the low nibble of
	 * data[0].
	 */
	u32 data[4] = { 0x04500600, 0x01f30036, 0, 0x40905400 };
	u32 reg;
	int ret, i;

	{
		u8 *bytes = (u8 *)data;

		if (true) {
			u8 active = ZX279133_WAN_PORT_NONE;
			u8 sdt_wan = (active == ZX279133_WAN_PORT_NONE) ? 0x3fU :
				     (zx279133_is_pon_hw_port(eth, active) ?
				      (READ_ONCE(pon_sdt_wan_port) & 0x3fU) :
				      ((((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) &&
					active == eth->primary_hw_port) ?
				       ZX279133_ZX201_UNI_PORT :
				       (active & 0x3fU)));

			data[0] = (u32)sdt_wan << 8;
			if (((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging))
				data[0] |= (2U << 26) | ((u32)eth->primary_hw_port << 20);
			if (!zx279133_qos_enabled())
				data[3] &= ~BIT(26);
		}
		/*
		 * Keep hardware pure-TCP-ACK up/dn queue override [5:0] at Q0
		 * (mcode_intel.bin PC 346 & PC 923) across ALL boards so flat-Q0
		 * mode never leaks pure ACKs into Q6, and sync SDT1 QoS gates.
		 */
		data[1] &= ~GENMASK(5, 0);
		if (zx279133_qos_enabled()) {
			bytes[14] |= 0x04U;
			bytes[15] |= 0x10U;
		} else {
			bytes[14] &= ~0x04U;
			bytes[15] &= ~0x10U;
		}
	}

	/* ppu_cluster_set_ikey_rsp_fifo_afull_cfg(0): PPS 0x9043c [4:0]. */
	reg = readl(eth->pps_base + 0x9043c);
	writel(reg & ~0x1f, eth->pps_base + 0x9043c);

	/* SE ERAM sdt 1, entry 0, block 16384 (133) / 8192 (132). */
	ret = zx279133_smmu0_write(eth,
				   zx279133_eram_pre_qmg_block(eth, ZX279133_GLOBAL_ERAM_BASE_BLOCK) << 7,
				   data, 4, ZX279133_SMMU0_CMD_WRITE);
	if (ret)
		return ret;

	/*
	 * The vendor cspd runtime WANID image uses a 1996-byte L3 limit.
	 * Keep that vendor-compatible CPU-WAN limit; it is not a 9K datapath
	 * configuration. WANIDs 0 and 1 still carry the two CPU MACs.
	 */
	for (i = 0; i < ZX279133_WANID_COUNT; i++) {
		u32 wblk = zx279133_eram_pre_qmg_block(eth, ZX279133_WANID_BASE_BLOCK) + i;

		ret = zx279133_smmu0_read(eth, wblk << 7, data, 4,
					  ZX279133_SMMU0_CMD_READ);
		if (ret)
			return ret;
		data[0] = (data[0] & ~GENMASK(15, 0)) |
			  ZX279133_WANID_L3_MTU;
		ret = zx279133_smmu0_write(eth, wblk << 7, data, 4,
					   ZX279133_SMMU0_CMD_WRITE);
		if (ret)
			return ret;
	}
	ret = zx279133_program_wanid_cpu_mac(eth, eth->ndev->dev_addr);
	if (ret)
		return ret;

	/* Runtime P2P flow dispatch and packet-type detail used by the ME. */
	zx279133_ppu_cluster_runtime_prepare(eth);

	return 0;
}

static noinline __maybe_unused int zx279133_mf_eram_entry_write(struct zx279133_eth *eth, u32 mem_id,
					const u32 *data)
{
	u32 addr_ind = (mem_id +
			zx279133_eram_pre_qmg_block(eth, ZX279133_MF_ERAM_BASE_BLOCK)) << 7;
	u32 rd[ZX279133_SMMU0_WORDS];
	int ret;

	ret = zx279133_smmu0_write(eth, addr_ind, data,
				   ZX279133_SMMU0_WORDS,
				   ZX279133_SMMU0_CMD_WRITE);
	if (ret)
		return ret;

	/* Preserve the write/readback failure check without production noise. */
	ret = zx279133_smmu0_read(eth, addr_ind, rd, ZX279133_SMMU0_WORDS,
				  ZX279133_SMMU0_CMD_READ);
	if (ret) {
		dev_err(eth->dev, "MF ERAM readback failed: %d\n", ret);
		return ret;
	}
	dev_dbg(eth->dev,
		"MF ERAM mem %u ind 0x%x read %08x %08x %08x %08x\n",
		mem_id, addr_ind, rd[0], rd[1], rd[2], rd[3]);

	return 0;
}

static __maybe_unused int zx279133_mf_eram_attr_set(struct zx279133_eth *eth, u32 mem_id,
				     u32 attr)
{
	u32 data[ZX279133_SMMU0_WORDS];
	u32 addr_ind = (mem_id +
			zx279133_eram_pre_qmg_block(eth, ZX279133_MF_ERAM_BASE_BLOCK)) << 7;
	int ret;

	ret = zx279133_smmu0_read(eth, addr_ind, data, ARRAY_SIZE(data),
				  ZX279133_SMMU0_CMD_READ);
	if (ret)
		return ret;
	data[3] = attr;

	return zx279133_mf_eram_entry_write(eth, mem_id, data);
}

static noinline __maybe_unused int zx279133_mf_port_attr_set(struct zx279133_eth *eth, u32 mem_id,
				     u32 companion, u32 bit)
{
	u32 attr;
	int ret;

	ret = zx279133_spa_indirect_read(eth, mem_id, 19, &attr);
	if (ret)
		return ret;
	attr |= bit;
	ret = zx279133_spa_indirect_write(eth, mem_id, 19, attr);
	if (ret)
		return ret;
	ret = zx279133_spa_indirect_write(eth, companion, 19, attr);
	if (ret)
		return ret;
	return zx279133_mf_eram_attr_set(eth, mem_id, attr);
}

static __maybe_unused int zx279133_mf_port_ppuinit(struct zx279133_eth *eth)
{
	unsigned int mem_id;
	int ret;

	ret = zx279133_mf_port_attr_set(eth, 0, 14, BIT(17) | BIT(18));
	if (ret)
		return ret;

	for (mem_id = 1; mem_id <= 5; mem_id++) {
		ret = zx279133_mf_port_attr_set(eth, mem_id,
						mem_id == 5 ? 10 : mem_id,
						BIT(18));
		if (ret)
			return ret;
	}
	if (true && eth->primary_hw_port == 6) {
		ret = zx279133_mf_port_attr_set(eth, 6, 12, BIT(18));
		if (ret)
			return ret;
	}

	/* CPU-originated IDM frames enter the PPU through logical port 15. */
	ret = zx279133_mf_port_attr_set(eth, 15, 15, BIT(18));
	if (ret)
		return ret;

	return 0;
}

/*
 * WAN port bring-up recovered from np.ko tm_sw_lan_up_pon_set(): when the
 * switch-side WAN port (5, PPU memory id 6) comes up the vendor driver
 * copies the CPU port's SPA start-PC attribute tables (1/3/4 at memory
 * address 0), flags the port as the WAN port in the SPA attribute table
 * and the MF extension table, installs the WAN port's 128-entry PRO table
 * (SE ERAM table 4, 16-bit entries), and enables the LAN-up port in the
 * NPPT globals. The CPU-originated frames then carry port 6.
 */
static __maybe_unused int zx279133_mf_port_startpc_copy(struct zx279133_eth *eth,
					 u32 dst_mem, u32 src_mem)
{
	u32 src, dst;
	int ret;

	ret = zx279133_spa_indirect_read(eth, src_mem, 0, &src);
	if (ret)
		return ret;
	ret = zx279133_spa_indirect_read(eth, dst_mem, 0, &dst);
	if (ret)
		return ret;
	dst = (dst & ~GENMASK(23, 0)) | (src & GENMASK(23, 0));

	return zx279133_spa_indirect_write(eth, dst_mem, 0, dst);
}

static __maybe_unused const u32 zx279133_wan_proto_table[ZX279133_PRO_BLOCKS_PER_PORT]
					     [ZX279133_SMMU0_WORDS] = {
	{ 0x7c3c7c3c, 0x30307c3c, 0x70303030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70307030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70307030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70307030, 0x70307434 },
	{ 0x74347030, 0x70307030, 0x70307030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70303030, 0x30303030 },
	{ 0x30307030, 0x70307030, 0x70307030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x78387838, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70307030, 0x30307030 },
	{ 0x2c2c7030, 0x2c2c6022, 0x70302c2c, 0x6c2c6c2c },
	{ 0x70307030, 0x70307030, 0x70306030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70307030, 0x70307030 },
	{ 0x6c2c6c2c, 0x70307030, 0x70307030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70307030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70307030, 0x70307030 },
	{ 0x70307030, 0x70307030, 0x70307030, 0x70307030 },
};

/*
 * U-Boot Failsafe/Recovery LAN PRO table (SDT 4, 128 x 16-bit protocol actions):
 * Keep hardware L2 switching/flood low bits (0x18 / 0x14 / 0x08 / 0x02) identical
 * to ZWRT while asserting BIT(14) (0x4000 CPU-copy) on all 128 reasons
 * (0x1414->0x5414, 0x1818->0x5818, 0x0808->0x4808) so every BOOTP/DHCP/broadcast
 * classification variant on LAN1..LAN4 always delivers a copy to CPU IDM RX.
 */
static __maybe_unused const u32 zx279133_lan_proto_table[ZX279133_PRO_BLOCKS_PER_PORT]
					     [ZX279133_SMMU0_WORDS] = {
	{ 0x40024002, 0x54144002, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185010 },
	{ 0x50105818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x48085818, 0x48084002, 0x58184808, 0x48084808 },
	{ 0x54145414, 0x58185414, 0x58184014, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x48084808, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
	{ 0x58185818, 0x58185818, 0x58185818, 0x58185818 },
};

static noinline __maybe_unused int zx279133_proto_table_write(struct zx279133_eth *eth, u32 port,
			   const u32 table[][ZX279133_SMMU0_WORDS])
{
	u32 block = zx279133_eram_post_qmg_block(eth, ZX279133_PRO_ERAM_BASE_BLOCK) +
		    port * ZX279133_PRO_BLOCKS_PER_PORT;
	int i;
	int ret;

	for (i = 0; i < ZX279133_PRO_BLOCKS_PER_PORT; i++) {
		ret = zx279133_smmu0_write(eth, (block + i) << 7,
					   table[i],
					   ZX279133_SMMU0_WORDS,
					   ZX279133_SMMU0_CMD_WRITE);
		if (ret)
			return ret;
	}

	return 0;
}

static __maybe_unused int zx279133_spa_pkt_type_runtime(struct zx279133_eth *eth)
{
	static const u16 idx[] = { 0, 1, 128, 129 };
	static const u16 omci_idx[] = { 256, 257, 384, 385 };
	int i;

	for (i = 0; i < ARRAY_SIZE(idx); i++) {
		int ret = zx279133_spa_indirect_write(eth, 0x40, idx[i],
						      0x00f7c000);

		if (ret)
			return ret;
	}

	/*
	 * Ported from SG351 OEM mcode_133.bin (CRC32 0xf2fa4853, v0x10108):
	 *  - PKT_TYPE[0, 1, 128, 129] (BIT(8)=0) handles CPU IDM TX (both
	 *    Ethernet TX and bare upstream OMCI TX via PC 0 -> PC 1916 ->
	 *    PC 1937 -> PC 2008..2020 on mcode_intel.bin).
	 *  - PKT_TYPE[256, 257, 384, 385] (BIT(8)=1) is the downstream PON
	 *    OMCI RX entry (SG351 PC 3974 -> PC 4170..4210 -> CPU IDM RX Q7).
	 * mcode_intel.bin leaves {256, 257, 384, 385} zeroed because SR1010
	 * has no PON; route them to our SG351-ported downstream OMCI RX
	 * trampoline at PC 6828 (0x00f7c000 | 6828 = 0x00f7daac).
	 */
	if (true && false) {
		for (i = 0; i < ARRAY_SIZE(omci_idx); i++) {
			int ret = zx279133_spa_indirect_write(eth, 0x40,
							      omci_idx[i],
							      0x00f7daac);

			if (ret)
				return ret;
		}
	}

	return 0;
}

static __maybe_unused bool zx279133_multi_hw_port_present(const struct zx279133_eth *eth, u8 hw_port)
{
	int p;

	if (!eth || !true)
		return false;
	if (hw_port == eth->primary_hw_port)
		return !!eth->ndev;
	if (hw_port == 0 || (hw_port == 6 && eth->primary_hw_port != 6))
		return false;
	for (p = 0; p < ARRAY_SIZE(eth->phys_ports); p++) {
		if (READ_ONCE(eth->phys_ports[p].ndev) &&
		    eth->phys_ports[p].hw_port == hw_port)
			return true;
	}
	return false;
}

static __maybe_unused bool zx279133_multi_eth_port_link_up(const struct zx279133_eth *eth,
					    u8 hw_port)
{
	int p;

	if (hw_port == eth->primary_hw_port)
		return READ_ONCE(eth->primary_link_up) ||
		       (eth->ndev && netif_carrier_ok(eth->ndev));

	for (p = 0; p < ARRAY_SIZE(eth->phys_ports); p++) {
		if (READ_ONCE(eth->phys_ports[p].ndev) &&
		    eth->phys_ports[p].hw_port == hw_port)
			return eth->phys_ports[p].link_up;
	}
	return false;
}

static __maybe_unused bool zx279133_multi_eth_port_bridged(const struct zx279133_eth *eth,
					    u8 hw_port)
{
	int p;

	if (hw_port == eth->primary_hw_port)
		return eth->ndev && netif_is_bridge_port(eth->ndev);

	for (p = 0; p < ARRAY_SIZE(eth->phys_ports); p++) {
		struct net_device *ndev = READ_ONCE(eth->phys_ports[p].ndev);

		if (ndev && eth->phys_ports[p].hw_port == hw_port)
			return netif_is_bridge_port(ndev);
	}
	return false;
}

static __maybe_unused bool zx279133_multi_pon_port_link_up(const struct zx279133_eth *eth)
{
	struct net_device *pon;
	bool up;

	if (!false)
		return false;

	rcu_read_lock();
	pon = READ_ONCE(eth->pon_ndev);
	if (pon)
		/* Keep PON primary while ADMIN UP (O1..O5) to protect ranging */
		up = netif_running(pon);
	else
		up = true;
	rcu_read_unlock();
	return up;
}

static __maybe_unused u8 zx279133_multi_active_wan_port(const struct zx279133_eth *eth)
{
	static const u8 eth_ports[] = { 6, 5, 4, 3, 2, 1 };
	u8 pon_port = zx279133_pon_hw_port(eth);
	unsigned long wan_mask;
	unsigned int i;

	wan_mask = READ_ONCE(eth->multi_wan_ports);
	if (false) {
		/*
		 * Keep PON as the primary USCH/UOPC WAN port when any pure-L2
		 * PON optical bridge (D-13) is active, when no Ethernet L3 WAN
		 * is configured, or while PON is configured as an L3 WAN and
		 * ADMIN UP (protecting O1..O4 ranging from Ethernet preemption).
		 *
		 * Yield global WAN to Ethernet only when PON is not in wan_mask
		 * or explicitly ADMIN DOWN (Ethernet WAN egress uses SSCH).
		 */
		if (0U > 0 ||
		    !(wan_mask & ~BIT(pon_port)) ||
		    ((wan_mask & BIT(pon_port)) &&
		     zx279133_multi_pon_port_link_up(eth)))
			return pon_port;
	}

	for (i = 0; i < ARRAY_SIZE(eth_ports); i++) {
		u8 p = eth_ports[i];

		if (false && p == pon_port)
			continue;
		if ((wan_mask & BIT(p)) &&
		    zx279133_multi_hw_port_present(eth, p) &&
		    zx279133_multi_eth_port_link_up(eth, p))
			return p;
	}

	if (false && (wan_mask & BIT(pon_port)))
		return pon_port;

	for (i = 0; i < ARRAY_SIZE(eth_ports); i++) {
		u8 p = eth_ports[i];

		if (false && p == pon_port)
			continue;
		if ((wan_mask & BIT(p)) &&
		    zx279133_multi_hw_port_present(eth, p))
			return p;
	}

	return false ? pon_port : ZX279133_WAN_PORT_NONE;
}

static __maybe_unused int zx279133_np_set_global_wan_port(struct zx279133_eth *eth, u8 hw_port)
{
	bool no_wan;
	bool is_pon_wan;
	u8 sdt_wan;
	u8 down_port;
	u32 data[4];
	u32 reg;
	int ret;

	no_wan = (hw_port == ZX279133_WAN_PORT_NONE);
	is_pon_wan = !no_wan && zx279133_is_pon_hw_port(eth, hw_port);
	sdt_wan = no_wan ? 0x3fU :
		  (is_pon_wan ? (READ_ONCE(pon_sdt_wan_port) & 0x3fU) :
		   (hw_port & 0x3fU));
	down_port = no_wan ? 0x3fU :
		    (is_pon_wan ? 0U : (hw_port & 0x3fU));

	/*
	 * Read-modify-write SDT 1 (block 16384), clearing SR1010's external
	 * switch inlink_mode [29:26] + inlink_port [25:20], updating m_wanport0
	 * [13:8], clamping pure-TCP-ACK up/dn queues [5:0] to Q0 (PC 346/923),
	 * and keeping QoS / MAC-policer gates off in flat Q0 mode.
	 */
	ret = zx279133_smmu0_read(eth,
				  zx279133_eram_pre_qmg_block(eth, ZX279133_GLOBAL_ERAM_BASE_BLOCK) << 7,
				  data, 4, ZX279133_SMMU0_CMD_READ);
	if (ret)
		return ret;
	if (((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) && !no_wan && !is_pon_wan &&
	    hw_port == eth->primary_hw_port)
		sdt_wan = ZX279133_ZX201_UNI_PORT;
	data[0] &= ~(GENMASK(29, 20) | GENMASK(13, 8));
	data[0] |= (u32)sdt_wan << 8;
	if (((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging))
		data[0] |= (2U << 26) | ((u32)eth->primary_hw_port << 20);
	data[1] &= ~GENMASK(5, 0);
	{
		u8 *bytes = (u8 *)data;

		if (zx279133_qos_enabled()) {
			bytes[14] |= 0x04U;
			bytes[15] |= 0x10U;
		} else {
			bytes[14] &= ~0x04U;
			bytes[15] &= ~0x10U;
		}
	}

	reg = readl(eth->base + ZX279133_SPA_IPV6_CRC_MODE);
	writel((reg & ~(GENMASK(11, 6) | BIT(27))) | ((u32)down_port << 6),
	       eth->base + ZX279133_SPA_IPV6_CRC_MODE);

	/*
	 * Vendor np_133.ko:zte_api_sw_lan_up_set (0x121fc4) &
	 * nppt_glb_lan_up_port_set (0x57b20, .rodata = {1,1,1,1,1,1,0}):
	 *  - Ethernet UNI ports (SMAC0..3 = hw_port 1..4, XMAC0 = hw_port 5)
	 *    pass w22 = chip_port - 1 (0..4) to nppt_glb_lan_up_port_set(),
	 *    requiring BIT(8) (0x100) + BIT(3) (lan_up_en) in 0x19000010.
	 *  - When PON (hw_port == 6) or no WAN port is active, lan_up_en = 0.
	 */
	reg = readl(eth->base + 0x10);
	reg &= ~(0x107U | BIT(3));
	if (!(BOARD_IS_ZX279132 != 0)) {
		reg &= ~ZX279133_GLB_OAM_MASK;
		reg |= ZX279133_GLB_OAM_SG351_VALUE;
	}
	if (!no_wan && !is_pon_wan &&
	    ((hw_port >= 1 && hw_port <= 5) ||
	     (hw_port == 6 && eth->primary_hw_port == 6))) {
		u8 up_idx = READ_ONCE(lan_up_port_zero_based) ?
			    (hw_port - 1U) : hw_port;

		reg |= 0x100U | (up_idx & 0x7U) | BIT(3);
	}
	writel(reg, eth->base + 0x10);

	ret = zx279133_uopc_apply_wan_mode(eth,
					   is_pon_wan ||
					   0U > 0 ||
					   (false && no_wan));
	if (ret)
		return ret;

	ret = zx279133_smmu0_write(eth,
				   zx279133_eram_pre_qmg_block(eth, ZX279133_GLOBAL_ERAM_BASE_BLOCK) << 7,
				   data, 4, ZX279133_SMMU0_CMD_WRITE);
	if (!ret)
		WRITE_ONCE(eth->active_global_wan_port, hw_port);
	return ret;
}

/*
 * Program per-port WAN vs LAN PPU role on direct SG351 ports matching
 * mcode_intel.bin np.ko:tm_port_wanpara_set() @ 0xe61f8 and
 * mf_port_iswanport_set() @ 0xad254:
 *  - Protocol table: wan_proto_table (WAN) vs lan_proto_table + self rate-limit
 *  - SPA attr 19 & MF ERAM word 3: BIT(17) (iswanport) = 1 (0x148e0000) vs
 *    0 (0x148c0000), mirrored to SPA mem 10 (port 5) and mem 14 (port 0)
 *  - SDT 6 word 3: 0 (WAN) vs ZX279133_PORT_TYPE_LAN (BIT(31), LAN)
 */
static __maybe_unused int zx279133_direct_port_mode_write(struct zx279133_eth *eth,
					   u32 hw_port, bool wan)
{
	u32 table[ZX279133_PRO_BLOCKS_PER_PORT][ZX279133_SMMU0_WORDS];
	bool comp_phys = ((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) && hw_port == eth->primary_hw_port;
	u32 attr19 = wan ? 0x148e0000U : 0x148c0000U;
	u32 attr19_phys = comp_phys ? (attr19 | BIT(13)) : attr19;
	u32 mf_entry[ZX279133_SMMU0_WORDS] = {
		0, 0x0e014400, 0x000001f1, attr19_phys,
	};
	u32 sdt6_entry[ZX279133_SMMU0_WORDS] = {
		0x00000040, 0, 0, wan ? 0U : ZX279133_PORT_TYPE_LAN,
	};
	bool is_eth = (hw_port >= 1 && hw_port <= 5) ||
		      (hw_port == 6 && eth->primary_hw_port == 6);
	int ret;

	memcpy(table, wan ? zx279133_wan_proto_table : zx279133_lan_proto_table,
	       sizeof(table));
	if (is_eth) {
		table[30 / 8][(30 % 8) / 2] |= BIT(1);
		table[33 / 8][(33 % 8) / 2] |= BIT(17);
	}
	ret = zx279133_proto_table_write(eth, hw_port, table);
	if (ret)
		return ret;

	ret = zx279133_spa_indirect_write(eth, hw_port, 19, attr19_phys);
	if (ret)
		return ret;
	if (hw_port == 5 || (hw_port == 6 && eth->primary_hw_port == 6)) {
		/*
		 * XMAC0 (hw_port 5 -> companion SPA mem[10]) and ZX279132 XMAC1
		 * (hw_port 6 -> companion SPA mem[12]) TCP SYN/FIN/RST frames
		 * enter companion SPA mem via SPA_IPV6_CRC_MODE tcp_ctrl_mask=7.
		 * Route companion addr 0 to PC 6848 (0x00c03581: attr4=6, flow=0,
		 * start_pc=6848, vld=1), where PC 6850 stamps primary_hw_port
		 * (5 or 6) before jumping to PC 561!
		 */
		static const struct {
			u8 word;
			u32 val;
		} comp_cfg[] = {
			{ 0, 0x00c03581U },
			{ 1, 0x0000088eU },
			{ 10, 0x01f4000cU },
			{ 13, 0x00008008U },
			{ 17, 0x0e014400U },
			{ 18, 0x000001f1U },
		};
		u32 comp_mem = (hw_port == 5) ?
			       ZX279133_LAN_COMPANION_PORT : 12U;
		unsigned int k;

		ret = zx279133_proto_table_write(eth, comp_mem, table);
		if (ret)
			return ret;
		for (k = 0; k < ARRAY_SIZE(comp_cfg); k++) {
			u32 cval = comp_cfg[k].val;

			if (comp_phys && comp_cfg[k].word == 13)
				cval |= 6U << 6;
			ret = zx279133_spa_indirect_write(eth, comp_mem,
							  comp_cfg[k].word, cval);
			if (ret)
				return ret;
		}
		ret = zx279133_spa_indirect_write(eth, comp_mem, 19, attr19_phys);
		if (ret)
			return ret;
		ret = zx279133_mf_eram_entry_write(eth, comp_mem, mf_entry);
		if (ret)
			return ret;
		ret = zx279133_smmu0_write(eth,
					   (zx279133_eram_post_qmg_block(eth, ZX279133_PORT_TYPE_ERAM_BASE_BLOCK) +
					    comp_mem) << 7,
					   sdt6_entry, ARRAY_SIZE(sdt6_entry),
					   ZX279133_SMMU0_CMD_WRITE);
		if (ret)
			return ret;
	} else if (hw_port == 0) {
		static const struct {
			u8 word;
			u32 val;
		} mem14_cfg[] = {
			{ 0, 0x00c00459U },
			{ 1, 0x0000088eU },
			{ 10, 0x01f4000cU },
			{ 13, 0x00008008U },
			{ 17, 0x0e014400U },
			{ 18, 0x000001f1U },
		};
		unsigned int k;

		ret = zx279133_proto_table_write(eth, 14, table);
		if (ret)
			return ret;
		for (k = 0; k < ARRAY_SIZE(mem14_cfg); k++) {
			ret = zx279133_spa_indirect_write(eth, 14,
							  mem14_cfg[k].word,
							  mem14_cfg[k].val);
			if (ret)
				return ret;
		}
		ret = zx279133_spa_indirect_write(eth, 14, 19, attr19);
		if (ret)
			return ret;
		ret = zx279133_mf_eram_entry_write(eth, 14, mf_entry);
		if (ret)
			return ret;
		ret = zx279133_smmu0_write(eth,
					   (zx279133_eram_post_qmg_block(eth, ZX279133_PORT_TYPE_ERAM_BASE_BLOCK) +
					    14) << 7,
					   sdt6_entry, ARRAY_SIZE(sdt6_entry),
					   ZX279133_SMMU0_CMD_WRITE);
		if (ret)
			return ret;
	}

	ret = zx279133_mf_eram_entry_write(eth, hw_port, mf_entry);
	if (ret)
		return ret;

	ret = zx279133_smmu0_write(eth,
				   (zx279133_eram_post_qmg_block(eth, ZX279133_PORT_TYPE_ERAM_BASE_BLOCK) +
				    hw_port) << 7,
				   sdt6_entry, ARRAY_SIZE(sdt6_entry),
				   ZX279133_SMMU0_CMD_WRITE);
	if (!ret && comp_phys) {
		u32 uni_mf[ZX279133_SMMU0_WORDS] = {
			0, 0x0e014400, 0x000001f1, attr19,
		};

		ret = zx279133_proto_table_write(eth, ZX279133_ZX201_UNI_PORT,
						 table);
		if (!ret)
			ret = zx279133_spa_indirect_write(eth,
				ZX279133_ZX201_UNI_PORT, 19, attr19);
		if (!ret)
			ret = zx279133_mf_eram_entry_write(eth,
				ZX279133_ZX201_UNI_PORT, uni_mf);
		if (!ret)
			ret = zx279133_smmu0_write(eth,
				(zx279133_eram_post_qmg_block(eth, ZX279133_PORT_TYPE_ERAM_BASE_BLOCK) +
				 ZX279133_ZX201_UNI_PORT) << 7,
				sdt6_entry, ARRAY_SIZE(sdt6_entry),
				ZX279133_SMMU0_CMD_WRITE);
	}
	if (!ret && is_eth) {
		if (wan)
			eth->programmed_port_wan_mask |= BIT(hw_port);
		else
			eth->programmed_port_wan_mask &= ~BIT(hw_port);
	}
	return ret;
}

static __maybe_unused int zx279133_multi_sync_port_modes(struct zx279133_eth *eth, u8 active_wan)
{
	unsigned int p;
	int ret;

	if (!true || !eth->hardware_prepared)
		return 0;

	for (p = 1; p <= 6; p++) {
		bool want_wan;
		bool cur_wan;

		if (p == 6 && eth->primary_hw_port != 6)
			continue;
		/*
		 * Program wan_proto_table + SPA attr 19 BIT(17) (iswanport) on
		 * every unbridged Ethernet WAN port, including an Ethernet WAN
		 * coexisting with a D-13 optical L2 bridge (where USCH/UOPC
		 * stays on PON) or a secondary Ethernet WAN in Dual-WAN.
		 */
		want_wan = false &&
			   !zx279133_multi_eth_port_bridged(eth, p);
		cur_wan = !!(eth->programmed_port_wan_mask & BIT(p));

		if (!zx279133_multi_hw_port_present(eth, p))
			continue;
		if (want_wan == cur_wan)
			continue;
		ret = zx279133_direct_port_mode_write(eth, p, want_wan);
		if (ret)
			return ret;
	}
	return 0;
}

static __maybe_unused int zx279133_direct_port_bringup(struct zx279133_eth *eth, u32 hw_port)
{
	u8 active_wan = ZX279133_WAN_PORT_NONE;
	bool is_pon = (hw_port == 0) ||
		      (hw_port == 6 && eth->primary_hw_port != 6);
	bool wan = is_pon ?
		   true : (false &&
			   hw_port == active_wan);
	u32 reg;
	int ret;

	/* Program CPU port memory 0 with start PC 561 (0x463) */
	ret = zx279133_spa_indirect_read(eth, 0, 0, &reg);
	if (ret)
		return ret;
	reg = (reg & ~GENMASK(23, 0)) | 0x463;
	ret = zx279133_spa_indirect_write(eth, 0, 0, reg);
	if (ret)
		return ret;
	ret = zx279133_spa_indirect_write(eth, 0, 10, 0x01f4000c);
	if (ret)
		return ret;

	ret = zx279133_mf_port_startpc_copy(eth, hw_port, 0);
	if (ret)
		return ret;

	ret = zx279133_spa_indirect_write(eth, hw_port, 1, 0x0000088f);
	if (ret)
		return ret;
	ret = zx279133_spa_indirect_write(eth, hw_port, 10, 0x01f4000c);
	if (ret)
		return ret;
	ret = zx279133_spa_indirect_write(eth, hw_port, 13,
		(((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) && hw_port == eth->primary_hw_port) ?
		(0x00008008U | (6U << 6)) : 0x00008008U);
	if (ret)
		return ret;
	ret = zx279133_spa_indirect_write(eth, hw_port, 17, 0x0e014400);
	if (ret)
		return ret;
	ret = zx279133_spa_indirect_write(eth, hw_port, 18, 0x000001f1);
	if (ret)
		return ret;

	ret = zx279133_direct_port_mode_write(eth, hw_port, wan);
	if (ret)
		return ret;

	ret = zx279133_spa_pkt_type_runtime(eth);
	if (!ret && hw_port <= 6)
		eth->brought_up_port_mask |= BIT(hw_port);
	return ret;
}

static __maybe_unused int zx279133_sg351_ports_bringup(struct zx279133_eth *eth)
{
	u8 active_wan;
	u8 p;
	int ret;

	eth->brought_up_port_mask = 0;
	for (p = 0; p <= 6; p++) {
		if (!zx279133_multi_hw_port_present(eth, p))
			continue;
		ret = zx279133_direct_port_bringup(eth, p);
		if (ret)
			return ret;
	}

	active_wan = ZX279133_WAN_PORT_NONE;
	ret = zx279133_multi_sync_port_modes(eth, active_wan);
	if (ret)
		return ret;
	return zx279133_np_set_global_wan_port(eth, active_wan);
}

static __maybe_unused const struct { u8 sdt_no; u8 type; u16 a; u32 b; } zx279133_core_sdt_info[] = {
	{ 0x0,  1, 0x3, 0x1000 },  { 0x1,  1, 0x3, 0x1 },
	{ 0x37, 1, 0x3, 0x1 },     { 0x2,  1, 0x3, 0x20 },
	{ 0x14, 1, 0x3, 0x20 },    { 0x15, 1, 0x3, 0x20 },
	{ 0x19, 1, 0x2, 0x20 },    { 0x40, 1, 0x3, 0x20 },
	{ 0x41, 1, 0x3, 0x20 },    { 0x42, 1, 0x3, 0x20 },
	{ 0x2e, 5, 0x3, 0x100 },   { 0x2f, 5, 0x3, 0x100 },
	{ 0x32, 1, 0x3, 0x40 },    { 0x3,  1, 0x1, 0x4000 },
	{ 0x4,  1, 0x7, 0x2000 },  { 0x8,  1, 0x0, 0x10000 },
	{ 0x16, 1, 0x3, 0x20 },    { 0x18, 1, 0x3, 0x20 },
	{ 0xf,  1, 0x3, 0x20 },    { 0x10, 1, 0x3, 0x20 },
	{ 0x11, 1, 0x3, 0x20 },    { 0x27, 1, 0x6, 0x400 },
	{ 0x6,  1, 0x3, 0x40 },    { 0x28, 1, 0x2, 0x40 },
	{ 0x29, 1, 0x3, 0x20 },    { 0x2a, 1, 0x3, 0x20 },
	{ 0x2c, 1, 0x3, 0x1000 },  { 0x44, 1, 0x3, 0x20 },
	{ 0x45, 1, 0x3, 0x20 },    { 0x46, 1, 0x3, 0x20 },
	{ 0x9,  3, 0x8, 0x64 },    { 0xa,  3, 0xa, 0x94 },
	{ 0xb,  3, 0x22, 0xd4 },   { 0xd,  3, 0x30, 0xd8 },
	{ 0xe,  3, 0x10, 0xed },   { 0x2b, 3, 0x10, 0xb8 },
	{ 0x43, 3, 0x30, 0xd8 },   { 0x2d, 3, 0x2, 0x40 },
	{ 0x1e, 3, 0x6, 0x1000054 }, { 0x33, 3, 0x6, 0x54 },
	{ 0x21, 3, 0x4, 0x44 },    { 0x24, 3, 0x4, 0x40 },
	{ 0xc,  3, 0x8, 0x45 },    { 0x13, 3, 0x4, 0x41 },
	{ 0x1a, 4, 0x1, 0x60000000 }, { 0x1b, 4, 0xc0, 0x40000000 },
	{ 0x1c, 4, 0x40, 0x40000000 }, { 0x1d, 4, ZX279133_FAST_STAT_COUNTERS, 0x40000000 },
	{ 0x38, 4, 0x80, 0x40000000 }, { 0x3b, 4, 0x40, 0x40000000 },
	{ 0x3c, 4, 0x40, 0x40000000 }, { 0x3d, 4, 0x40, 0x40000000 },
	{ 0x3e, 4, 0x800, 0x40000000 }, { 0x3f, 4, 0x800, 0x40000000 },
	{ 0x1f, 4, 0xc, 0x20000000 }, { 0x20, 4, 0x2, 0x40000000 },
	{ 0x22, 4, 0x88, 0x20000000 }, { 0x23, 4, 0x22, 0x40000000 },
	{ 0x25, 4, 0x20, 0x40000000 }, { 0x26, 4, 0x10, 0x20000000 },
	{ 0x12, 4, 0x8, 0x20000000 }, { 0x31, 4, 0x8, 0x20000000 },
	{ 0x64, 1, 0x2, 0x1 },     { 0x65, 1, 0x3, 0x21 },
	{ 0x66, 1, 0x1, 0x40 },    { 0x67, 1, 0x2, 0x4b0 },
	{ 0x68, 1, 0x1, 0x40 },
	{ 0x6e, 3, 0x6, 0x88 },    { 0x6b, 3, 0x4, 0x45 },
	{ 0x6f, 3, 0x4, 0x44 },
	{ 0x69, 4, 0xa0, 0x40000000 },
	{ 0x34, 1, 0x7, 0x8 },
};

static __maybe_unused const u32 zx279133_se_sdt_bit_len[8] = {
	1, 32, 64, 128, 2, 4, 8, 16
};

static __maybe_unused int zx279133_se_sdt_eram_write(struct zx279133_eth *eth, u32 sdt_no,
				      u32 depth, u32 base, u32 mode)
{
	u32 node[2];

	node[0] = depth << 2;
	node[1] = (16 * (base & 0xffff)) |
		  ((0x10 | (mode << 1)) << 24);

	return zx279133_smmu0_write(eth, sdt_no, node, 2, 0xa8000000);
}

static noinline __maybe_unused int zx279133_se_parser_write(struct zx279133_eth *eth, u32 cmd,
				    const u32 *data, u32 words)
{
	u32 agclk = (readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) >> 1) & 1;
	u32 type = (cmd >> 9) & 7;
	u32 status, reg;
	int ret, i;

	if (agclk)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) & ~BIT(1),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	ret = __zwrt_poll_fn(eth->pps_base + 0x40000, &status, (BIT(type)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (!ret) {
		for (i = 0; i < words; i++)
			writel(data[i], eth->pps_base + 0x40040 + 4 * i);
		reg = readl(eth->pps_base + 0x40004);
		writel((cmd & 0xffff) | (reg & ~0xffff),
		       eth->pps_base + 0x40004);
	}

	if (agclk)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) | BIT(1),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	return ret;
}

static __maybe_unused int zx279133_se_parser_sdt_write(struct zx279133_eth *eth,
				 u32 sdt_no, const u32 *node)
{
	return zx279133_se_parser_write(eth, sdt_no | 0x8000, node, 2);
}

static __maybe_unused int zx279133_se_stat_sdt_write(struct zx279133_eth *eth, u32 sdt_no,
				      const u32 *node)
{
	u32 agclk = (readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) >> 2) & 1;
	u32 reg;
	int ret = 0;

	if (agclk)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) & ~BIT(2),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	writel(node[0], eth->pps_base + 0x58808);
	writel(node[1], eth->pps_base + 0x5880c);
	writel((sdt_no & 0xff) | 0x300, eth->pps_base + 0x58804);
	ret = __zwrt_poll_fn(eth->pps_base + 0x58818, &reg, 0xffffffffU, 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));

	if (agclk)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) | BIT(2),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	return ret;
}

static __maybe_unused int zx279133_se_hash_sdt_create(struct zx279133_eth *eth, u32 sdt_no,
				       u32 key_len, u32 tf)
{
	static const u32 key_base_tab[4] = { 4, 1, 2, 4 };
	u32 low = tf & 0xff;
	u32 width = (low >> 6) & 3;
	u32 as_rsp = (low >> 2) & 3;
	u32 multi = (tf >> 4) & 1;
	u32 age = (tf >> 5) & 1;
	u32 node[2], data = 0;
	u32 t, field;
	int ret, i;

	if (multi) {
		t = ffs(~eth->se_multi_idx_map) - 1;
		if (t >= 32)
			return -ENOSPC;
		eth->se_multi_idx_map |= BIT(t);
		t <<= 4;
		field = (t >> 5) & 0xf;
	} else {
		u32 key_base = key_base_tab[width];

		if (!key_len || ((key_base - 1) & key_len))
			return -EINVAL;
		t = ffs(~eth->se_hash_id_map[width]) - 1;
		if (t >= 32)
			return -ENOSPC;
		eth->se_hash_id_map[width] |= BIT(t);
		field = (key_len / key_base) & 0xf;
	}

	if (age && !eth->se_age_done) {
		/*
		 * se_hash_creat_age_sdt: one 1-bit x (0x1000<<7) age table
		 * at age pool block 0 (262144 bits); 32 parser base-address writes,
		 * each with the age base (0).
		 */
		for (i = 0; i < 32; i++) {
			ret = zx279133_se_parser_write(eth, i | 0x8400,
						       &data, 1);
			if (ret)
				return ret;
		}
		eth->se_age_done = true;
	}

	node[0] = ((age << 3) | (multi << 2) | (((tf >> 24) & 1) << 4)) << 8;
	node[1] = 0x30000000 |
		  (((field << 3) | ((t >> 2) & 7)) << 16) |
		  ((width & 3) << 23) | ((tf & 1) << 25) |
		  (((as_rsp << 4) | ((t & 3) << 6)) << 8);

	ret = zx279133_se_parser_write(eth, sdt_no | 0x8000, node, 2);
	if (ret)
		return ret;

	/* hash_multi_index_info_hw_set_default(): zero the HW index info. */
	if (multi)
		return zx279133_se_parser_write(eth, t | 0x8600, &data, 1);

	return 0;
}

static __maybe_unused int zx279133_se_fast_multi_prepare(struct zx279133_eth *eth)
{
	u32 config[] = {
		0xff000000, 0xffffffff, 0xffffffff, 0xffffffff,
		0, 0, 0, 0, 0, 0, 0, 0,
		0x01000344,
	};
	u32 index = 0x8000;
	int ret;

	/* SDT 43 starts at multi-hash index 48.  Config table 0 extracts the
	 * 16-byte IPv4 fast-flow key and selects 256-bit hash table ID 1.
	 */
	/* Linux key bytes 0..1 carry VID, as verified by R16 captures.
	 * Other parser/key layouts remain unchanged; VID0 is the legacy key.
	 */
	if (vlan_offload)
		config[0] |= 0x00000fff;
	ret = zx279133_se_parser_write(eth, 0x8800, config,
				       ARRAY_SIZE(config));
	if (ret)
		return ret;

	return zx279133_se_parser_write(eth, 0x8630, &index, 1);
}

static noinline __maybe_unused int zx279133_se_plcr_write(struct zx279133_eth *eth, u32 addr,
				  u32 value)
{
	u32 agclk = (readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) >> 2) & 1;

	if (agclk)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) & ~BIT(2),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	writel(addr & 0xffffff, eth->pps_base + 0x58004);
	writel(value, eth->pps_base + 0x58008);
	writel(1, eth->pps_base + 0x58000);

	if (agclk)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) | BIT(2),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	return 0;
}

static __maybe_unused int zx279133_se_plcr_read(struct zx279133_eth *eth, u32 addr,
				 u32 *value)
{
	u32 agclk = (readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) >> 2) & 1;

	if (agclk)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) & ~BIT(2),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	writel((addr & 0xffffff) | 0x80000000, eth->pps_base + 0x58004);
	writel(1, eth->pps_base + 0x58000);
	*value = readl(eth->pps_base + 0x5800c);

	if (agclk)
		writel(readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG) | BIT(2),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	return 0;
}

static __maybe_unused int zx279133_se_plcr_init(struct zx279133_eth *eth)
{
	u32 status;
	int ret, i;

	/* 4096-flow policer table, mode 3: base 45056 on ZX279132 vs 40960 on ZX279133. */
	ret = zx279133_se_plcr_write(eth, 0x280017,
				     (BOARD_IS_ZX279132 != 0) ? 45056U : 40960U);
	if (ret)
		return ret;
	ret = zx279133_se_plcr_write(eth, 0x280016, 3);
	if (ret)
		return ret;
	ret = zx279133_se_plcr_write(eth, 0x280018, 62500);
	if (ret)
		return ret;
	ret = zx279133_se_plcr_write(eth, 0x280015, 1);
	if (ret)
		return ret;
	ret = zx279133_se_plcr_write(eth, 0x30000e, 24);
	if (ret)
		return ret;
	ret = zx279133_se_plcr_write(eth, 0x300010, 8000);
	if (ret)
		return ret;
	ret = zx279133_se_plcr_write(eth, 0x28001f, 16000);
	if (ret)
		return ret;
	ret = zx279133_se_plcr_write(eth, 0x280014, 33000);
	if (ret)
		return ret;

	for (i = 0; i < 20; i++) {
		ret = zx279133_se_plcr_read(eth, 0x30000f, &status);
		if (ret)
			return ret;
		if (status & BIT(0))
			return 0;
	}

	return dev_err_probe(eth->dev, -ETIMEDOUT,
			     "SE PLCR init done status %#x\n", status);
}

static __maybe_unused int zx279133_se_sdt_create(struct zx279133_eth *eth)
{
	u32 eram_base = zx279133_smmu0_eram_start(eth);
	u32 stat_base = 9 << 12;
	u32 depth, base, bit_len;
	u32 node[2];
	unsigned int i;
	int ret;

	/* se_age_manage_init: parser age table depth register. */
	writel(2047, eth->pps_base + 0x400c4);

	for (i = 0; i < ARRAY_SIZE(zx279133_core_sdt_info); i++) {
		u32 sdt_no = zx279133_core_sdt_info[i].sdt_no;
		u32 type = zx279133_core_sdt_info[i].type;
		u32 a = zx279133_core_sdt_info[i].a;
		u32 b = zx279133_core_sdt_info[i].b;

		if (sdt_no == 0x34 && !((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging))
			continue;

		switch (type) {
		case 1:
		case 5:
			bit_len = zx279133_se_sdt_bit_len[a & 7];
			depth = (bit_len * b + 127) >> 7;
			base = zx279133_smmu0_eram_alloc(eth, &eram_base, depth);
			ret = zx279133_se_sdt_eram_write(eth, sdt_no, depth,
							 base, a);
			if (ret)
				return dev_err_probe(eth->dev, ret,
					"SE ERAM SDT %#x write failed\n",
					sdt_no);
			if (sdt_no == 0x34) {
				u32 tag_map[ZX279133_SMMU0_WORDS] = {
					0xc0450000U, 0x80398045U,
					0x0000a045U, 0U,
				};

				ret = zx279133_smmu0_write(eth, base << 7,
							   tag_map,
							   ARRAY_SIZE(tag_map),
							   ZX279133_SMMU0_CMD_WRITE);
				if (ret)
					return dev_err_probe(eth->dev, ret,
						"SE SDT 0x34 companion tag map write failed\n");
			}
			if (type == 5) {
				node[0] = depth << 2;
				node[1] = (16 * (base & 0xffff)) |
					  ((0x10 | (a << 1)) << 24);
				ret = zx279133_se_parser_sdt_write(eth, sdt_no,
								   node);
				if (ret)
					return dev_err_probe(eth->dev, ret,
						"SE parser SDT %#x write failed\n",
						sdt_no);
			}
			break;
		case 3:
			ret = zx279133_se_hash_sdt_create(eth, sdt_no, a, b);
			if (ret)
				return dev_err_probe(eth->dev, ret,
					"SE hash SDT %#x create failed\n",
					sdt_no);
			break;
		case 4: {
			u32 st_mode = (b >> 24) >> 5;

			bit_len = zx279133_se_sdt_bit_len[st_mode];
			depth = (bit_len * a + 127) >> 7;
			base = stat_base;
			stat_base += depth;
			node[0] = depth << 12;
			node[1] = (base & 0xfffff) |
				  ((0x40 | (st_mode << 1)) << 24);
			ret = zx279133_se_stat_sdt_write(eth, sdt_no, node);
			if (ret)
				return dev_err_probe(eth->dev, ret,
					"SE stat SDT %#x write failed\n",
					sdt_no);
			break;
		}
		default:
			break;
		}
	}

	ret = zx279133_se_fast_multi_prepare(eth);
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "SE fast multi-hash setup failed\n");

	/*
	 * The factory's runtime SE table contents captured live: sdt 6 (the
	 * 64-entry port table) and sdt 0x10 entry 4. The patterns below are
	 * the app's P2P-mode values; the microcode reads these directly.
	 */
	{
		static const struct {
			u32 blk, w0, w1, w2, w3;
		} tabs[] = {
			{ 22898 + 4, 0x54145414, 0x58185414, 0x581a4014, 0x581a581a },
			{ 23026 + 1, 0xffff0140, 0x7801ffff, 0, 0 },
			{ 23026 + 2, 0xffff0140, 0x7801ffff, 0, 0 },
			{ 23026 + 3, 0xffff0140, 0x7801ffff, 0, 0 },
			{ 23026 + 4, 0xffff0140, 0x7801ffff, 0, 0 },
			{ 23026 + 5, 0xffff0140, 0x7801ffff, 0, 0 },
			{ 23026 + 6, 0x00000040, 0, 0, 0 },
			{ 23026 + 7, 0xffff0140, 0x7801ffff, 0, 0 },
			{ 23026 + 8, 0, 0, 0, 0x80000000 },
		};
		u32 pt_base = zx279133_eram_post_qmg_block(
			eth, ZX279133_PORT_TYPE_ERAM_BASE_BLOCK);
		u32 idx;

		for (idx = 0; idx < ARRAY_SIZE(tabs); idx++) {
			u32 node[4] = { tabs[idx].w0, tabs[idx].w1,
					tabs[idx].w2, tabs[idx].w3 };
			u32 blk = zx279133_eram_post_qmg_block(eth,
							       tabs[idx].blk);

			ret = zx279133_smmu0_write(eth, blk << 7,
						   node, 4,
						   ZX279133_SMMU0_CMD_WRITE);
			if (ret)
				return ret;
		}
		for (idx = 0; idx < 16; idx++) {
			u32 node[4] = { 0x10000 << idx, 0, 0, 0 };

			ret = zx279133_smmu0_write(eth,
						   (pt_base + 16 + idx) << 7,
						   node, 4,
						   ZX279133_SMMU0_CMD_WRITE);
			if (ret)
				return ret;
		}
		for (idx = 0; idx < 16; idx++) {
			u32 node[4] = { 0, 1 << idx, 0, 0 };

			ret = zx279133_smmu0_write(eth,
						   (pt_base + 32 + idx) << 7,
						   node, 4,
						   ZX279133_SMMU0_CMD_WRITE);
			if (ret)
				return ret;
		}
		if (!true) {
			for (idx = 0; idx < 4; idx++) {
				u32 node[4] = { 0, 0, 0, 0x82000000 };

				ret = zx279133_smmu0_write(eth,
							   (pt_base + 59 + idx) << 7,
							   node, 4,
							   ZX279133_SMMU0_CMD_WRITE);
				if (ret)
					return ret;
			}
		}
	}

	return 0;
}

static __maybe_unused void zx279133_se_stat_runtime_prepare(struct zx279133_eth *eth)
{
	u32 agclk = readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG);
	u32 value;

	/* stat_init()'s isCpuType_133() path enables every stat RAM client. */
	if (agclk & BIT(2))
		writel(agclk & ~BIT(2),
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	value = readl(eth->pps_base + ZX279133_SE_STAT_RUNTIME_CFG);
	writel(value | ZX279133_SE_STAT_RUNTIME_MASK,
	       eth->pps_base + ZX279133_SE_STAT_RUNTIME_CFG);

	if (agclk & BIT(2))
		writel(agclk, eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	if (!(BOARD_IS_ZX279132 != 0)) {
		value = readl(eth->pps_base + ZX279133_SE_PARSER_G988_CFG);
		writel(value | BIT(1),
		       eth->pps_base + ZX279133_SE_PARSER_G988_CFG);
	}
}

static __maybe_unused int zx279133_ppu_dup_entry(struct zx279133_eth *eth, u32 index,
				  u32 value)
{
	u32 agclk;
	u32 status;
	int ret;

	if (((BOARD_IS_ZX279132 != 0) && eth->ppu_prolog_active) && (value & BIT(23))) {
		u16 pc = (value >> 6) & 0xffffU;
		u16 tpc = zx279132_ppu_entry_remap(eth, pc);
		if (tpc != pc)
			value = (value & ~GENMASK(21, 6)) | ((u32)tpc << 6);
	}

	agclk = readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG);
	if (agclk & ZX279133_PPU_REORDER_AGCLK)
		writel(agclk & ~ZX279133_PPU_REORDER_AGCLK,
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_PPU_BLOCK_RDY, &status, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret) {
		dev_err_probe(eth->dev, ret,
			      "PPU block not ready: %#x\n", status);
		goto out_gate;
	}
	writel((readl(eth->pps_base + ZX279133_PPU_BLOCK_DATA) &
		~ZX279133_PPU_BLOCK_DATA_MASK) | value,
		eth->pps_base + ZX279133_PPU_BLOCK_DATA);
	writel((readl(eth->pps_base + ZX279133_PPU_BLOCK_INDEX) &
		~ZX279133_PPU_BLOCK_INDEX_MASK) | index,
		eth->pps_base + ZX279133_PPU_BLOCK_INDEX);

out_gate:
	if (agclk & ZX279133_PPU_REORDER_AGCLK)
		writel(agclk, eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	return ret;
}

static noinline __maybe_unused int zx279133_ppu_hash_write(struct zx279133_eth *eth, u32 pc,
				   const u64 *inst)
{
	u32 lo[4], hi[4], value;
	int i, ret;

	for (i = 0; i < 4; i++) {
		lo[i] = lower_32_bits(inst[i]);
		hi[i] = upper_32_bits(inst[i]);
	}
	ret = zx279133_ppu_inst_block(eth, pc, lo, hi);
	if (ret)
		return ret;
	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_PPU_CLUSTER_RDY, &value, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return ret;
	/* Read command and result window calibrated against all loaded words. */
	writel((readl(eth->pps_base + ZX279133_PPU_CLUSTER_PC) &
		~ZX279133_PPU_CLUSTER_PC_MASK) | BIT(12) | pc >> 2,
	       eth->pps_base + ZX279133_PPU_CLUSTER_PC);
	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_PPU_CLUSTER_PC, &value, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return ret;
	for (i = 0; i < 4; i++) {
		u64 actual = (u64)(readl(eth->pps_base + 0x90d5c + i * 8) &
				  ZX279133_PPU_CLUSTER_HI_MASK) << 32 |
			     readl(eth->pps_base + 0x90d58 + i * 8);

		if (actual != inst[i])
			return -EIO;
	}
	return 0;
}

/* A bounded version of the calibrated author tracer. No arbitrary PC,
 * instruction, MMIO address, persistent breakpoint or background worker ABI.
 */
static __maybe_unused int zx279133_ppu_instruction_read(struct zx279133_eth *eth, u16 pc,
				       u64 block[4])
{
	u32 value;
	unsigned int i;
	int ret;

	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_PPU_CLUSTER_RDY, &value, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return ret;
	writel((readl(eth->pps_base + ZX279133_PPU_CLUSTER_PC) &
		~ZX279133_PPU_CLUSTER_PC_MASK) | BIT(12) | pc >> 2,
	       eth->pps_base + ZX279133_PPU_CLUSTER_PC);
	ret = __zwrt_poll_fn(eth->pps_base + ZX279133_PPU_CLUSTER_PC, &value, (BIT(0)), 0U, true, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return ret;
	for (i = 0; i < 4; i++)
		block[i] = (u64)(readl(eth->pps_base + 0x90d5c + i * 8) &
				ZX279133_PPU_CLUSTER_HI_MASK) << 32 |
			   readl(eth->pps_base + 0x90d58 + i * 8);
	return 0;
}

static __maybe_unused int zx279133_ppu_sg351_pppoe_prepare(struct zx279133_eth *eth,
					    const struct firmware *fw)
{
	static const u64 sg351_omci_rx_tramp[12] = {
		0x0701400018280523ULL, /* 6828: LD_META SPR[5]  <- meta[0x1828] */
		0x0707800018100523ULL, /* 6829: LD_META SPR[30] <- meta[0x1810] */
		0x0704000018580523ULL, /* 6830: LD_META SPR[16] <- meta[0x1858] */
		0x010144001e000525ULL, /* 6831: MOVI SPR[5][2+:6]  <- 0x0f (CPU) */
		0x01078e0334000528ULL, /* 6832: MOVI SPR[30][7+:9] <- 0x19a (Q7) */
		0x0000000000000000ULL, /* 6833: NOP (pipeline hazard guard) */
		0x040000280000029bULL, /* 6834: ST_META meta[0x1828] <- SPR[5] */
		0x040000f00000011bULL, /* 6835: ST_META meta[0x1810] <- SPR[30] */
		0x0400008000000799ULL, /* 6836: ST_META meta[0x1878] <- SPR[16] */
		0x0018000000000000ULL, /* 6837: COMMIT_EOP */
		0x0000000000000000ULL, /* 6838: pad */
		0x0000000000000000ULL, /* 6839: pad */
	};
	static const u64 sg351_pppoe_tramp[8] = {
		0x001080000000001fULL, /* 6856: SPR[2] = 0 (IPv4 / 4in6 default) */
		0x0290d70780016041ULL, /* 6857: if WANID.tun_4in6 == 2 (decap->v4) -> 6859 */
		0x0100800004002867ULL, /* 6858: if SPR[10][3] == 0 (single-pass IPv6) SPR[2]=2 */
		0x0290230680014041ULL, /* 6859: if WANID.pppoe == 2 (POP)  -> PC 1098 */
		0x0290230680036021ULL, /* 6860: if WANID.pppoe == 1 (PUSH) -> PC 1115 */
		0x01080d6701940520ULL, /* 6861: else -> PC 808 */
		0x0000000000000000ULL, /* 6862: pad */
		0x0000000000000000ULL, /* 6863: pad */
	};
	static const u64 sg351_v4_up_prep_tramp[4] = {
		0x0503c13000000525ULL, /* SPR[15][5:0] = fast[20][5:0] */
		0x050401300000052fULL, /* SPR[16][15:0] = fast[20..21] (gemport) */
		0x0103c00000004d25ULL, /* Active-Low (== OEM PC 159): fast[29] BIT(1)==0 -> SPR[15]=0 */
		0x01080d4c014e8520ULL, /* -> PC 669 */
	};
	static const u64 sg351_v6_up_prep_tramp[4] = {
		0x0503c0d800000525ULL, /* SPR[15][5:0] = SPR[27][5:0] */
		0x050400d80000052fULL, /* SPR[16][15:0] = SPR[27][15:0] (gemport) */
		0x0103c00000002525ULL, /* Active-Low: SPR[9] BIT(9)==0 -> SPR[15]=0 */
		0x01080d4e06d10520ULL, /* -> PC 3490 */
	};
	static const u64 sg351_up_egress_tramp[4] = {
		0x02900a7800054007ULL, /* if SPR[15] == 0 -> PC 362 (TM USCH/UOPC) */
		0x010801a608e05820ULL, /* else original PC 843 -> PC 4544 / PC 844 */
		0x0000000000000000ULL,
		0x0000000000000000ULL,
	};
	static const u64 sg351_pppoe_pop_proto_tramp[4] = {
		0x0290221000020007ULL, /* 6816: if SPR[2].0 == 0 -> PC 1104 (0x0800) */
		0x0100c10dba00052fULL, /* 6817: IPv6: SPR[3][15:0] = 0x86dd */
		0x01080d5182280520ULL, /* 6818: -> PC 1104 (NOP before ST_PKT) */
		0x0000000000000000ULL, /* 6819: pad */
	};
	static const u64 sg351_pppoe_proto_tramp[4] = {
		0x0290d5078004c021ULL, /* 6820: if WANID.tun_4in6 == 1 -> PC 6822 */
		0x0290221000068007ULL, /* 6821: if SPR[2].0 == 0 -> PC 1140 (0x0021) */
		0x0107c000ae00052fULL, /* 6822: IPv6 / 4in6: SPR[31][15:0] = 0x0057 */
		0x01080d54023a0520ULL, /* 6823: -> PC 1140 */
	};
	static const u64 sg351_pppoe_ret_tramp[4] = {
		0x0290181000050007ULL, /* 6824: if SPR[2] == 0 -> PC 808 (IPv4 / 4in6) */
		0x0290181000050047ULL, /* 6825: if SPR[2] == 2 -> PC 808 (single-pass IPv6) */
		0x050180a400000527ULL, /* 6826: Pass-2 IPv6: displaced PC 3579 (SPR[6]=SPR[20].2) */
		0x01080d5606fe0520ULL, /* 6827: -> PC 3580 */
	};
	static const u64 sg351_v6_pppoe_tramp[8] = {
		0x0100800002000527ULL, /* 6840: SPR[2].0 = 1 (IPv6 caller at PC 3579) */
		0x0290230680014041ULL, /* 6841: if WANID.pppoe == 2 (POP)  -> PC 1098 */
		0x0290230680036021ULL, /* 6842: if WANID.pppoe == 1 (PUSH) -> PC 1115 */
		0x050180a400000527ULL, /* 6843: displaced PC 3579: SPR[6] = SPR[20].2 */
		0x01080d5e86fe0520ULL, /* 6844: -> PC 3580 */
		0x0000000000000000ULL, /* 6845: pad */
		0x0000000000000000ULL, /* 6846: pad */
		0x0000000000000000ULL, /* 6847: pad */
	};
	u64 sg351_xmac0_ctrl_tramp[8] = {
		0x0700c00018580523ULL, /* 6848: LD_META SPR[3] <- meta[0x1858] (PC 5) */
		0x0000000000000000ULL, /* 6849: NOP (PC 6) */
		0x0100f40000000525ULL | ((u64)(eth->primary_hw_port & 0x3fU) << 25),
				       /* 6850: MOVI SPR[3][31:26] <- primary_hw_port (5 or 6) */
		0x0000000000000000ULL, /* 6851: NOP (PC 8) */
		0x040000180000059bULL, /* 6852: ST_META meta[0x1858] <- SPR[3] (PC 9) */
		0x01080d6301188520ULL, /* 6853: JMP -> PC 561 (direct UNI entry) */
		0x0000000000000000ULL, /* 6854: pad */
		0x0000000000000000ULL, /* 6855: pad */
	};
	/*
	 * D-14 @ PC 7024..7031 (hook PC 606 no_pc: 607 -> 7024):
	 * Multi-port LAN ingress SMAC upload PLCR (CALL 2450, buckets 0x414+slot).
	 * On PC 561, SPR[12][17]==iswanport skips PC 598..606 on WAN ports; LAN
	 * frames already verified SDT 9 SMAC HIT + port match at PC 598..606 with
	 * RES[4..7] live. Restores SPR[8][0]=0 at PC 7028 before PC 609 (CALL 1873
	 * -> PC 1882) and keeps PC 607 & PC 6896..7023 free for D-13 v2 L2BR.
	 * Zero 0x533/0x30..0x33 -> native on both ZX279133 and ZX279132 (G7615).
	 */
	static const u64 sg351_mac_up_plcr_tramp[8] = {
		0x01080db8812fdf40ULL, /* 7024: if !mac_global (SPR[23][26]==0) -> PC 607 */
		0x0502012fc0000520ULL, /* 7025: SPR[8][0] <- RES[5][31] (upload_limit BIT(5)) */
		0x0000000000000000ULL, /* 7026: NOP (1-cycle RAW guard; OEM PC 83) */
		0x0110000004c91800ULL, /* 7027: CALL 2450 if SPR[8][0]==1 (SMAC PLCR) */
		0x0102000000000520ULL, /* 7028: MOVI SPR[8][0] <- 0 (clean for PC 609->1882) */
		0x01080dbb012f8520ULL, /* 7029: JMP -> PC 607 (preserves RES[4..7]) */
		0x0000000000000000ULL, /* 7030: pad */
		0x0000000000000000ULL, /* 7031: pad */
	};
	u64 block[4];
	unsigned int i;
	int ret;

	static const struct { u16 pc; u64 exp; } exp_tbl[14] = {
		{    5, 0x0700c00018580523ULL }, {    7, 0x0100f4000a000525ULL },
		{    9, 0x040000180000059bULL }, {  606, 0x0108012f88114bc0ULL },
		{  607, 0x0290128c00144127ULL }, {  668, 0x0503c13000000525ULL },
		{  807, 0x0290230680014041ULL }, {  843, 0x010801a608e05820ULL },
		{ 1103, 0x0100c10dba00286fULL }, { 1114, 0x0108022d81940520ULL },
		{ 1138, 0x0107c000ae00286fULL }, { 1144, 0x0108023c80918520ULL },
		{ 3489, 0x0503c0d800000525ULL }, { 3579, 0x050180a400000527ULL },
	};
	static const struct { u16 pc; u16 slot; u64 insn; } patch_tbl[10] = {
		{  604, 2, 0x01080db8023ccbc0ULL }, {  804, 3, 0x010801940d640520ULL },
		{ 1100, 3, 0x010802280d500520ULL }, { 1112, 2, 0x0108022d8d540520ULL },
		{ 1136, 2, 0x010802398d520520ULL }, { 1144, 0, 0x0108023c8d540520ULL },
		{  668, 0, 0x0108014e8d4a0520ULL }, { 3488, 1, 0x010806d10d4c0520ULL },
		{ 3576, 3, 0x010806fe0d5c0520ULL }, {  840, 3, 0x010801a60d4e0520ULL },
	};
	const struct { u16 pc; const u64 *prog; } tramp_tbl[15] = {
		{ 6804, sg351_v4_up_prep_tramp }, { 6808, sg351_v6_up_prep_tramp },
		{ 6812, sg351_up_egress_tramp }, { 6816, sg351_pppoe_pop_proto_tramp },
		{ 6820, sg351_pppoe_proto_tramp }, { 6824, sg351_pppoe_ret_tramp },
		{ 6828, &sg351_omci_rx_tramp[0] }, { 6832, &sg351_omci_rx_tramp[4] },
		{ 6836, &sg351_omci_rx_tramp[8] }, { 6840, &sg351_v6_pppoe_tramp[0] },
		{ 6844, &sg351_v6_pppoe_tramp[4] }, { 6848, &sg351_xmac0_ctrl_tramp[0] },
		{ 6852, &sg351_xmac0_ctrl_tramp[4] }, { 6856, &sg351_pppoe_tramp[0] },
		{ 6860, &sg351_pppoe_tramp[4] },
	};
	unsigned int k;
	for (k = 0; k < ARRAY_SIZE(exp_tbl); k++)
		if (get_unaligned_be64(fw->data + 16 + (u32)exp_tbl[k].pc * 8) != exp_tbl[k].exp)
			return -ESTALE;
	for (k = 0; k < ARRAY_SIZE(tramp_tbl); k++) {
		if (!eth->has_pon_port && tramp_tbl[k].pc >= 6828 && tramp_tbl[k].pc <= 6836)
			continue;
		ret = zx279133_ppu_hash_write(eth, tramp_tbl[k].pc, tramp_tbl[k].prog);
		if (ret)
			return ret;
	}
	ret = zx279133_ppu_hash_write(eth, 7024, &sg351_mac_up_plcr_tramp[0]);
	if (ret)
		return ret;
	ret = zx279133_ppu_hash_write(eth, 7028, &sg351_mac_up_plcr_tramp[4]);
	if (ret)
		return ret;
	for (k = 0; k < ARRAY_SIZE(patch_tbl); k++) {
		for (i = 0; i < 4; i++)
			block[i] = get_unaligned_be64(fw->data + 16 + ((u32)patch_tbl[k].pc + i) * 8);
		block[patch_tbl[k].slot] = patch_tbl[k].insn;
		ret = zx279133_ppu_hash_write(eth, patch_tbl[k].pc, block);
		if (ret)
			return ret;
	}
	return 0;
}

static __maybe_unused const u64 zx279133_sqm_ext_prog[8] = {
	0x050640e680008524ULL, /* 10800: D-07: copy SPR[25][4:0] <- SPR[28][30:26], clr=1 */
	0x029048e7c0040000ULL, /* 10801: D-07: cbr SPR[28][31]==0 -> PC 2336 (<8192) */
	0x05064aee80000525ULL, /* 10802: D-07: copy SPR[25][10:5] <- SPR[29][31:26], clr=0 */
	0x0000000000000000ULL, /* 10803: D-07: NOP (RAW guard) */
	0x050656e7c0000520ULL, /* 10804: D-07: copy SPR[25][11] <- SPR[28][31] (=1), clr=0 */
	0x0108151b04908520ULL, /* 10805: D-07: branch -> PC 2337 */
	0x0000000000000000ULL, /* 10806: D-07: pad */
	0x0000000000000000ULL, /* 10807: D-07: pad */
};

static __maybe_unused int zx279133_ppu_sqm_ext_prepare(struct zx279133_eth *eth,
					const struct firmware *fw)
{
	unsigned int i;
	int ret;

	eth->ppu_sqm_ext_loaded = false;
	WRITE_ONCE(eth->ppu_sqm_ext_active, false);
	if (fw->size != 103456 ||
	    get_unaligned_be64(fw->data + 16 + 2334 * 8) !=
		    ZX279133_PPU_PC2334_ORIG)
		return 0;

	for (i = 0; i < ARRAY_SIZE(zx279133_sqm_ext_prog); i += 4) {
		ret = zx279133_ppu_hash_write(eth, ZX279133_PPU_SQM_D07_PC + i,
					      &zx279133_sqm_ext_prog[i]);
		if (ret)
			return ret;
	}
	eth->ppu_sqm_ext_loaded = true;
	return 0;
}

static __maybe_unused int zx279133_ppu_sqm_write_checked(struct zx279133_eth *eth, u32 pc_base,
					  const u64 blk[4], unsigned int slot,
					  u64 expected)
{
	u64 verify[4];
	int ret;

	ret = zx279133_ppu_hash_write(eth, pc_base, blk);
	if (ret)
		return ret;
	ret = zx279133_ppu_instruction_read(eth, pc_base, verify);
	if (ret)
		return ret;
	return verify[slot] == expected ? 0 : -EIO;
}

/*
 * ZX279132 PPU runtime binary translator for unified mcode_intel.bin:
 *  - ZX279132 silicon lacks ZX279133's fused direct-SMMU0 opcode
 *    0x0018_06xx_YYYY_0533 (57 sites) and second response bank 0x30..0x33
 *    (0 occurrences in OEM G7615 mcode_mtk.bin).
 *  - 54 of 57 sites have a literal NOP at PC-1 and zero branch targets hitting
 *    PC, so they expand in-place to ZX279132-native 2-instruction lookup:
 *      PC-1: 0x0540_0000_0000_0523 | (src << 35)  (KEY[0..3] <- SPR[src])
 *      PC:   0x0018_0000_0000_0002 | (sdt << 30) | (b29 << 29) | (off << 22)
 *  - The remaining 3 sites (PC 2039, 3719, 3770) branch to 4-slot trampolines
 *    in the standard adaptation zone PC 6864..6895 (< 8192).
 *  - All b3=1 (0x533) / BIT(25)=1 (0x0002) lookups and their 0x30..0x33
 *    consumers (0x06, 0x0400, 0x050, 0x028/0x029) remap to native 0x20..0x23.
 */
static __maybe_unused int zx279132_ppu_translate_mcode(struct zx279133_eth *eth,
					u64 *img, u32 first)
{
	u32 pc, inplace = 0, tramps = 0, bank_remap = 0;
	int ret;

	for (pc = 0; pc < first; pc++) {
		u64 w = img[pc];

		if ((w >> 48) == 0x0018 && (w & 0xfffULL) == 0x533ULL) {
			u64 src = (w >> 35) & 0x1fULL;
			u64 mid = (w >> 16) & 0xffffULL;
			u64 sdt = (mid >> 5) & 0x7fULL;
			u64 b29 = (mid >> 4) & 1ULL;
			u64 off = mid & 7ULL;
			u64 key_load = 0x0540000000000523ULL | (src << 35);
			u64 se_dir = 0x0018000000000002ULL |
				     (sdt << 30) | (b29 << 29) | (off << 22);

			if (pc > 0 && img[pc - 1] == 0) {
				img[pc - 1] = key_load;
				img[pc] = se_dir;
				inplace++;
			} else {
				u32 tpc;
				u64 blk[4];

				if (tramps >= ZX279132_PPU_SE_TRAMP_MAX)
					return dev_err_probe(eth->dev, -ENOSPC,
							     "ZX279132 PPU SE trampoline pool exhausted at PC %u\n",
							     pc);
				tpc = ZX279132_PPU_SE_TRAMP_PC + 4 * tramps;
				blk[0] = key_load;
				blk[1] = se_dir;
				blk[2] = 0x0108000000000520ULL |
					 ((u64)(tpc + 3) << 31) |
					 ((u64)(pc + 1) << 15);
				blk[3] = 0;
				ret = zx279133_ppu_hash_write(eth, tpc, blk);
				if (ret)
					return ret;
				img[pc] = 0x0108000000000520ULL |
					  ((u64)(pc + 1) << 31) |
					  ((u64)tpc << 15);
				tramps++;
			}
		} else if ((w >> 48) == 0x0018 && (w & 0xfffULL) == 0x002ULL &&
			   (w & BIT_ULL(25))) {
			img[pc] = w & ~BIT_ULL(25);
			bank_remap++;
		} else if ((w >> 56) == 0x06 &&
			   ((w >> 24) & 0xffULL) >= 0x30 &&
			   ((w >> 24) & 0xffULL) <= 0x33) {
			img[pc] = w - (0x10ULL << 24);
			bank_remap++;
		} else if ((w >> 48) == 0x0400 &&
			   ((w >> 32) & 0xfffULL) >= 0x180 &&
			   ((w >> 32) & 0xfffULL) <= 0x19f) {
			img[pc] = w - (0x80ULL << 32);
			bank_remap++;
		} else if ((w >> 52) == 0x050 &&
			   ((w >> 35) & 0x3fULL) >= 0x30 &&
			   ((w >> 35) & 0x3fULL) <= 0x33) {
			img[pc] = w - (0x10ULL << 35);
			bank_remap++;
		} else if (((w >> 52) == 0x028 || (w >> 52) == 0x029) &&
			   ((w >> 35) & 0x3fULL) >= 0x30 &&
			   ((w >> 35) & 0x3fULL) <= 0x33) {
			img[pc] = w - (0x10ULL << 35);
			bank_remap++;
		}
	}

	dev_info(eth->dev,
		 "ZX279132 PPU microcode translated: %u in-place, %u trampoline, %u bank-remap\n",
		 inplace, tramps, bank_remap);
	return 0;
}

static __maybe_unused const u64 zx279133_ppu_comp_d19_prog[4] = {
	0x0110000004db31e0ULL, /* 7764: replay PC 590: [r11.15] call 2486 */
	0x011000000529b1a0ULL, /* 7765: [r11.13] call 2643 (OEM mode-2 strip -> UNI57) */
	0x01080f2b8446a820ULL, /* 7766: [r10.1] br yes=2189 no=7767 (0x0701 OMCI -> CPU) */
	0x01080f2c01278520ULL, /* 7767: jmp 591 (resume before SDT9/D-14/D-13) */
};

static __maybe_unused const u64 zx279133_ppu_comp_d20_prog[48] = {
	/* Stub A (PC 7796..7803): Hook PC 344 (LAN->LAN / LAN->SSCH-WAN) */
	0x0290f278000f0327ULL, /* 7796: b.eq r15[7:0], 57 -> 7800 */
	0x0298967800055607ULL, /* 7797: replay PC 344: b.ge r15[7:0], 16 -> 4842 */
	0x01080f3b80ac8520ULL, /* 7798: jmp 345 */
	0x0000000000000000ULL, /* 7799: nop */
	0x011000000f420520ULL, /* 7800: call 7812 (d20_uni57_tx) */
	0x01080f3d00ac8520ULL, /* 7801: jmp 345 */
	0x0000000000000000ULL, /* 7802: nop */
	0x0000000000000000ULL, /* 7803: nop */
	/* Stub B (PC 7804..7811): Hook PC 921 (WAN->LAN / SSCH) */
	0x0290f47800080327ULL, /* 7804: b.eq r15[7:0], 57 -> 7808 */
	0x0298967800055607ULL, /* 7805: replay PC 921: b.ge r15[7:0], 16 -> 4842 */
	0x01080f3f81cd0520ULL, /* 7806: jmp 922 */
	0x0000000000000000ULL, /* 7807: nop */
	0x011000000f420520ULL, /* 7808: call 7812 (d20_uni57_tx) */
	0x01080f4101cd0520ULL, /* 7809: jmp 922 */
	0x0000000000000000ULL, /* 7810: nop */
	0x0000000000000000ULL, /* 7811: nop */
	/* Shared d20_uni57_tx (PC 7812..7839): <60B zero-pad + 4B 0x0703 push + r15=5 */
	0x0298f4a0000a978dULL, /* 7812: b.ge r20[13:0], 60 -> 7828 */
	0x0500c0300000053fULL, /* 7813: mov r3 <- r6 */
	0x050100a00000852dULL, /* 7814: mov.x r4[13:0] <- r20[13:0] */
	0x050180a400008527ULL, /* 7815: mov.x r6[7:0] <- r20[23:16] (h1 = live L2_off) */
	0x0000000000000000ULL, /* 7816: nop */
	0x0601a030140001e8ULL, /* 7817: add r6[24:16] = r6[7:0] + r20[8:0] (h5 = L2+len) */
	0x0000000000000000ULL, /* 7818: nop */
	0x0300000000010008ULL, /* 7819: st_pkt8 [h5+0] <- 0x00 */
	0x02010020000041efULL, /* 7820: add r4[15:0], 1 */
	0x0201a03400004108ULL, /* 7821: add r6[24:16], 1 */
	0x0000000000000000ULL, /* 7822: nop */
	0x0298f42000097b8fULL, /* 7823: b.lt r4[15:0], 60 -> 7819 */
	0x050180180000053fULL, /* 7824: mov r6 <- r3 */
	0x010500007800052fULL, /* 7825: movi r20[15:0] <- 60 */
	0x0000000000000000ULL, /* 7826: nop */
	0x0000000000000000ULL, /* 7827: nop */
	0x029884a4000fda87ULL, /* 7828: b.lt r20[23:16], 52 -> 4286 (headroom drop) */
	0x021520a4000100e7ULL, /* 7829: sub r20[23:16], 4 (L2_off -= 4) */
	0x020500a0000101efULL, /* 7830: add r20[13:0], 4 (pkt_len += 4) */
	0x0103c0000a000525ULL, /* 7831: movi r15[5:0] <- 5 (XMAC0) */
	0x050180a400008527ULL, /* 7832: mov.x r6[7:0] <- r20[23:16] (h1 = new L2_off) */
	0x0501a0a400000527ULL, /* 7833: mov r6[23:16] <- r20[23:16] (h5 = new L2_off) */
	0x0000000000000000ULL, /* 7834: nop */
	0x040800002808000dULL, /* 7835: memmove 6B DA [h1+0] <- [h5+4] */
	0x04080000281400cdULL, /* 7836: memmove 6B SA [h1+6] <- [h5+10] */
	0x0300000038180189ULL, /* 7837: st_pkt16 [h1+12] <- 0x0703 */
	0x03000000000001c9ULL, /* 7838: st_pkt16 [h1+14] <- 0x0000 */
	0x0508000800000520ULL, /* 7839: ret */
	/* Stub C (PC 7840..7843): D-13 v2 / D-21b companion egress -> PC 924 */
	0x02901c78000b8727ULL, /* 7840: b.ne r15[7:0], 57 -> 924 */
	0x011000000f420520ULL, /* 7841: call 7812 (d20_uni57_tx) */
	0x01080f5181ce0520ULL, /* 7842: jmp 924 */
	0x0000000000000000ULL, /* 7843: nop */
};

static __maybe_unused int zx279133_ppu_companion_prepare(struct zx279133_eth *eth,
					  const struct firmware *fw)
{
	u64 blk[4];
	unsigned int i;
	int ret;

	if (!((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) || (BOARD_IS_ZX279132 != 0) || fw->size != 103456)
		return 0;

	if (get_unaligned_be64(fw->data + 16 + 590 * 8) != ZX279133_PPU_PC590_ORIG ||
	    get_unaligned_be64(fw->data + 16 + 344 * 8) != ZX279133_PPU_PC344_ORIG ||
	    get_unaligned_be64(fw->data + 16 + 921 * 8) != ZX279133_PPU_PC921_ORIG)
		return -ESTALE;

	for (i = 0; i < ARRAY_SIZE(zx279133_ppu_comp_d19_prog); i++)
		if (get_unaligned_be64(fw->data + 16 +
				       (ZX279133_PPU_COMP_D19_PC + i) * 8) !=
		    0x0018000000000040ULL)
			return -ESTALE;
	for (i = 0; i < ARRAY_SIZE(zx279133_ppu_comp_d20_prog); i++)
		if (get_unaligned_be64(fw->data + 16 +
				       (ZX279133_PPU_COMP_D20_PC + i) * 8) !=
		    0x0018000000000040ULL)
			return -ESTALE;

	for (i = 0; i < ARRAY_SIZE(zx279133_ppu_comp_d19_prog); i += 4) {
		ret = zx279133_ppu_hash_write(eth, ZX279133_PPU_COMP_D19_PC + i,
					      &zx279133_ppu_comp_d19_prog[i]);
		if (ret)
			return ret;
	}
	for (i = 0; i < ARRAY_SIZE(zx279133_ppu_comp_d20_prog); i += 4) {
		ret = zx279133_ppu_hash_write(eth, ZX279133_PPU_COMP_D20_PC + i,
					      &zx279133_ppu_comp_d20_prog[i]);
		if (ret)
			return ret;
	}

	for (i = 0; i < 4; i++)
		blk[i] = get_unaligned_be64(fw->data + 16 + (588 + i) * 8);
	blk[2] = ZX279133_PPU_PC590_D19_HOOK;
	ret = zx279133_ppu_hash_write(eth, 588, blk);
	if (ret)
		return ret;

	for (i = 0; i < 4; i++)
		blk[i] = get_unaligned_be64(fw->data + 16 + (344 + i) * 8);
	blk[0] = ZX279133_PPU_PC344_D20_HOOK;
	ret = zx279133_ppu_hash_write(eth, 344, blk);
	if (ret)
		return ret;

	for (i = 0; i < 4; i++)
		blk[i] = get_unaligned_be64(fw->data + 16 + (920 + i) * 8);
	blk[1] = ZX279133_PPU_PC921_D20_HOOK;
	ret = zx279133_ppu_hash_write(eth, 920, blk);
	if (ret)
		return ret;

	dev_info(eth->dev,
		 "PPU companion D-19/D-20 armed on mcode_intel (UNI%u)\n",
		 ZX279133_ZX201_UNI_PORT);
	return 0;
}

static __maybe_unused int zx279132_ppu_prolog_prepare(struct zx279133_eth *eth,
				       const struct firmware *fw)
{
	static const u64 sub[16] = {
		0x0010c0000001001fULL, /* 7936: clr.hi r3  (r2,  r3)  */
		0x001140000001001fULL, /* 7937: clr.hi r5  (r4,  r5)  */
		0x0011c0000001001fULL, /* 7938: clr.hi r7  (r6,  r7)  */
		0x001240000001001fULL, /* 7939: clr.hi r9  (r8,  r9)  */
		0x0012c0000001001fULL, /* 7940: clr.hi r11 (r10, r11) */
		0x001340000001001fULL, /* 7941: clr.hi r13 (r12, r13) */
		0x0013c0000001001fULL, /* 7942: clr.hi r15 (r14, r15) */
		0x001440000001001fULL, /* 7943: clr.hi r17 (r16, r17) */
		0x0014c0000001001fULL, /* 7944: clr.hi r19 (r18, r19) */
		0x001540000001001fULL, /* 7945: clr.hi r21 (r20, r21) */
		0x0015c0000001001fULL, /* 7946: clr.hi r23 (r22, r23) */
		0x001640000001001fULL, /* 7947: clr.hi r25 (r24, r25) */
		0x0016c0000001001fULL, /* 7948: clr.hi r27 (r26, r27) */
		0x001740000001001fULL, /* 7949: clr.hi r29 (r28, r29) */
		0x0017c0000001001fULL, /* 7950: clr.hi r31 (r30, r31) */
		0x0508000800000520ULL, /* 7951: jr r1                 */
	};
	u32 end_pc = ZX279132_PPU_PROLOG_STUB_PC +
		     4U * ARRAY_SIZE(zx279132_ppu_entry_pcs);
	u32 i;
	int ret;

	if (fw->size != 103456)
		return -EINVAL;
	for (i = ZX279132_PPU_PROLOG_SUB_PC; i < end_pc; i++) {
		if (get_unaligned_be64(fw->data + 16 + i * 8) !=
		    ZX279133_PPU_IDLE_INSN) {
			dev_err(eth->dev,
				"ZX279132 PPU prologue slot PC %u not IDLE\n", i);
			return -EINVAL;
		}
	}
	for (i = 0; i < ARRAY_SIZE(sub); i += 4) {
		ret = zx279133_ppu_hash_write(eth,
					      ZX279132_PPU_PROLOG_SUB_PC + i,
					      &sub[i]);
		if (ret)
			return ret;
	}
	for (i = 0; i < ARRAY_SIZE(zx279132_ppu_entry_pcs); i++) {
		u32 tpc = ZX279132_PPU_PROLOG_STUB_PC + 4U * i;
		u16 orig = zx279132_ppu_entry_pcs[i];
		u64 blk[4] = {
			0x0110000000000520ULL |
				((u64)ZX279132_PPU_PROLOG_SUB_PC << 15),
			0x0108000000000520ULL |
				((u64)(tpc + 2) << 31) | ((u64)orig << 15),
			0,
			0,
		};

		ret = zx279133_ppu_hash_write(eth, tpc, blk);
		if (ret)
			return ret;
	}
	eth->ppu_prolog_active = true;
	dev_info(eth->dev,
		 "ZX279132 PPU SPR zero-prologue installed at PC %u..%u (%zu entries)\n",
		 ZX279132_PPU_PROLOG_SUB_PC, end_pc - 1,
		 ARRAY_SIZE(zx279132_ppu_entry_pcs));
	return 0;
}

static __maybe_unused int zx279133_ppu_mcode_prepare(struct zx279133_eth *eth)
{
	u32 lo[4], hi[4];
	u32 agclk, i, k;
	int ret;

	WRITE_ONCE(eth->ppu_firmware_crc32, 0);
	eth->ppu_prolog_active = false;
	WRITE_ONCE(eth->vid_key_active, false);
	WRITE_ONCE(eth->ipv6_vid_key_active, false);
	eth->ppu_version_valid = false;
	WRITE_ONCE(eth->rx_hash_active, false);
	WRITE_ONCE(eth->rx_hash_ipv6_active, false);
	WRITE_ONCE(eth->rx_hash_esp_active, false);
	WRITE_ONCE(eth->ppu_tun_ext_active, false);
	WRITE_ONCE(eth->ppu_l2br_ext_active, false);

	agclk = readl(eth->pps_base + ZX279133_PPU_AGCLK_CFG);
	if (agclk & ZX279133_PPU_CORE_AGCLK)
		writel(agclk & ~ZX279133_PPU_CORE_AGCLK,
		       eth->pps_base + ZX279133_PPU_AGCLK_CFG);

	for (i = 0; i < ARRAY_SIZE(zx27913x_open_ppu_ucode); i += 4) {
		for (k = 0; k < 4; k++) {
			if (i + k < ARRAY_SIZE(zx27913x_open_ppu_ucode)) {
				hi[k] = zx27913x_open_ppu_ucode[i + k][0];
				lo[k] = zx27913x_open_ppu_ucode[i + k][1];
			} else {
				hi[k] = 0x07ffffffU;
				lo[k] = 0xffffffffU;
			}
		}
		ret = zx279133_ppu_inst_block(eth, i, lo, hi);
		if (ret)
			goto out_gate;
	}

	writel((readl(eth->pps_base + ZX279133_PPU_IKEY_AFULL) &
		~ZX279133_PPU_IKEY_AFULL_MASK),
	       eth->pps_base + ZX279133_PPU_IKEY_AFULL);

	ret = zx279133_ppu_dup_entry(eth, 0, 0x00c00241U);
	if (ret)
		goto out_gate;

	eth->ppu_mcode_prepared = true;
	g_zwrt_mcode_verified = true;

out_gate:
	writel(agclk, eth->pps_base + ZX279133_PPU_AGCLK_CFG);
	return ret;
}

static __maybe_unused const u32 zx279133_spa_tpid_values[] = {
	0x88a88100,
	0x92009100,
	0x07020701,
	0x81000703,
};

static __maybe_unused void zx279133_spa_port_attr_init(struct zx279133_eth *eth)
{
	u32 value;
	int mem_id;

	/*
	 * np.ko spa_init() per-port attribute tables for CPU133:
	 * attr 42 writes 0x0A00000C (0xFA00000C & 0x0fffffff) to the low
	 * 28 bits of SPA address 10, attr 8 writes 6 on the CPU-side
	 * memories {10,12,14} and 7 elsewhere, attr 9 writes 0x111 (both
	 * at address 1), and the per-port default TPID selection
	 * (attrs 48-67) writes 0x8008 at address 13 (attrs 49 and 53 = 1,
	 * the rest 0) for all 64 memories plus memory 15; addresses 14
	 * and 15 stay 0. attr 4 writes 7 at address 0 for the PON-side
	 * memory ids 49-54.
	 */
	for (mem_id = 0; mem_id < 64; mem_id++) {
		if (!zx279133_spa_indirect_read(eth, mem_id, 10, &value)) {
			value = (value & ~GENMASK(27, 0)) | 0x0a00000c;
			zx279133_spa_indirect_write(eth, mem_id, 10, value);
		}

		if (!zx279133_spa_indirect_read(eth, mem_id, 1, &value)) {
			u32 attr8 = (mem_id == 10 || mem_id == 12 ||
				     mem_id == 14) ? 6 : 7;

			value = (value & ~GENMASK(11, 0)) |
				attr8 | 0x111 << 3;
			zx279133_spa_indirect_write(eth, mem_id, 1, value);
		}

		if (!zx279133_spa_indirect_read(eth, mem_id, 13, &value)) {
			value = (value & ~GENMASK(23, 0)) | 0x8008;
			if (((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) &&
			    (mem_id == eth->primary_hw_port ||
			     mem_id == ZX279133_LAN_COMPANION_PORT))
				value |= 6U << 6;
			zx279133_spa_indirect_write(eth, mem_id, 13, value);
		}
	}
	if (!zx279133_spa_indirect_read(eth, 15, 13, &value)) {
		value = (value & ~GENMASK(23, 0)) | 0x8008;
		if (((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging))
			value |= (6U << 6) | (5U << 9);
		zx279133_spa_indirect_write(eth, 15, 13, value);
	}

	for (mem_id = 49; mem_id < 55; mem_id++) {
		if (zx279133_spa_indirect_read(eth, mem_id, 0, &value))
			continue;
		value = (value & ~GENMASK(23, 21)) | 7 << 21;
		zx279133_spa_indirect_write(eth, mem_id, 0, value);
	}
}

static noinline __maybe_unused int zx279133_spa_tpid_sel_set(struct zx279133_eth *eth, u32 mem_id,
				     u32 sel, u32 tpid)
{
	u32 addr = 13 + sel / 8;
	u32 shift = 3 * (sel % 8);
	u32 value;

	if (zx279133_spa_indirect_read(eth, mem_id, addr, &value))
		return -EIO;
	value = (value & ~(7U << shift)) | (tpid << shift);
	return zx279133_spa_indirect_write(eth, mem_id, addr, value);
}

/*
 * Ensure the companion 2.5G port and shared CPU TX port (mem_id 15) have the
 * private ZX279201 TPID selectors installed so the PPU can locate the IP/L4
 * header behind the 0x0703 tag for hardware checksum offload.  Keep sel 0
 * (0x8100) and sel 1 (0x88a8) intact on shared mem_id 15 so 802.1Q/802.1ad
 * TX parsing on eth0/lan/pon is unaffected.
 */
static __maybe_unused int zx279133_spa_install_zx201_tpids(struct zx279133_eth *eth)
{
	u32 port = eth->primary_hw_port;
	int ret;

	ret = zx279133_spa_tpid_sel_set(eth, port, 0, 4); /* 0x0701 OMCI */
	if (ret)
		return ret;
	ret = zx279133_spa_tpid_sel_set(eth, port, 1, 5); /* 0x0702 ETH */
	if (ret)
		return ret;
	ret = zx279133_spa_tpid_sel_set(eth, port, 2, 6); /* 0x0703 2.5G */
	if (ret)
		return ret;
	ret = zx279133_spa_tpid_sel_set(eth, 15, 2, 6); /* 0x0703 2.5G */
	if (ret)
		return ret;
	return zx279133_spa_tpid_sel_set(eth, 15, 3, 5); /* 0x0702 ETH */
}

static __maybe_unused void zx279133_spa_prepare(struct zx279133_eth *eth)
{
	unsigned int i;

	eth->spa_saved[0] = readl(eth->base + ZX279133_SPA_TPID_BASE);
	eth->spa_saved[1] = readl(eth->base + ZX279133_SPA_TPID_BASE + 0x4);
	eth->spa_saved[2] = readl(eth->base + ZX279133_SPA_TPID_BASE + 0x8);
	eth->spa_saved[3] = readl(eth->base + ZX279133_SPA_TPID_BASE + 0xc);
	eth->spa_saved[4] = readl(eth->base + ZX279133_SPA_TRAP_ETH_TYPE);
	eth->spa_saved[5] = readl(eth->base + ZX279133_SPA_TRAP_ETH_TYPE + 0x4);
	eth->spa_saved[6] = readl(eth->base + ZX279133_SPA_TRAP_ETH_TYPE + 0x8);

	for (i = 0; i < ZX279133_SPA_ONU_COUNT; i++) {
		eth->spa_saved[7 + 2 * i] =
			readl(eth->base + ZX279133_SPA_ONU_MAC_HI +
			      ZX279133_SPA_ONU_STRIDE * i);
		eth->spa_saved[8 + 2 * i] =
			readl(eth->base + ZX279133_SPA_ONU_MAC_LO +
			      ZX279133_SPA_ONU_STRIDE * i);
	}
	for (i = 0; i < ZX279133_SPA_TRAP_DMAC_COUNT; i++) {
		eth->spa_saved[39 + 2 * i] =
			readl(eth->base + ZX279133_SPA_TRAP_DMAC_HI +
			      ZX279133_SPA_TRAP_DMAC_STRIDE * i);
		eth->spa_saved[40 + 2 * i] =
			readl(eth->base + ZX279133_SPA_TRAP_DMAC_LO +
			      ZX279133_SPA_TRAP_DMAC_STRIDE * i);
	}

	for (i = 0; i < ARRAY_SIZE(zx279133_spa_tpid_values); i++)
		writel(zx279133_spa_tpid_values[i],
		       eth->base + ZX279133_SPA_TPID_BASE + 4 * i);
	writel(0, eth->base + ZX279133_SPA_TRAP_ETH_TYPE);
	writel(0, eth->base + ZX279133_SPA_TRAP_ETH_TYPE + 0x4);
	writel(0, eth->base + ZX279133_SPA_TRAP_ETH_TYPE + 0x8);
	for (i = 0; i < ZX279133_SPA_ONU_COUNT; i++) {
		writel(ZX279133_SPA_MAC_HI_VALUE,
		       eth->base + ZX279133_SPA_ONU_MAC_HI +
		       ZX279133_SPA_ONU_STRIDE * i);
		writel((eth->spa_saved[8 + 2 * i] & ~ZX279133_SPA_MAC_LO_MASK) |
		       ZX279133_SPA_MAC_LO_VALUE,
		       eth->base + ZX279133_SPA_ONU_MAC_LO +
		       ZX279133_SPA_ONU_STRIDE * i);
	}
	zx279133_program_spa_cpu_mac(eth, eth->ndev->dev_addr);
	zx279133_program_spa_uc_macs(eth);
	for (i = 0; i < ZX279133_SPA_TRAP_DMAC_COUNT; i++) {
		writel(ZX279133_SPA_MAC_HI_VALUE,
		       eth->base + ZX279133_SPA_TRAP_DMAC_HI +
		       ZX279133_SPA_TRAP_DMAC_STRIDE * i);
		writel((eth->spa_saved[40 + 2 * i] & ~ZX279133_SPA_MAC_LO_MASK) |
		       ZX279133_SPA_MAC_LO_VALUE,
		       eth->base + ZX279133_SPA_TRAP_DMAC_LO +
		       ZX279133_SPA_TRAP_DMAC_STRIDE * i);
	}
	/* spa_set_tcp_ctrl_mask(7): 0x8000 bits [19:12]. */
	writel((readl(eth->base + ZX279133_SPA_IPV6_CRC_MODE) &
		~(GENMASK(19, 12) | BIT(27))) | 7 << 12,
	       eth->base + ZX279133_SPA_IPV6_CRC_MODE);
	zx279133_spa_port_attr_init(eth);
	eth->spa_prepared = true;
}

static __maybe_unused int zx279133_nppu_early_prepare(struct zx279133_eth *eth)
{
	u32 value;
	int ret;

	eth->nppu_early_saved[0] = readl(eth->base + ZX279133_ISU_CFG);
	eth->nppu_early_saved[1] = readl(eth->base + ZX279133_ISU_INIT_REQ);
	eth->nppu_early_saved[2] = readl(eth->base + ZX279133_ISU_DWRR_WEIGHT);
	if (!(BOARD_IS_ZX279132 != 0))
		eth->nppu_early_saved[3] =
			readl(eth->base + ZX279133_ISU_RING_GAP);
	eth->nppu_early_saved[4] = readl(eth->base + ZX279133_ODMA_ISU_SP_EN);

	ret = __zwrt_poll_fn(eth->base + ZX279133_ISU_INIT_REQ, &value, (ZX279133_ISU_INIT_REQ_MASK), 0U, false, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "ISU init request remained busy: %#x\n",
				     value);
	writel((value & ~ZX279133_ISU_INIT_REQ_MASK) |
	       ZX279133_ISU_INIT_REQ_VALUE,
	       eth->base + ZX279133_ISU_INIT_REQ);
	writel((eth->nppu_early_saved[0] & ~ZX279133_ISU_CFG_MASK) |
	       ZX279133_ISU_SPA_SP_EN,
	       eth->base + ZX279133_ISU_CFG);
	writel(ZX279133_ISU_DWRR_WEIGHT_VALUE,
	       eth->base + ZX279133_ISU_DWRR_WEIGHT);
	if (!(BOARD_IS_ZX279132 != 0))
		writel((eth->nppu_early_saved[3] & ~ZX279133_ISU_RING_GAP_MASK) |
		       ZX279133_ISU_RING_GAP_VALUE,
		       eth->base + ZX279133_ISU_RING_GAP);
	writel(eth->nppu_early_saved[4] | ZX279133_ODMA_ISU_SP_EN_BIT,
	       eth->base + ZX279133_ODMA_ISU_SP_EN);
	eth->nppu_early_prepared = true;

	ret = __zwrt_poll_fn(eth->base + ZX279133_ISU_INIT_REQ, &value, (ZX279133_ISU_INIT_REQ_MASK), 0U, false, 1, (((ulong)(1000) / ((1) ? (1) : 1UL)) + 5UL));
	if (ret)
		return dev_err_probe(eth->dev, ret,
				     "ISU init request timed out: %#x\n", value);

	return 0;
}

static __maybe_unused void zx279133_nppu_late_prepare(struct zx279133_eth *eth)
{
	eth->nppu_late_saved[0] = readl(eth->base + ZX279133_SPA_IPV6_CRC_MODE);
	eth->nppu_late_saved[1] = readl(eth->base + ZX279133_GLB_OAM_EN);

	writel((eth->nppu_late_saved[0] &
		~(ZX279133_SPA_IPV6_CRC_BIT | ZX279133_SPA_TCP_CTRL_MASK)) |
	       ZX279133_SPA_TCP_CTRL_VALUE << 12,
	       eth->base + ZX279133_SPA_IPV6_CRC_MODE);
	if (!(BOARD_IS_ZX279132 != 0))
		writel((eth->nppu_late_saved[1] & ~ZX279133_GLB_OAM_MASK) |
		       (true ? ZX279133_GLB_OAM_SG351_VALUE :
					       ZX279133_GLB_OAM_VALUE),
		       eth->base + ZX279133_GLB_OAM_EN);
	eth->nppu_late_prepared = true;
}

static __maybe_unused void zx279133_sdet_prepare(struct zx279133_eth *eth)
{
	eth->sdet_saved[0] = readl(eth->base + ZX279133_SDET_FRAME_CFG);
	eth->sdet_saved[1] = readl(eth->base + ZX279133_SDET_DOWN_FRAME_CFG);

	writel((eth->sdet_saved[0] & GENMASK(31, 28)) |
	       ZX279133_SDET_UP_MAX_LEN << ZX279133_SDET_UP_MAX_SHIFT |
	       ZX279133_SDET_UP_MIN_LEN,
	       eth->base + ZX279133_SDET_FRAME_CFG);
	writel((eth->sdet_saved[1] & GENMASK(31, 30)) |
	       ZX279133_SDET_DOWN_MAX_LEN << ZX279133_SDET_DOWN_MAX_SHIFT |
	       ZX279133_SDET_DOWN_MIN_LEN,
	       eth->base + ZX279133_SDET_DOWN_FRAME_CFG);
	eth->sdet_prepared = true;
}

static __maybe_unused void zx279133_sipc_final_prepare(struct zx279133_eth *eth)
{
	u32 val = readl(eth->base + ZX279133_SIPC_CFG);

	/*
	 * SIPC_CFG (0x4000) BIT(2) differs by silicon:
	 *  - ZX279133: sipc_set_sch_mode_sw(0) clears BIT(2) (final 0x3).
	 *  - ZX279132: spic_set_sp_en(1) sets BIT(2) (final 0x7, per
	 *    g7615-ct np.ko sipc_init @ 0x560).
	 */
	if ((BOARD_IS_ZX279132 != 0))
		val |= ZX279133_SIPC_SCH_MODE_SW;
	else
		val &= ~ZX279133_SIPC_SCH_MODE_SW;
	writel(val, eth->base + ZX279133_SIPC_CFG);
	eth->sipc_final_prepared = true;
}

static __maybe_unused int zx27913x_open_spa_ports_prepare(struct zx279133_eth *eth)
{
	u32 port, v;
	int ret;

	/* Disable unused PON mem 0 entry so stray PON traffic never jumps to stale PC */
	if (!zx279133_spa_indirect_read(eth, 0, 0, &v))
		(void)zx279133_spa_indirect_write(eth, 0, 0, v & ~BIT(0));

	/* Program HW ports 1..7 (SMAC1..3=2..4, XMAC0=5, XMAC1=6) -> RX PC 16, flow_id=port */
	for (port = 1; port <= 7; port++) {
		ret = zx279133_spa_indirect_write(eth, port, 1, 0x0000088fU);
		if (ret)
			return ret;
		ret = zx279133_spa_indirect_write(eth, port, 10, 0x01f4000cU);
		if (ret)
			return ret;
		ret = zx279133_spa_indirect_write(eth, port, 13,
			(((BOARD_HAS_ZX279201 != 0) && eth->zx201_tagging) &&
			 port == eth->primary_hw_port) ?
			(0x00008008U | (6U << 6)) : 0x00008008U);
		if (ret)
			return ret;
		ret = zx279133_spa_indirect_write(eth, port, 17, 0x0e014400U);
		if (ret)
			return ret;
		ret = zx279133_spa_indirect_write(eth, port, 18, 0x000001f1U);
		if (ret)
			return ret;
		ret = zx279133_spa_indirect_read(eth, port, 0, &v);
		if (ret)
			return ret;
		v = (v & 0xff000000U) | BIT(0) | (16U << 1) | (port << 15);
		ret = zx279133_spa_indirect_write(eth, port, 0, v);
		if (ret)
			return ret;
		if (port <= 6)
			eth->brought_up_port_mask |= BIT(port);
	}

	/* Program CPU port 15 -> TX PC 0, flow_id=8 */
	ret = zx279133_spa_indirect_read(eth, 15, 0, &v);
	if (ret)
		return ret;
	v = (v & 0xff000000U) | BIT(0) | (0U << 1) | (8U << 15);
	return zx279133_spa_indirect_write(eth, 15, 0, v);
}

static __maybe_unused int zx279133_np_prepare(struct zx279133_eth *eth)
{
	int ret;

	ret = zx279133_ppu_mcode_prepare(eth);
	if (ret) {
		dev_err(eth->dev, "NP init: open PPU microcode failed: %d\n", ret);
		return ret;
	}

	/* ZX279133-only ME dispatch & pkt_type_detail table (no-op on ZX279132) */
	zx279133_ppu_cluster_runtime_prepare(eth);

	zx279133_spa_prepare(eth);

	ret = zx279133_nppu_early_prepare(eth);
	if (ret) {
		dev_err(eth->dev, "NP init: NPPU early setup failed: %d\n", ret);
		goto err_nppu_early_restore;
	}

	zx279133_smct_prepare(eth);
	zx279133_nppu_late_prepare(eth);
	zx279133_sdet_prepare(eth);
	zx279133_sipc_final_prepare(eth);

	ret = zx27913x_open_spa_ports_prepare(eth);
	if (ret) {
		dev_err(eth->dev, "NP init: open SPA ports failed: %d\n", ret);
		goto err_route_off;
	}

	return 0;

err_route_off:
	zx279133_route_set(eth, false);
	zx279133_sipc_final_restore(eth);
	zx279133_sdet_restore(eth);
	zx279133_nppu_late_restore(eth);
	zx279133_smct_restore(eth);
err_nppu_early_restore:
	zx279133_nppu_early_restore(eth);
	zx279133_spa_restore(eth);
	zx279133_ppu_cluster_runtime_restore(eth);
	zx279133_ppu_mcode_restore(eth);
	return ret;
}

static __maybe_unused void zx279133_program_spa_uc_macs(struct zx279133_eth *eth)
{
	unsigned int i;

	zx279133_program_spa_cpu_mac(eth, eth->ndev->dev_addr);
	for (i = 1; i < ZX279133_SPA_ONU_MAC_SLOTS; i++)
		zx279133_spa_onu_mac_write(eth, i, NULL);
}

#endif /* _ZX279133_ZWRT_INIT_H_ */

#pragma pop_macro("readl")
#pragma pop_macro("writel")
