// SPDX-License-Identifier: GPL-2.0+
/*
 * ZTE ZX279133 / ZX279132 SPIFC (0x10d0f000) Fenced SPI-NAND, G76P, Fenced RMW Patcher
 * & Native On-Flash UBI Volume Inspector/Editor/Writer/Dumper
 * Target: DENX Mainline U-Boot v2026.10 (`v2026.10`)
 *
 * Reconstructed 1:1 from reference binary (VA 0x81008420 .. 0x8100d170) and extended with
 * Yuzhii bl-mt798x-dhcpd Flash Sector Patcher & Native UBI Volume Management:
 *   - Hardware-enforced `sfc_xfer()` write/erase fence: `[0x00000000..0x01700000)` (23 MiB
 *     factory u-boot, others, parameter tags, wlan, usercfg, middle) is HARD-LOCKED.
 *   - Pure-RAM read-only `zx_spifc_init()` leaves `FEAT_BLOCK_LOCK (0xa0)` untouched until
 *     an authorized fenced write/erase occurs.
 *   - `zx_nand_patch_bytes()` provides 128 KiB Read-Modify-Erase-Write byte/sector patching
 *     strictly within `[0x01700000..fence_end)` with bad-block/ECC guard and readback verify.
 *   - `zx_ubi_*()` scans real on-flash UBI EC/VID/VTBL headers and performs live volume
 *     `create`, `rename`, `resize`, `remove`, one-click `wipe` (`rootfs_data` overlay reset),
 *     single-volume flashing, and LEB-ordered volume reassembly dump while preserving EC+1.
 */

#include <command.h>
#include <env.h>
#include <vsprintf.h>
#include <errno.h>
#include <u-boot/crc.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <asm/byteorder.h>
#include <asm/io.h>
#include "zx27913x.h"

#define SFC_VER           0x00
#define SFC_START         0x04
#define SFC_EN            0x08
#define SFC_CTRL0         0x0c
#define SFC_CTRL1         0x10
#define SFC_CTRL2         0x14
#define SFC_BYTE_NUM      0x18
#define SFC_ADDR          0x1c
#define SFC_INS           0x20
#define SFC_TIMING        0x24
#define SFC_INT_EN        0x28
#define SFC_INT_RAW       0x2c
#define SFC_INT_CLR       0x30
#define SFC_FIFO_STATUS   0x34
#define SFC_DATA          0x38

#define SPI_CMD_WREN        0x06
#define SPI_CMD_GET_FEAT    0x0f
#define SPI_CMD_SET_FEAT    0x1f
#define SPI_CMD_PAGE_READ   0x13
#define SPI_CMD_READ_CACHE  0x0b
#define SPI_CMD_PROG_LOAD   0x02
#define SPI_CMD_PROG_EXEC   0x10
#define SPI_CMD_BLK_ERASE   0xd8
#define SPI_CMD_READ_ID     0x9f
#define SPI_CMD_DIE_SEL     0xc2

#define FEAT_BLOCK_LOCK     0xa0
#define FEAT_CFG            0xb0
#define FEAT_STATUS         0xc0

struct zx_spinand_chip_entry {
	u8  mfr;
	u8  dev;
	u8  id3;
	u8  id3_valid;
	u16 size_mib;
	u16 oob_size;
	u8  planes;
	u8  ecc_mode;
	u8  flags; /* bit0=SkyHigh 2-step unlock, bit1=no CFG touch, bit2=2-die 0xC2 */
	char name[16];
};

#if !ZX_HAS_DENALI_DRIVER && !ZX_HAS_SPIFC_DRIVER
#error "At least one NAND controller driver (DENALI or SPIFC) must be enabled"
#endif

#if ZX_HAS_SPIFC_DRIVER
static const struct zx_spinand_chip_entry g_chip_table[] = {
	{ 0xef, 0xaa, 0x22, 1, 256, 128, 1, 0, 0x00, "W25N02KVZEIR" },
	{ 0xef, 0xba, 0x22, 1, 256, 128, 1, 0, 0x00, "W25N02KW" },
	{ 0xef, 0xab, 0x00, 0, 256,  64, 1, 0, 0x04, "W25M02GVZE" },
	{ 0xef, 0xaa, 0x21, 1, 128,  64, 1, 0, 0x00, "W25N01GV" },
	{ 0xef, 0xae, 0x21, 1, 128,  96, 1, 0, 0x00, "W25N01KV" },
	{ 0x01, 0x25, 0x00, 0, 256, 128, 1, 2, 0x03, "S35ML02G300" },
	{ 0x2c, 0x24, 0x00, 0, 256, 128, 2, 1, 0x00, "MT29F2G01ABAGD" },
	{ 0xe5, 0x72, 0x00, 0, 256,  64, 2, 0, 0x00, "DS35Q2GA" },
	{ 0xe5, 0xf2, 0x00, 0, 256, 128, 1, 0, 0x00, "DS35Q2GB" },
	{ 0xe5, 0xb2, 0x00, 0, 256, 128, 1, 1, 0x00, "DS35Q2GBS" },
	{ 0xa1, 0xe5, 0x00, 0, 256,  64, 2, 0, 0x00, "FM25S02A" },
	{ 0xa1, 0xd2, 0x00, 0, 256, 128, 1, 3, 0x00, "FM25G02B" },
	{ 0xc8, 0x52, 0x00, 0, 256, 128, 1, 0, 0x00, "GD5F2GQ5UE" },
	{ 0xc8, 0xd2, 0x00, 0, 256, 128, 1, 0, 0x00, "GD5F2GQ4UE" },
	{ 0xc8, 0x0a, 0x00, 0, 256,  64, 1, 0, 0x00, "F50L2G41LB" },
	{ 0xc9, 0x22, 0x00, 0, 256,  64, 1, 0, 0x00, "HYF2GQ4UDACAE" },
	{ 0xc9, 0x52, 0x00, 0, 256, 256, 2, 0, 0x00, "HYF2GQ4UAACAE" },
	{ 0xcd, 0x72, 0x00, 0, 256,  64, 1, 4, 0x00, "F35SQA002G" },
	{ 0xcd, 0x52, 0x00, 0, 256, 128, 1, 3, 0x00, "F35SQB002G" },
	{ 0xcd, 0xa2, 0x00, 0, 256,  64, 1, 0, 0x00, "FS35ND02G-S2F1" },
	{ 0xcd, 0xeb, 0x00, 0, 256,  64, 1, 0, 0x00, "FS35ND02G-S3Y2" },
	{ 0xc2, 0x22, 0x00, 0, 256,  64, 2, 0, 0x00, "MX35LF2GE4AB" },
	{ 0xc2, 0x24, 0x00, 0, 256, 128, 2, 0, 0x00, "MX35LF2G24AD" },
	{ 0x98, 0xeb, 0x00, 0, 256, 128, 1, 0, 0x00, "TC58CVG1S3IJ" },
	{ 0xb0, 0x24, 0x00, 0, 256, 128, 2, 1, 0x00, "UM19A1HISW" },
	{ 0x0b, 0x12, 0x00, 0, 256, 128, 1, 6, 0x00, "XT26G02C" },
	{ 0x0b, 0x32, 0x00, 0, 256, 128, 1, 0, 0x00, "XT26G02D" },
	/* 512 MiB SPI-NAND entries (e.g. G100S-17N3 & large-flash 133/132 boards) */
	{ 0xef, 0xaa, 0x23, 1, 512, 128, 1, 0, 0x00, "W25N04KV" },
	{ 0xef, 0xba, 0x23, 1, 512, 128, 1, 0, 0x00, "W25N04KW" },
	{ 0xc8, 0xd4, 0x00, 0, 512, 128, 1, 0, 0x00, "GD5F4GQ4UE" },
	{ 0xc8, 0x95, 0x00, 0, 512, 128, 1, 0, 0x00, "GD5F4GM8UE" },
	/*
	 * HYF4GQ4UAACBE has 2 internal planes geometrically, but Linux
	 * heyangtek.c defines SPINAND_HAS_QE_BIT only (NO plane-select
	 * column bit); keep planes=1 so odd blocks do not OR 0x2000.
	 */
	{ 0xc9, 0xd4, 0x00, 0, 512, 256, 1, 0, 0x00, "HYF4GQ4UAACBE" },
	{ 0xcd, 0x73, 0x00, 0, 512, 128, 1, 4, 0x00, "F35SQA004G" },
	{ 0xe5, 0x73, 0x00, 0, 512, 128, 1, 0, 0x00, "DS35Q4GA" },
	{ 0x2c, 0x34, 0x00, 0, 512, 128, 2, 1, 0x00, "MT29F4G01ABAGD" },
	{ 0xc2, 0x37, 0x00, 0, 512, 128, 2, 0, 0x00, "MX35LF4GE4AD" },
	{ 0x0b, 0x13, 0x00, 0, 512, 128, 1, 6, 0x00, "XT26G04C" },
};
#endif

static struct zx_spinand_info g_info;
#if ZX_HAS_SPIFC_DRIVER
static u8  g_cur_die = 0xff;
static u8  g_die_unlocked_mask;
#endif
static u8  g_bbt_probed[SPINAND_MAX_BLKS / 8];
static u8  g_bbt_bad[SPINAND_MAX_BLKS / 8];
static u32 g_fence_max_page = 0x10000000U / SPINAND_PAGE_SIZE;

u32 zx_spifc_flash_total(void)
{
	u32 mib = g_info.size_mib;

	if (mib < 128U)
		mib = 256U;
	if (mib > 512U)
		mib = 512U;
	return mib << 20;
}

u32 zx_spifc_total_blks(void)
{
	return zx_spifc_flash_total() / SPINAND_BLK_SIZE;
}

u32 zx_spifc_bbt_guard_off(void)
{
	u32 tot = zx_spifc_flash_total();

	return (tot > 0x00100000U) ? (tot - 0x00100000U) : tot;
}
static u32 g_slot_unlock_min_page;
static u32 g_slot_unlock_max_page;
static u32 g_bm_unlock_min_page;
static u32 g_bm_unlock_max_page;
#if BOARD_SR1010_AES_FIT
static bool g_stage2_unlock;
void zx_spifc_set_stage2_unlock(bool en)
{
	g_stage2_unlock = en;
}
#endif
#if ZWRT_USE_MTD1_CFG_POOL && !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
static bool g_cfg_pool_unlock;
#endif

void zx_spifc_set_bootmeta_unlock(bool en)
{
#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION) && BOARD_HAS_DEDICATED_BOOTMETA
	if (en && ZWRT_BOOTMETA_OFF >= BOARD_FENCE_START &&
	    (ZWRT_BOOTMETA_OFF + ZWRT_BOOTMETA_SIZE) <= zx_spifc_fence_end()) {
		g_bm_unlock_min_page = ZWRT_BOOTMETA_OFF / SPINAND_PAGE_SIZE;
		g_bm_unlock_max_page = (ZWRT_BOOTMETA_OFF + ZWRT_BOOTMETA_SIZE) / SPINAND_PAGE_SIZE;
		return;
	}
#else
	(void)en;
#endif
	g_bm_unlock_min_page = 0;
	g_bm_unlock_max_page = 0;
}

static bool g_parts_loaded;
static bool g_parts_custom;
static struct zwpt_table g_active_parts;

/* Shared 128 KiB eraseblock buffer in .bss (zero u-boot.bin footprint) */
static u8 g_rmw_blk_buf[SPINAND_BLK_SIZE] __attribute__((aligned(8)));

#if ZX_HAS_SPIFC_DRIVER
static inline u32 sfc_rd(u32 reg) { return readl((void __iomem *)(ZX_SPIFC_BASE + reg)); }
static inline void sfc_wr(u32 reg, u32 v) { writel(v, (void __iomem *)(ZX_SPIFC_BASE + reg)); }
#endif

u32 zx_spifc_fence_end(void)
{
	if (!g_info.initialized)
		zx_spifc_init();
	return g_info.fence_end ? g_info.fence_end : BOARD_DTS_FENCE_END;
}

#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION) && (BOARD_RO_PART_COUNT > 0U)
static const struct zwrt_part_desc g_fence_ro_parts[BOARD_RO_PART_COUNT] = {
	BOARD_RO_PART_ITEMS
};

static bool zx_range_hits_ro_part(u32 flash_off, u32 len)
{
	u32 end = flash_off + len;
	u32 i;

	for (i = 0; i < BOARD_RO_PART_COUNT; i++) {
		u32 ro_off = g_fence_ro_parts[i].offset;
		u32 ro_end = ro_off + g_fence_ro_parts[i].size;

		if (!g_fence_ro_parts[i].size)
			continue;
		if (flash_off < ro_end && end > ro_off)
			return true;
	}
	return false;
}
#else
static inline bool zx_range_hits_ro_part(u32 flash_off, u32 len)
{
	(void)flash_off; (void)len;
	return false;
}
#endif

static bool zx_buf_all_ff(const u8 *b, u32 len)
{
	u32 i;

	for (i = 0; i < len; i++) {
		if (b[i] != 0xffU)
			return false;
	}
	return true;
}

static __maybe_unused bool zx_page_is_valid_uimg(const u8 *pg)
{
	u32 mg, hcrc, isz, ld, ep;
	u8 hdr[64];

	mg = be32_to_cpup((const __be32 *)(pg + 0));
	if (mg != 0x27051956U)
		return false;
	hcrc = be32_to_cpup((const __be32 *)(pg + 4));
	isz  = be32_to_cpup((const __be32 *)(pg + 12));
	ld   = be32_to_cpup((const __be32 *)(pg + 16));
	ep   = be32_to_cpup((const __be32 *)(pg + 20));
	if (isz < 0x1000U || isz > (UBOOT_SLOT_SIZE - 64U) ||
	    ld != ZWRT_UBOOT_TEXT_BASE || ep != ZWRT_UBOOT_TEXT_BASE)
		return false;
	memcpy(hdr, pg, sizeof(hdr));
	memset(hdr + 4, 0, 4);
	return crc32(0, hdr, sizeof(hdr)) == hcrc;
}

#if BOARD_MTD1_SIZE == 0x00200000U
static struct zx_mtd1_layout g_2m = {
	.slot_a   = (BOARD_STOCK_ENV_SIZE == 0x00080000U) ? 0x000e0000U : 0x00100000U,
	.slot_b   = (BOARD_STOCK_ENV_SIZE == 0x00080000U) ? 0x00120000U : 0x00140000U,
	.cfg_off  = (BOARD_STOCK_ENV_SIZE == 0x00080000U) ? 0x00160000U : 0x001a0000U,
	.cfg_size = (BOARD_STOCK_ENV_SIZE == 0x00080000U) ? 0x00020000U : 0x00060000U,
	.env_size = BOARD_STOCK_ENV_SIZE,
};

/* Classify page at [off]: 0 = foreign/damaged, 1 = blank all-FF, 2 = valid ZWRT uImage hdr */
static u8 zx_page_slot_kind(u32 off)
{
	u8 pg[SPINAND_PAGE_SIZE];
	u8 ecc = 0;

	if (zx_spifc_read_page_raw(off / SPINAND_PAGE_SIZE, pg, 0,
				   SPINAND_PAGE_SIZE, &ecc) || ecc == 2)
		return 0;
	if (zx_buf_all_ff(pg, SPINAND_PAGE_SIZE))
		return 1;
	return zx_page_is_valid_uimg(pg) ? 2 : 0;
}

static void zx_ensure_2m_env_probed(void)
{
	u8 pg[SPINAND_PAGE_SIZE];
	u32 blk = 0x00180000U / SPINAND_BLK_SIZE;
	u32 end_blk = 0x00200000U / SPINAND_BLK_SIZE;
	u32 done = 0, scrc = 0, run_crc = 0;
	u32 crcs[4] = { 0 };
	u8 got = 0, kv_pos = 0;
	bool env_end = false, env_early_slot_a = false;
	char kv_buf[64];

	if (g_2m.probed)
		return;
	if (!g_info.initialized && zx_spifc_init())
		return;
	g_2m.probed = true;
	g_2m.verified = false;

	for (; blk < end_blk && done < 0x00080000U; blk++) {
		u32 p;

		if (zx_spifc_block_is_bad(blk))
			continue;
		for (p = 0; p < SPINAND_PAGES_PER_BLK && done < 0x00080000U; p++) {
			u8 ecc = 0;
			u32 start = (done == 0U) ? 4U : 0U;

			if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK + p,
						   pg, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2)
				return;
			if (done == 0U) {
				u32 k;
				bool has_eq = false;

				scrc = le32_to_cpup((const __le32 *)pg);
				for (k = 4U; k < 260U && k < SPINAND_PAGE_SIZE; k++) {
					if (pg[k] == '=') {
						has_eq = true;
						break;
					}
					if (pg[k] == 0 && k + 1U < SPINAND_PAGE_SIZE && pg[k + 1U] == 0)
						break;
				}
				if (!has_eq)
					return;
				run_crc = crc32(0, pg + 4, SPINAND_PAGE_SIZE - 4U);
			} else {
				run_crc = crc32(run_crc, pg, SPINAND_PAGE_SIZE);
			}
			if (!env_end) {
				u32 k;

				for (k = start; k < SPINAND_PAGE_SIZE; k++) {
					u8 b = pg[k];

					if (b == 0) {
						if (kv_pos == 0) {
							env_end = true;
							break;
						}
						kv_buf[kv_pos] = '\0';
						if (!strncmp(kv_buf, "ub_ra=", 6) &&
						    strstr(kv_buf + 6, " 100000 "))
							env_early_slot_a = true;
						kv_pos = 0;
					} else if (kv_pos < sizeof(kv_buf) - 1U) {
						kv_buf[kv_pos++] = (char)b;
					}
				}
			}
			done += SPINAND_PAGE_SIZE;
			if (done == 0x00010000U) { crcs[0] = run_crc; got |= 1U; }
			if (done == 0x00020000U) { crcs[1] = run_crc; got |= 2U; }
			if (done == 0x00040000U) { crcs[2] = run_crc; got |= 4U; }
			if (done == 0x00080000U) { crcs[3] = run_crc; got |= 8U; }
		}
	}

	if ((got & 8U) && crcs[3] == scrc) {
		/* Early 512 KiB Env boards (e.g. CMCC FXM6000 V6F4.AA1.03):
		 * factory Stage-2 ends before 0x100000 (~0xF2A00), occupying
		 * 0x0e0000 and 0x0f0000 while classic 2m Slot A/B (0x100000 /
		 * 0x140000) hold blank or deployed uImages. Also preserve the
		 * early dual-slot layout when one slot is damaged (Slot A valid
		 * uImage, OR verified 512K Env ub_ra targets 0x100000 with valid
		 * Slot B) so single-slot self-healing works and never falls
		 * through to 2m-tail. */
		u8 k_e0 = zx_page_slot_kind(0x000e0000U);
		u8 k_f0 = zx_page_slot_kind(0x000f0000U);
		u8 k_10 = zx_page_slot_kind(0x00100000U);
		u8 k_14 = zx_page_slot_kind(0x00140000U);
		bool early = (k_e0 == 0 && k_f0 == 0) &&
			     ((k_10 != 0 && k_14 != 0) ||
			      k_10 == 2 ||
			      (env_early_slot_a && k_14 == 2));

		g_2m.env_size = 0x00080000U;
		g_2m.verified = true;
		if (early) {
			g_2m.slot_a = 0x00100000U; g_2m.cfg_off = 0U;
			g_2m.slot_b = 0x00140000U; g_2m.cfg_size = 0U;
		} else {
			g_2m.slot_a = 0x000e0000U; g_2m.cfg_off = 0x00160000U;
			g_2m.slot_b = 0x00120000U; g_2m.cfg_size = 0x00020000U;
		}
	} else if (((got & 2U) && crcs[1] == scrc) || ((got & 1U) && crcs[0] == scrc)) {
		g_2m.slot_a = 0x00100000U; g_2m.slot_b = 0x00140000U;
		g_2m.cfg_off = 0x001a0000U; g_2m.cfg_size = 0x00060000U;
		g_2m.env_size = ((got & 2U) && crcs[1] == scrc) ? 0x00020000U : 0x00010000U;
		g_2m.verified = true;
	} else if ((got & 4U) && crcs[2] == scrc) {
		g_2m.slot_a = 0x00100000U; g_2m.slot_b = 0x00140000U;
		g_2m.cfg_off = 0x001c0000U; g_2m.cfg_size = 0x00040000U;
		g_2m.env_size = 0x00040000U; g_2m.verified = true;
	}

	/*
	 * Tail-slot layout detection (HX5-9saLite stock Stage-2 ends at 0x126660 so the
	 * classic 2m-512k Slot A/Slot B cannot be used): the only free 256 KiB window is
	 * [0x140000, 0x180000), which aliases the 2m-512k config pool block [0x160000, 0x180000).
	 * Keep classic 2m-512k whenever 0x0e0000 or 0x120000 already holds a valid ZWRT uImage.
	 * Otherwise switch to single tail-slot (Slot A = Slot B = 0x140000, cfg pool disabled)
	 * when either 0x140000 holds a verified ZWRT uImage (deployed) or 0x0e0000/0x100000/0x120000
	 * all hold dense non-FF factory Stage-2 while 0x140000 is virgin 0xFF (TTL RAM-boot).
	 */
	if (g_2m.verified && g_2m.env_size == 0x00080000U &&
	    g_2m.cfg_off == 0x00160000U && !env_early_slot_a) {
		u8 ok = 0, ff = 0, uimg = 0, dense = 0;
		u32 i;

		for (i = 0; i < 4U; i++) {
			u8 ecc = 0;
			u32 off = 0x000e0000U + i * 0x00020000U;

			if (!zx_spifc_read_page_raw(off / SPINAND_PAGE_SIZE, pg, 0, sizeof(pg), &ecc) &&
			    ecc != 2) {
				u32 k, non_ff = 0;

				ok |= BIT(i);
				for (k = 0; k < sizeof(pg); k++)
					non_ff += (pg[k] != 0xffU);
				if (!non_ff)
					ff |= BIT(i);
				else if (zx_page_is_valid_uimg(pg))
					uimg |= BIT(i);
				if (non_ff >= (sizeof(pg) / 2U))
					dense |= BIT(i);
			}
		}
		if (!(uimg & 5U) && (ok & 8U) &&
		    ((uimg & 8U) || ((dense & 7U) == 7U && (ff & 8U)))) {
			g_2m.slot_a = 0x00140000U;
			g_2m.slot_b = 0x00140000U;
			g_2m.cfg_off = 0;
			g_2m.cfg_size = 0;
			g_2m.tail_slot = true;
		}
	}
}

noinline const struct zx_mtd1_layout *zx_mtd1_layout(void)
{
	zx_ensure_2m_env_probed();
	return &g_2m;
}
#endif

noinline bool zx_spifc_range_is_writable(u32 flash_off, u32 len)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)flash_off; (void)len;
	return false;
#else
	u32 fence_end = zx_spifc_fence_end();

	if (!len)
		return false;
	if (flash_off < BOARD_FENCE_START || flash_off >= fence_end ||
	    len > (fence_end - flash_off))
		return false;
#if BOARD_RO_HOLE_END > BOARD_RO_HOLE_START
	if (
#if BOARD_SR1010_AES_FIT
	    !g_stage2_unlock &&
#endif
	    !(flash_off + len <= BOARD_RO_HOLE_START || flash_off >= BOARD_RO_HOLE_END))
		return false;
#endif
	if (zx_range_hits_ro_part(flash_off, len))
		return false;
	return true;
#endif
}

bool zx_nand_page_is_fenced_writable(u32 addr)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)addr;
	return false;
#else
	bool in_ro_hole = ((BOARD_RO_HOLE_END > BOARD_RO_HOLE_START) &&
#if BOARD_SR1010_AES_FIT
			   !g_stage2_unlock &&
#endif
			   (addr >= (BOARD_RO_HOLE_START / SPINAND_PAGE_SIZE)) &&
			   (addr < (BOARD_RO_HOLE_END / SPINAND_PAGE_SIZE))) ||
			  zx_range_hits_ro_part(addr * SPINAND_PAGE_SIZE, SPINAND_PAGE_SIZE);
	bool in_main_fence = !in_ro_hole &&
			     (addr >= ZWRT_FENCE_MIN_PAGE &&
			      addr < g_fence_max_page);
	bool in_uboot_slot = false;
	bool in_ded_bm = (BOARD_HAS_DEDICATED_BOOTMETA != 0) &&
			 (g_bm_unlock_max_page > g_bm_unlock_min_page &&
			  addr >= g_bm_unlock_min_page && addr < g_bm_unlock_max_page);
	bool in_cfg_pool = false;

#if ZWRT_USE_MTD1_CFG_POOL
	if (g_cfg_pool_unlock) {
		u32 cmin = ZWRT_CFG_POOL_OFF / SPINAND_PAGE_SIZE;
		u32 cmax = (ZWRT_CFG_POOL_OFF + ZWRT_CFG_POOL_SIZE) / SPINAND_PAGE_SIZE;
		if (addr >= cmin && addr < cmax)
			in_cfg_pool = true;
	}
#endif
	if (g_slot_unlock_max_page > g_slot_unlock_min_page &&
	    addr >= g_slot_unlock_min_page && addr < g_slot_unlock_max_page) {
		if ((addr - UBOOT_SLOT_A_PAGE) < UBOOT_SLOT_PAGES ||
		    (addr - UBOOT_SLOT_B_PAGE) < UBOOT_SLOT_PAGES)
			in_uboot_slot = true;
	}
	return in_main_fence || in_uboot_slot || in_ded_bm || in_cfg_pool;
#endif
}

#if ZX_HAS_SPIFC_DRIVER
/*
 * Lowest-level SPI transaction engine + permanent hardware fence gate
 * Reconstructed 1:1 from reference @ 0x81008420..0x81008764
 */
static noinline int sfc_xfer(u8 opcode, u8 addr_len, u32 addr, bool dummy,
		    u8 *rx_buf, const u8 *tx_buf, u32 data_len)
{
	u32 ctrl0, ctrl1 = 0, ctrl2 = 0, done = 0;
	int timeout;

#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	if (opcode == SPI_CMD_WREN || opcode == SPI_CMD_PROG_LOAD ||
	    opcode == 0x32U || opcode == 0x34U || opcode == 0x84U ||
	    opcode == SPI_CMD_PROG_EXEC || opcode == SPI_CMD_BLK_ERASE ||
	    (opcode == SPI_CMD_SET_FEAT && addr == FEAT_BLOCK_LOCK)) {
		printf("zwrt_nand: PROBE-RO hard-locked (refused op 0x%02x @ 0x%x)\n", opcode, addr);
		return -EROFS;
	}
#endif
	if (opcode == SPI_CMD_PROG_EXEC || opcode == SPI_CMD_BLK_ERASE) {
		if (!zx_nand_page_is_fenced_writable(addr)) {
			printf("zwrt_nand: FENCE refused op 0x%02x at page 0x%x (allowed [0x%x, 0x%x))\n",
			       opcode, addr, ZWRT_FENCE_MIN_PAGE, g_fence_max_page);
			return -EROFS;
		}
	}

	if ((g_info.flags & BIT(2)) && (addr_len == 0 && opcode == SPI_CMD_PAGE_READ ? true : dummy || addr_len == 3)) {
		if (opcode == SPI_CMD_PAGE_READ || opcode == SPI_CMD_PROG_EXEC || opcode == SPI_CMD_BLK_ERASE)
			addr &= 0xffffU;
	}

	for (timeout = 30000; timeout > 0; timeout--) {
		if (!(sfc_rd(SFC_START) & BIT(0)))
			break;
		udelay(1);
	}
	if (sfc_rd(SFC_START) & BIT(0))
		return -EBUSY;

	ctrl0 = (sfc_rd(SFC_CTRL0) & ~0x30U) | 0x1c440U;
	if (addr_len) {
		ctrl1 |= BIT(4);
		ctrl2 |= ((u32)(addr_len - 1) << 5);
	}
	if (dummy) {
		ctrl1 |= BIT(2);
		ctrl2 |= 0x1000U;
	}
	if (data_len)
		ctrl1 |= rx_buf ? BIT(1) : BIT(0);

	sfc_wr(SFC_CTRL0, ctrl0);
	sfc_wr(SFC_CTRL1, ctrl1);
	sfc_wr(SFC_CTRL2, ctrl2);
	sfc_wr(SFC_INT_CLR, 0xffU);
	sfc_wr(SFC_INT_RAW, 0xffU);
	sfc_wr(SFC_BYTE_NUM, data_len ? (data_len - 1) : 0);
	if (addr_len)
		sfc_wr(SFC_ADDR, addr);
	sfc_wr(SFC_INS, opcode);
	sfc_wr(SFC_START, 1);

	while (done < data_len) {
		u32 words = 0;

		if (rx_buf) {
			for (timeout = 30000; timeout > 0; timeout--) {
				words = (sfc_rd(SFC_FIFO_STATUS) >> 8) & 0x1f;
				if (words)
					break;
				udelay(1);
			}
			if (!words)
				return -ETIMEDOUT;
			while (words-- && done < data_len) {
				u32 w = sfc_rd(SFC_DATA);
				u32 n = min_t(u32, data_len - done, 4);
				memcpy(rx_buf + done, &w, n);
				done += n;
			}
		} else {
			for (timeout = 30000; timeout > 0; timeout--) {
				words = (sfc_rd(SFC_FIFO_STATUS) >> 16) & 0x1f;
				if (words)
					break;
				udelay(1);
			}
			if (!words)
				return -ETIMEDOUT;
			while (words-- && done < data_len) {
				u32 w = 0;
				u32 n = min_t(u32, data_len - done, 4);
				memcpy(&w, tx_buf + done, n);
				sfc_wr(SFC_DATA, w);
				done += n;
			}
		}
	}

	for (timeout = 100000; timeout > 0; timeout--) {
		u32 st = sfc_rd(SFC_INT_RAW);
		if (st & BIT(0)) {
			int idle_to;
			for (idle_to = 30000; idle_to > 0; idle_to--) {
				if (!(sfc_rd(SFC_START) & BIT(0)))
					break;
				udelay(1);
			}
			sfc_wr(SFC_INT_CLR, 0xffU);
			if (sfc_rd(SFC_START) & BIT(0))
				return -ETIMEDOUT;
			return (st & 0x36U) ? -EIO : 0;
		}
		udelay(1);
	}
	return -ETIMEDOUT;
}

static noinline int spinand_get_feat(u8 reg, u8 *val)
{
	return sfc_xfer(SPI_CMD_GET_FEAT, 1, reg, false, val, NULL, 1);
}

static noinline int spinand_set_feat(u8 reg, u8 val)
{
	return sfc_xfer(SPI_CMD_SET_FEAT, 1, reg, false, NULL, &val, 1);
}

static noinline int spinand_wait_oip(u8 *st_out, int max_loops)
{
	u8 st = 0;
	int i;

	for (i = 0; i < max_loops; i++) {
		int ret = spinand_get_feat(FEAT_STATUS, &st);
		if (ret)
			return ret;
		if (!(st & BIT(0))) {
			if (st_out)
				*st_out = st;
			return 0;
		}
		udelay(1);
	}
	return -ETIMEDOUT;
}

static noinline int spinand_select_die(u32 page)
{
	u8 die;
	int ret;

	if (!(g_info.flags & BIT(2)))
		return 0;
	die = (page >> 16) & 1;
	if (die == g_cur_die)
		return 0;
	ret = sfc_xfer(SPI_CMD_DIE_SEL, 1, die, false, NULL, NULL, 0);
	if (!ret)
		g_cur_die = die;
	return ret;
}

static __maybe_unused int spinand_unlock_die(void)
{
	u8 die_bit = BIT((g_cur_die == 0xffU) ? 0U : (g_cur_die & 1U));
	u8 lock = 0;
	int ret;

	if (g_die_unlocked_mask & die_bit)
		return 0;
	ret = spinand_get_feat(FEAT_BLOCK_LOCK, &lock);
	if (ret)
		return ret;
	if (!lock) {
		g_die_unlocked_mask |= die_bit;
		return 0;
	}
	if (g_info.flags & BIT(0)) {
		if ((ret = spinand_set_feat(FEAT_BLOCK_LOCK, lock | 0x02)))
			return ret;
		if ((ret = spinand_set_feat(FEAT_BLOCK_LOCK, (lock & 0x7f) | 0x02)))
			return ret;
	}
	ret = spinand_set_feat(FEAT_BLOCK_LOCK, 0x00);
	if (!ret)
		g_die_unlocked_mask |= die_bit;
	return ret;
}

/* Reconstructed 1:1 from reference 6-mode ECC status decoder @ 0x81008e34..0x81008f58 */
static u8 decode_ecc_status(u8 st)
{
	u8 v;

	switch (g_info.ecc_mode) {
	case 1:
		v = (st >> 4) & 7;
		if (v <= 3)
			return v;
		return (v == 5) ? 4 : 2;
	case 2:
		v = (st >> 4) & 3;
		if (v <= 1)
			return v;
		return (v == 3) ? 2 : 3;
	case 3:
		v = (st >> 4) & 7;
		if (v == 0)
			return 0;
		if (v == 7)
			return 2;
		return (v > 4) ? 4 : 3;
	case 4:
		v = (st >> 4) & 3;
		return (v <= 2) ? v : 2;
	case 5:
		v = st & 0x3c;
		if (v == 0)
			return 0;
		if (v == 0x30)
			return 3;
		return (v > 0x1f) ? 2 : 1;
	case 6:
		v = (st >> 4) & 0xf;
		return (v == 0) ? 0 : ((v <= 8) ? 1 : 2);
	default:
		return (st >> 4) & 3;
	}
}

static bool spinand_probe_tail_bbt_oob(void)
{
	u8 oob[64];
	u32 total_blks = zx_spifc_total_blks();
	u32 start_blk = (total_blks > 8U) ? (total_blks - 8U) : 0U;
	u32 blk, i;

	for (blk = start_blk; blk < total_blks; blk++) {
		u32 page = blk * SPINAND_PAGES_PER_BLK;
		u32 col = SPINAND_PAGE_SIZE;
		u8 st = 0;

		if (spinand_select_die(page))
			continue;
		if (sfc_xfer(SPI_CMD_PAGE_READ, 3, page, false, NULL, NULL, 0))
			continue;
		if (spinand_wait_oip(&st, 20000))
			continue;
		if (g_info.planes > 1 && (page & 0x40))
			col |= SPINAND_PLANE_COL_BIT;
		if (sfc_xfer(SPI_CMD_READ_CACHE, 2, col, true, oob, NULL, sizeof(oob)))
			continue;
		if ((oob[0] & oob[1]) != 0xff)
			continue;
		for (i = 2; i + 4 <= sizeof(oob); i++) {
			if (!memcmp(oob + i, "Bbt0", 4) || !memcmp(oob + i, "1tbB", 4))
				return true;
		}
	}
	return false;
}
#endif /* ZX_HAS_SPIFC_DRIVER */

static noinline void zx_nand_finish_init(u32 die_cap_end, bool is_denali)
{
	u32 chip_total = zx_spifc_flash_total();
	u32 bbt_cap = g_info.has_tail_bbt ? zx_spifc_bbt_guard_off() : chip_total;
	u32 dts_cap = (BOARD_DTS_FENCE_END > 0x00100000U &&
		       BOARD_DTS_FENCE_END <= chip_total) ?
		      BOARD_DTS_FENCE_END : bbt_cap;
	char detail[24];

	g_info.fence_end   = min_t(u32, die_cap_end, min_t(u32, dts_cap, bbt_cap));
	g_fence_max_page   = g_info.fence_end / SPINAND_PAGE_SIZE;
	g_info.initialized = true;

	if (is_denali)
		snprintf(detail, sizeof(detail), "ecc=%u-bit", g_info.denali_ecc_bits);
	else
		snprintf(detail, sizeof(detail), "timing=0x%08x", g_info.spifc_timing);

#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	printf("%s-NAND (PROBE-RO 100%% WRITE-LOCKED [0x%08x..0x%08x), tail_bbt=%s): %s (%02x:%02x:%02x, %u MiB, %s)\n",
	       is_denali ? "Denali" : "SPI", 0U, 0U,
#else
	printf("%s-NAND (FENCED [0x%08x..0x%08x), tail_bbt=%s): %s (%02x:%02x:%02x, %u MiB, %s)\n",
	       is_denali ? "Denali" : "SPI", ZWRT_FENCE_START, g_info.fence_end,
#endif
	       g_info.has_tail_bbt ? "yes-locked" : "none-ram-bbt",
	       g_info.model, g_info.id[0], g_info.id[1], g_info.id[2],
	       g_info.size_mib, detail);
}

int zx_spifc_init(void)
{
#if ZX_HAS_SPIFC_DRIVER
	u8 id_try[3][3];
	int mode, timeout;
	size_t i;
	const struct zx_spinand_chip_entry *matched = NULL;
#endif

	if (g_info.initialized)
		return 0;

	memset(&g_info, 0, sizeof(g_info));
	memset(g_bbt_probed, 0, sizeof(g_bbt_probed));
	memset(g_bbt_bad, 0, sizeof(g_bbt_bad));
#if ZX_HAS_SPIFC_DRIVER
	g_cur_die = 0xff;
	g_die_unlocked_mask = 0;
#endif

#if ZX_HAS_DENALI_DRIVER
	/*
	 * ZX279133 boot_ctrl@0x10e10170[1:0] runtime auto-alignment:
	 *   1 = Denali parallel NAND (4-bit/8-bit BCH ECC auto-snapshotted from Stage-1)
	 *   3 = SPI-NAND (SPIFC)
	 */
	{
		u32 bc = readl((void __iomem *)ZX_BOOT_CTRL_REG);

		g_info.boot_ctrl = bc;
		if ((bc & 0x3U) == 1U || BOARD_IS_ZX279131) {
			int dret = zx_denali_init(&g_info, bc);
			u32 total_blks, start_blk, blk, k;
			bool tail_bbt = (BOARD_HAS_DTS_TAIL_BBT != 0);

			if (dret)
				return dret;
			total_blks = zx_spifc_total_blks();
			start_blk  = (total_blks > 8U) ? (total_blks - 8U) : 0U;
			for (blk = start_blk; !tail_bbt && blk < total_blks; blk++) {
				u8 oob[64];

				if (zx_denali_read_page_raw(blk * SPINAND_PAGES_PER_BLK, oob,
							    SPINAND_PAGE_SIZE, sizeof(oob), NULL))
					continue;
				if ((oob[0] & oob[1]) != 0xff)
					continue;
				for (k = 2U; k + 4U <= sizeof(oob); k++) {
					if (!memcmp(oob + k, "Bbt0", 4) ||
					    !memcmp(oob + k, "1tbB", 4)) {
						tail_bbt = true;
						break;
					}
				}
			}
			g_info.has_tail_bbt = tail_bbt;
			zx_nand_finish_init(zx_spifc_flash_total(), true);
			return 0;
		}
	}
#endif

#if ZX_HAS_SPIFC_DRIVER
	g_info.spifc_ver = sfc_rd(SFC_VER);
	g_info.spifc_timing = sfc_rd(SFC_TIMING);
	if (g_info.spifc_ver != 0x01040000U)
		printf("zwrt_nand: note SPIFC ver=0x%08x (baseline 0x01040000)\n",
		       g_info.spifc_ver);

	writel(readl((void __iomem *)(ZX_LSP0_CRM_BASE + BOARD_SFC_CS_OFF)) & ~BOARD_SFC_CS_MASK,
	       (void __iomem *)(ZX_LSP0_CRM_BASE + BOARD_SFC_CS_OFF));
	sfc_wr(SFC_INT_EN, 0);
	sfc_wr(SFC_EN, 1);
	for (timeout = 30000; timeout > 0; timeout--) {
		if (sfc_rd(SFC_EN) & BIT(1))
			break;
		udelay(1);
	}
	if (!(sfc_rd(SFC_EN) & BIT(1))) {
		printf("zwrt_nand: SPIFC enable timeout\n");
		return -ETIMEDOUT;
	}

	for (mode = 0; mode < 3 && !matched; mode++) {
		int ret;
		if (mode == 0)
			ret = sfc_xfer(SPI_CMD_READ_ID, 1, 0, false, id_try[mode], NULL, 3);
		else if (mode == 1)
			ret = sfc_xfer(SPI_CMD_READ_ID, 0, 0, true, id_try[mode], NULL, 3);
		else
			ret = sfc_xfer(SPI_CMD_READ_ID, 0, 0, false, id_try[mode], NULL, 3);
		if (ret)
			continue;
		if (mode == 0)
			memcpy(g_info.id, id_try[0], 3);
		for (i = 0; i < ARRAY_SIZE(g_chip_table); i++) {
			const struct zx_spinand_chip_entry *c = &g_chip_table[i];
			if (c->mfr == id_try[mode][0] && c->dev == id_try[mode][1] &&
			    (!c->id3_valid || c->id3 == id_try[mode][2])) {
				matched = c;
				memcpy(g_info.id, id_try[mode], 3);
				break;
			}
		}
	}

	if (matched) {
		g_info.model    = matched->name;
		g_info.size_mib = matched->size_mib;
		g_info.oob_size = matched->oob_size;
		g_info.planes   = matched->planes;
		g_info.ecc_mode = matched->ecc_mode;
		g_info.flags    = matched->flags;
	} else {
		g_info.model    = "Unknown SPI-NAND";
		g_info.size_mib = (SPINAND_PAGE_SIZE >= 4096U) ? 512 : 256;
		g_info.oob_size = (SPINAND_PAGE_SIZE >= 4096U) ? 256 : 128;
		g_info.planes   = 1;
	}

	/* Keep FEAT_BLOCK_LOCK (0xa0) untouched during read-only init; unlock only on fenced write/erase */
	if (g_info.flags & BIT(2))
		spinand_select_die(0);

	if (!(g_info.flags & BIT(1))) {
		u8 cfg = 0;
		if (!spinand_get_feat(FEAT_CFG, &cfg)) {
			u8 want = cfg | BIT(4) | (g_info.id[0] == 0xef ? BIT(3) : 0);
			if (want != cfg)
				spinand_set_feat(FEAT_CFG, want);
		}
	}

	/* Live 2-die 0xC2 non-aliasing proof: if die 1 page 0 aliases die 0 Stage-1 SPL, clamp @ 128 MiB */
	{
		u32 die_cap_end = zx_spifc_flash_total();
		if (g_info.flags & BIT(2)) {
			u8 d[2][32] = { { 0 }, { 0 } }, st = 0;
			bool ok = true, alias = true;
			int die;

			for (die = 0; die < 2 && ok; die++) {
				u32 pg = die ? 0x10000U : 0U;

				ok = (!spinand_select_die(pg) &&
				      !sfc_xfer(SPI_CMD_PAGE_READ, 3, pg, false, NULL, NULL, 0) &&
				      !spinand_wait_oip(&st, 20000) &&
				      !sfc_xfer(SPI_CMD_READ_CACHE, 2, 0, true, d[die], NULL, sizeof(d[0])));
			}
			if (ok)
				alias = (!memcmp(d[0], d[1], sizeof(d[0])) &&
					 (!memcmp(d[0] + 0x10, "133s", 4) || !memcmp(d[0] + 0x10, "132s", 4)));
			spinand_select_die(0);
			if (alias) {
				g_info.flags &= ~BIT(2);
				die_cap_end = 0x08000000U;
				printf("zwrt_nand: 0xC2 alias -> clamp 0x08000000\n");
			}
		}
		g_info.has_tail_bbt = (BOARD_HAS_DTS_TAIL_BBT != 0) || spinand_probe_tail_bbt_oob();
		zx_nand_finish_init(die_cap_end, false);
	}
	return 0;
#else
	printf("zwrt_nand: SPI-NAND driver disabled on Denali-only build (boot_ctrl=0x%08x)\n",
	       g_info.boot_ctrl);
	return -ENODEV;
#endif
}

void zx_spifc_read_jedec4(u8 id_addr0[4], u8 id_dummy[4])
{
	if (!g_info.initialized)
		zx_spifc_init();
	memset(id_addr0, 0, 4);
	memset(id_dummy, 0, 4);
#if ZX_HAS_DENALI_DRIVER
	if (g_info.is_denali) {
		zx_denali_read_jedec4(id_addr0, id_dummy);
		return;
	}
#endif
#if ZX_HAS_SPIFC_DRIVER
	(void)sfc_xfer(SPI_CMD_READ_ID, 1, 0, false, id_addr0, NULL, 4);
	(void)sfc_xfer(SPI_CMD_READ_ID, 0, 0, true, id_dummy, NULL, 4);
#endif
}

const struct zx_spinand_info *zx_spifc_get_info(void)
{
	if (!g_info.initialized)
		zx_spifc_init();
	return &g_info;
}

void zx_spifc_quiesce_for_linux(void)
{
#if ZX_HAS_SPIFC_DRIVER
	u8 st = 0;
	int dies, d, timeout;
#endif

	if (!g_info.initialized)
		return;
#if ZX_HAS_DENALI_DRIVER
	if (g_info.is_denali) {
		zx_denali_quiesce_for_linux();
		return;
	}
#endif
#if ZX_HAS_SPIFC_DRIVER
	spinand_wait_oip(&st, 20000);

	if (!(g_info.flags & BIT(1))) {
		dies = (g_info.flags & BIT(2)) ? 2 : 1;
		for (d = dies - 1; d >= 0; d--) {
			u8 cfg = 0;
			spinand_select_die((u32)d << 16);
			if (!spinand_get_feat(FEAT_CFG, &cfg)) {
				u8 want = cfg | BIT(4) | (g_info.id[0] == 0xef ? BIT(3) : 0);
				if (want != cfg)
					spinand_set_feat(FEAT_CFG, want);
			}
		}
	}

	for (timeout = 10000; timeout > 0; timeout--) {
		if (!(sfc_rd(SFC_START) & BIT(0)))
			break;
		udelay(1);
	}
	sfc_wr(SFC_INT_EN, 0);
	sfc_wr(SFC_INT_CLR, 0xffU);
	g_die_unlocked_mask = 0;
#endif
}

noinline int zx_spifc_read_page_raw(u32 page, u8 *buf, u32 col, u32 len, u8 *ecc_level_out)
{
#if ZX_HAS_SPIFC_DRIVER
	u8 st = 0;
#endif
	int ret;

	if (!g_info.initialized && (ret = zx_spifc_init()))
		return ret;
#if ZX_HAS_DENALI_DRIVER
	if (g_info.is_denali)
		return zx_denali_read_page_raw(page, buf, col, len, ecc_level_out);
#endif
#if ZX_HAS_SPIFC_DRIVER
	if (col > SPINAND_PAGE_SIZE + g_info.oob_size ||
	    len > (SPINAND_PAGE_SIZE + g_info.oob_size) - col)
		return -EINVAL;
	if ((ret = spinand_select_die(page)))
		return ret;
	if ((ret = sfc_xfer(SPI_CMD_PAGE_READ, 3, page, false, NULL, NULL, 0)))
		return ret;
	if ((ret = spinand_wait_oip(&st, 20000)))
		return ret;
	if (ecc_level_out)
		*ecc_level_out = decode_ecc_status(st);
	if (g_info.planes > 1 && (page & 0x40))
		col |= SPINAND_PLANE_COL_BIT;
	return sfc_xfer(SPI_CMD_READ_CACHE, 2, col, true, buf, NULL, len);
#else
	return -ENODEV;
#endif
}

noinline int zx_spifc_block_is_bad(u32 blk)
{
	u8 oob_mark[2] = { 0xff, 0xff };
	u32 byte_idx, bit_idx;
	bool is_bad;

	if (blk >= SPINAND_TOTAL_BLKS)
		return 1;
	byte_idx = blk >> 3;
	bit_idx  = blk & 7;
	if (g_bbt_probed[byte_idx] & BIT(bit_idx))
		return (g_bbt_bad[byte_idx] >> bit_idx) & 1;

	if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK, oob_mark, SPINAND_PAGE_SIZE, 2, NULL))
		is_bad = true;
	else
		is_bad = ((oob_mark[0] & oob_mark[1]) != 0xff);

	g_bbt_probed[byte_idx] |= BIT(bit_idx);
	if (is_bad)
		g_bbt_bad[byte_idx] |= BIT(bit_idx);
	else
		g_bbt_bad[byte_idx] &= ~BIT(bit_idx);
	return is_bad ? 1 : 0;
}

#define ZX_NAND_MAX_CONSEC_BAD 4U

#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION) && ZX_HAS_SPIFC_DRIVER
static u8 g_bad_mark_buf[SPINAND_PAGE_SIZE + 64] __attribute__((aligned(8)));
#endif
static u8 g_raw_page_buf[SPINAND_PAGE_SIZE] __attribute__((aligned(8)));
static u8 g_raw_verify_buf[SPINAND_PAGE_SIZE] __attribute__((aligned(8)));

int zx_spifc_mark_block_bad(u32 blk)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)blk; return -EROFS;
#else
#if ZX_HAS_SPIFC_DRIVER
	u8 *page_buf = g_bad_mark_buf;
	u32 page = blk * SPINAND_PAGES_PER_BLK;
	u32 col = 0;
	u8 st = 0;
#endif

	if (blk >= SPINAND_TOTAL_BLKS ||
	    !zx_spifc_range_is_writable(blk * SPINAND_BLK_SIZE, SPINAND_BLK_SIZE))
		return -EROFS;
	if (blk < SPINAND_TOTAL_BLKS) {
		g_bbt_probed[blk >> 3] |= BIT(blk & 7);
		g_bbt_bad[blk >> 3] |= BIT(blk & 7);
	}
#if ZX_HAS_DENALI_DRIVER
	if (g_info.is_denali)
		return zx_denali_mark_block_bad(blk);
#endif
#if ZX_HAS_SPIFC_DRIVER
	memset(page_buf, 0xff, sizeof(g_bad_mark_buf));
	page_buf[SPINAND_PAGE_SIZE] = 0x00;
	page_buf[SPINAND_PAGE_SIZE + 1] = 0x00;
	if (g_info.planes > 1 && (page & 0x40))
		col |= SPINAND_PLANE_COL_BIT;
	spinand_select_die(page);
	spinand_unlock_die();
	sfc_xfer(SPI_CMD_WREN, 0, 0, false, NULL, NULL, 0);
	sfc_xfer(SPI_CMD_PROG_LOAD, 2, col, false, NULL, page_buf, SPINAND_PAGE_SIZE + 2);
	sfc_xfer(SPI_CMD_PROG_EXEC, 3, page, false, NULL, NULL, 0);
	return spinand_wait_oip(&st, 20000);
#else
	return -ENODEV;
#endif
#endif
}

noinline int zx_spifc_erase_block_raw(u32 blk)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)blk; return -EROFS;
#else
#if ZX_HAS_SPIFC_DRIVER
	u32 page = blk * SPINAND_PAGES_PER_BLK;
	u8 st = 0;
#endif
	int ret;

	if (!g_info.initialized && (ret = zx_spifc_init()))
		return ret;
#if ZX_HAS_DENALI_DRIVER
	if (g_info.is_denali)
		return zx_denali_erase_block_raw(blk);
#endif
#if ZX_HAS_SPIFC_DRIVER
	if ((ret = spinand_select_die(page)) || (ret = spinand_unlock_die()))
		return ret;
	if ((ret = sfc_xfer(SPI_CMD_WREN, 0, 0, false, NULL, NULL, 0)))
		return ret;
	if ((ret = sfc_xfer(SPI_CMD_BLK_ERASE, 3, page, false, NULL, NULL, 0)))
		return ret;
	if ((ret = spinand_wait_oip(&st, 50000)))
		return ret;
	return (st & BIT(2)) ? -EIO : 0;
#else
	return -ENODEV;
#endif
#endif
}

noinline int zx_spifc_write_page_raw(u32 page, const u8 *buf)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)page; (void)buf; return -EROFS;
#else
#if ZX_HAS_SPIFC_DRIVER
	u32 col = 0;
	u8 st = 0;
#endif
	int ret;

	if (!g_info.initialized && (ret = zx_spifc_init()))
		return ret;
#if ZX_HAS_DENALI_DRIVER
	if (g_info.is_denali)
		return zx_denali_write_page_raw(page, buf);
#endif
#if ZX_HAS_SPIFC_DRIVER
	if ((ret = spinand_select_die(page)) || (ret = spinand_unlock_die()))
		return ret;
	if (g_info.planes > 1 && (page & 0x40))
		col |= SPINAND_PLANE_COL_BIT;
	if ((ret = sfc_xfer(SPI_CMD_WREN, 0, 0, false, NULL, NULL, 0)))
		return ret;
	if ((ret = sfc_xfer(SPI_CMD_PROG_LOAD, 2, col, false, NULL, buf, SPINAND_PAGE_SIZE)))
		return ret;
	if ((ret = sfc_xfer(SPI_CMD_PROG_EXEC, 3, page, false, NULL, NULL, 0)))
		return ret;
	if ((ret = spinand_wait_oip(&st, 50000)))
		return ret;
	return (st & BIT(3)) ? -EIO : 0;
#else
	return -ENODEV;
#endif
#endif
}

noinline int zx_nand_read_skip_bad(u32 part_off, u32 part_span, u8 *dst, u32 len)
{
	u8 page_buf[SPINAND_PAGE_SIZE];
	u32 cur_off = part_off;
	u32 end_off = part_off + part_span;
	u32 done = 0;
	u32 checked_good_blk = 0xffffffffU;

	while (done < len) {
		u32 blk = cur_off / SPINAND_BLK_SIZE;
		u32 in_blk = cur_off % SPINAND_BLK_SIZE;
		u32 page, chunk;
		u8 ecc = 0;
		int ret;

		if (cur_off >= end_off)
			return -ENOSPC;
		if (blk != checked_good_blk) {
			if (zx_spifc_block_is_bad(blk)) {
				cur_off = (blk + 1) * SPINAND_BLK_SIZE;
				continue;
			}
			checked_good_blk = blk;
		}
		page = blk * SPINAND_PAGES_PER_BLK + (in_blk / SPINAND_PAGE_SIZE);
		chunk = min_t(u32, len - done, SPINAND_PAGE_SIZE - (in_blk % SPINAND_PAGE_SIZE));
		ret = zx_spifc_read_page_raw(page, page_buf, 0, SPINAND_PAGE_SIZE, &ecc);
		if (ret || ecc == 2)
			return -EIO;
		memcpy(dst + done, page_buf + (in_blk % SPINAND_PAGE_SIZE), chunk);
		done += chunk;
		cur_off += chunk;
	}
	return 0;
}

/* --- Fenced 128 KiB Read-Modify-Erase-Write Byte/Sector Patcher (`[0x01700000..fence_end)`) --- */
static inline bool page_is_all_ff(const u8 *p)
{
	return zx_buf_all_ff(p, SPINAND_PAGE_SIZE);
}

int zx_nand_patch_bytes(u32 flash_off, const u8 *data, u32 len, u32 *blks_touched_out)
{
	u32 fence_end = zx_spifc_fence_end();
	u32 done = 0, touched = 0;
	u8 verify_buf[SPINAND_PAGE_SIZE];

	if (!data || !len || len > 0x40000U)
		return -EINVAL;
	if (!zx_spifc_range_is_writable(flash_off, len))
		return -EROFS;
	(void)fence_end;

	while (done < len) {
		u32 cur_off = flash_off + done;
		u32 blk     = cur_off / SPINAND_BLK_SIZE;
		u32 in_blk  = cur_off % SPINAND_BLK_SIZE;
		u32 chunk   = min_t(u32, len - done, SPINAND_BLK_SIZE - in_blk);
		u32 base_pg = blk * SPINAND_PAGES_PER_BLK;
		u32 p;

		zx_wdt_pet_all();
		if (zx_spifc_block_is_bad(blk))
			return -EIO;

		for (p = 0; p < SPINAND_PAGES_PER_BLK; p++) {
			u8 ecc = 0;
			if (zx_spifc_read_page_raw(base_pg + p,
						   g_rmw_blk_buf + p * SPINAND_PAGE_SIZE,
						   0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2)
				return -EIO;
		}

		if (memcmp(g_rmw_blk_buf + in_blk, data + done, chunk) != 0) {
			memcpy(g_rmw_blk_buf + in_blk, data + done, chunk);
			if (zx_spifc_erase_block_raw(blk))
				return -EIO;
			for (p = 0; p < SPINAND_PAGES_PER_BLK; p++) {
				const u8 *src = g_rmw_blk_buf + p * SPINAND_PAGE_SIZE;
				u8 ecc = 0;

				if (page_is_all_ff(src))
					continue;
				if (zx_spifc_write_page_raw(base_pg + p, src) ||
				    zx_spifc_read_page_raw(base_pg + p, verify_buf, 0, SPINAND_PAGE_SIZE, &ecc) ||
				    ecc == 2 || memcmp(src, verify_buf, SPINAND_PAGE_SIZE))
					return -EIO;
			}
			touched++;
		}
		done += chunk;
	}

	/* If G76P metadata blocks were modified via hex patcher, reload active table on next query */
	if (flash_off < (ZWRT_ZWPT_BLK_END * SPINAND_BLK_SIZE) &&
	    (flash_off + len) > (ZWRT_ZWPT_BLK_START * SPINAND_BLK_SIZE))
		g_parts_loaded = false;

	if (blks_touched_out)
		*blks_touched_out = touched;
	return 0;
}

int zx_nand_erase_range_fenced(u32 flash_off, u32 len, u32 *erased_out, u32 *skipped_bad_out)
{
	u32 fence_end = zx_spifc_fence_end();
	u32 cur_blk, end_blk, erased = 0, bad = 0;

	if (!len || (flash_off & (SPINAND_BLK_SIZE - 1)) || (len & (SPINAND_BLK_SIZE - 1)))
		return -EINVAL;
	if (!zx_spifc_range_is_writable(flash_off, len))
		return -EROFS;
	(void)fence_end;

	cur_blk = flash_off / SPINAND_BLK_SIZE;
	end_blk = (flash_off + len) / SPINAND_BLK_SIZE;
	for (; cur_blk < end_blk; cur_blk++) {
		zx_wdt_pet_all();
		if (zx_spifc_block_is_bad(cur_blk)) {
			bad++;
			continue;
		}
		if (zx_spifc_erase_block_raw(cur_blk))
			return -EIO;
		erased++;
	}
	if (flash_off < (ZWRT_ZWPT_BLK_END * SPINAND_BLK_SIZE) &&
	    (flash_off + len) > (ZWRT_ZWPT_BLK_START * SPINAND_BLK_SIZE))
		g_parts_loaded = false;
	if (erased_out)
		*erased_out = erased;
	if (skipped_bad_out)
		*skipped_bad_out = bad;
	return 0;
}

/* --- G76P Partition Manager (aligned 1:1 to G7615AV5 g7615av5.dtb: 16 MiB kernel + 217 MiB ubi) --- */
static const struct zwrt_part_desc g_board_def_parts[BOARD_USER_PART_COUNT] = {
	BOARD_USER_PART_ITEMS
};

static void zwpt_set_default_ram(void)
{
	u32 fence_end = zx_spifc_fence_end();
	u32 i;

	memset(&g_active_parts, 0, sizeof(g_active_parts));
	memcpy(g_active_parts.magic, "ZWPT", 4);
	g_active_parts.version = 1;
	g_active_parts.count = BOARD_USER_PART_COUNT;
	for (i = 0; i < BOARD_USER_PART_COUNT; i++) {
		u32 off = g_board_def_parts[i].offset;
		u32 sz  = g_board_def_parts[i].size;
		if (off + sz > fence_end && fence_end > off)
			sz = fence_end - off;
		strlcpy(g_active_parts.parts[i].name, g_board_def_parts[i].name,
			sizeof(g_active_parts.parts[i].name));
		g_active_parts.parts[i].offset = off;
		g_active_parts.parts[i].size   = sz;
	}
	g_parts_custom = false;
}

#if ZWRT_USE_MTD1_CFG_POOL
static u32 zx_cfg_pool_probe_blks(u32 out_blks[3])
{
	u32 i, n = 0;

#if BOARD_NAND_PAGE_SIZE != 2048U && !(BOARD_NAND_PAGE_SIZE == 4096U && BOARD_MTD1_SIZE == 0x00300000U)
	(void)out_blks; (void)i;
	return 0;
#endif
#if BOARD_MTD1_SIZE == 0x00100000U
	(void)out_blks; (void)i;
	return 0;
#endif
#if BOARD_MTD1_SIZE == 0x00200000U
	if (!zx_mtd1_layout_verified() || g_2m.tail_slot)
		return 0;
#endif
	/*
	 * Reverse-priority allocation across mtd1 tail [ZWRT_CFG_BLK_MAX-1 .. ZWRT_CFG_BLK_MIN]
	 * (3 MiB: Blk 23 -> 22 -> 21; 2 MiB: Blk 15 -> 14 -> 13) with SOBS v1.0
	 * foreign-data protection on ALL 3 blocks: never adopt any block whose page 0
	 * is unreadable or holds non-0xFF foreign bytes without a valid CRC32 G76P/ZWPT header.
	 */
	u32 blk_min = ZWRT_CFG_POOL_OFF / SPINAND_BLK_SIZE;
	u32 blk_max = (ZWRT_CFG_POOL_OFF + ZWRT_CFG_POOL_SIZE) / SPINAND_BLK_SIZE;
	u32 pool_cnt = (blk_max > blk_min) ? (blk_max - blk_min) : 0U;
	if (pool_cnt > 3U)
		pool_cnt = 3U;
	for (i = 0; i < pool_cnt; i++) {
		u32 blk = (blk_max - 1U) - i;
		u8 pg[sizeof(struct zwpt_table)];
		u8 ecc = 0;

		if (zx_spifc_block_is_bad(blk))
			continue;
		if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK, pg, 0, sizeof(pg), &ecc) || ecc == 2)
			continue;
		if (!zx_buf_all_ff(pg, sizeof(pg))) {
			struct zwpt_table cand;
			u32 crc;

			memcpy(&cand, pg, sizeof(cand));
			if ((memcmp(cand.magic, "G76P", 4) && memcmp(cand.magic, "ZWPT", 4)) ||
			    cand.version != 1 || cand.count < 1 || cand.count > ZWPT_MAX_PARTS)
				continue;
			crc = crc32(0, (const u8 *)&cand, offsetof(struct zwpt_table, crc32));
			if (crc != cand.crc32)
				continue;
		}
		if (out_blks)
			out_blks[n] = blk;
		n++;
	}
	return n;
}

static bool zx_cfg_pool_scan_blk(u32 blk, u8 *buf, struct zwpt_table *best, u32 *best_seq, bool *found)
{
	u32 p;
	bool any = false;

	for (p = 0; p < SPINAND_PAGES_PER_BLK; p++) {
		struct zwpt_table cand;
		u8 ecc = 0;
		u32 crc;

		if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK + p, buf, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2)
			continue;
		if (buf[0] == 0xff && buf[1] == 0xff)
			break;
		memcpy(&cand, buf, sizeof(cand));
		if ((memcmp(cand.magic, "ZWPT", 4) && memcmp(cand.magic, "G76P", 4)) || cand.version != 1 ||
		    cand.count < 1 || cand.count > ZWPT_MAX_PARTS)
			continue;
		crc = crc32(0, (const u8 *)&cand, offsetof(struct zwpt_table, crc32));
		if (crc != cand.crc32)
			continue;
		if (!*found || cand.seq > *best_seq) {
			*best = cand;
			*best_seq = cand.seq;
			*found = true;
			any = true;
		}
	}
	return any;
}
#endif

u32 zx_cfg_pool_good_blks(void)
{
#if ZWRT_USE_MTD1_CFG_POOL
	u32 blks[3];
	return zx_cfg_pool_probe_blks(blks);
#else
	return 0;
#endif
}

static int zwpt_commit_table(struct zwpt_table *next);

static noinline void zwpt_ensure_loaded(void)
{
	u8 buf[SPINAND_PAGE_SIZE];
	u32 blk, best_seq = 0;
	bool found = false;

	if (g_parts_loaded)
		return;
	zwpt_set_default_ram();
	g_parts_loaded = true;

#if ZWRT_USE_MTD1_CFG_POOL
	{
		u32 blks[3], n = zx_cfg_pool_probe_blks(blks), i;
		struct zwpt_table best;

		memset(&best, 0, sizeof(best));
		for (i = 0; i < n; i++)
			(void)zx_cfg_pool_scan_blk(blks[i], buf, &best, &best_seq, &found);
		if (found) {
			g_active_parts = best;
			g_parts_custom = true;
			return;
		}
		/* One-time RO fallback & migration from legacy M6.17 0x01980000 */
		for (blk = ZWRT_LEGACY_G76P_BLK_START; blk < ZWRT_LEGACY_G76P_BLK_END; blk++) {
			if (!zx_spifc_block_is_bad(blk))
				(void)zx_cfg_pool_scan_blk(blk, buf, &best, &best_seq, &found);
		}
		if (found) {
			g_active_parts = best;
			g_parts_custom = true;
#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
			if (n > 0 && !zwpt_commit_table(&best))
				printf("zwrt_nand: migrated legacy G76P (seq=%u) -> mtd1 Blk %u\n",
				       best.seq, blks[0]);
#endif
		}
	}
#else
	for (blk = ZWRT_ZWPT_BLK_START; blk < ZWRT_ZWPT_BLK_END; blk++) {
		u32 p;
		if (zx_spifc_block_is_bad(blk))
			continue;
		for (p = 0; p < SPINAND_PAGES_PER_BLK; p++) {
			struct zwpt_table cand;
			u8 ecc = 0;
			u32 crc;

			if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK + p, buf, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2)
				continue;
			if (buf[0] == 0xff && buf[1] == 0xff)
				break;
			memcpy(&cand, buf, sizeof(cand));
			if ((memcmp(cand.magic, "ZWPT", 4) && memcmp(cand.magic, "G76P", 4)) || cand.version != 1 ||
			    cand.count < 1 || cand.count > ZWPT_MAX_PARTS)
				continue;
			crc = crc32(0, (const u8 *)&cand, offsetof(struct zwpt_table, crc32));
			if (crc != cand.crc32)
				continue;
			if (!found || cand.seq > best_seq) {
				g_active_parts = cand;
				best_seq = cand.seq;
				found = true;
				g_parts_custom = true;
			}
		}
	}
#endif
}

const char *zwpt_active_layout_name(void)
{
	u32 ko = 0, ks = 0, uo = 0, us = 0;

	zwpt_ensure_loaded();
	if (!g_parts_custom)
		return BOARD_LAYOUT_NAME;
	if (zwpt_get_part("kernel", &ko, &ks) && !zwpt_get_part("ubi", &uo, &us))
		return "openwrt-single-ubi";
#if ZWRT_USE_MTD1_CFG_POOL
	if (!zwpt_get_part("kernel", &ko, &ks) && !zwpt_get_part("ubi", &uo, &us)) {
		if (ko == 0x00d00000U && ks == 0x01000000U && uo == 0x01d00000U)
			return "unified-242m";
		if (ko == 0x00d00000U && ks == 0x00c00000U && uo == 0x01a00000U)
			return "zwrt-full";
	}
#endif
	return "custom-zwpt";
}

noinline int zwpt_get_part(const char *name, u32 *off_out, u32 *size_out)
{
	u32 i;

	if (!name)
		return -EINVAL;
	zwpt_ensure_loaded();
	for (i = 0; i < g_active_parts.count; i++) {
		if (!strcmp(g_active_parts.parts[i].name, name)) {
			if (off_out)
				*off_out = g_active_parts.parts[i].offset;
			if (size_out)
				*size_out = g_active_parts.parts[i].size;
			return 0;
		}
	}
	return -ENOENT;
}

noinline void zwpt_get_table(struct zwpt_table *out, bool *is_custom)
{
	zwpt_ensure_loaded();
	if (out)
		*out = g_active_parts;
	if (is_custom)
		*is_custom = g_parts_custom;
}

bool zx_bootmeta_overlaps_live_kernel(void)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	return true;
#else
	u8 probe[16];
	u32 blk;

#if BOARD_HAS_DEDICATED_BOOTMETA
	if (ZWRT_BOOTMETA_OFF < BOARD_FENCE_START ||
	    (ZWRT_BOOTMETA_OFF + ZWRT_BOOTMETA_SIZE) > zx_spifc_fence_end())
		return true;
#else
	{
		u8 hdr[160];
		u32 good_blks = 0, klen = 0, magic;

		if (!zx_spifc_range_is_writable(ZWRT_BOOTMETA_OFF, ZWRT_BOOTMETA_SIZE))
			return true;
		for (blk = BOARD_DEF_KERN_OFF / SPINAND_BLK_SIZE; blk < ZWRT_ZWBM_BLK_START; blk++)
			if (!zx_spifc_block_is_bad(blk))
				good_blks++;
		if (!zx_nand_read_skip_bad(BOARD_DEF_KERN_OFF, SPINAND_BLK_SIZE * 4U, hdr, sizeof(hdr))) {
			magic = be32_to_cpup((const __be32 *)hdr);
			if (magic == 0xd00dfeedU)
				klen = be32_to_cpup((const __be32 *)(hdr + 4));
			else if (magic == 0x27051956U)
				klen = 64U + be32_to_cpup((const __be32 *)(hdr + 12));
			else if (!memcmp(hdr, "ZXBOOT", 6) && be32_to_cpup((const __be32 *)(hdr + 0x40)) == 0xd00dfeedU)
				klen = 0x40U + be32_to_cpup((const __be32 *)(hdr + 0x44));
			if (klen > good_blks * SPINAND_BLK_SIZE && klen <= BOARD_DEF_KERN_SIZE)
				return true;
		}
	}
#endif
	for (blk = ZWRT_ZWBM_BLK_START; blk < ZWRT_ZWPT_BLK_END; blk++) {
		if (zx_spifc_block_is_bad(blk))
			continue;
		if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK, probe, 0, sizeof(probe), NULL))
			return true;
		if (probe[0] == 0xffU && probe[1] == 0xffU && probe[2] == 0xffU && probe[3] == 0xffU)
			continue;
		if (memcmp(probe, "ZWBM", 4) && memcmp(probe, "ZWPT", 4) && memcmp(probe, "G76M", 4) && memcmp(probe, "G76P", 4))
			return true;
	}
	return false;
#endif
}

static int zwpt_commit_table(struct zwpt_table *next)
{
	u8 page_buf[SPINAND_PAGE_SIZE];
	u32 blk, wrote = 0;

#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)next; (void)page_buf; (void)blk; (void)wrote;
	return -EROFS;
#elif ZWRT_USE_MTD1_CFG_POOL
	{
		u32 blks[3], n = zx_cfg_pool_probe_blks(blks), i, p;
		u32 latest_blk = ~0U, best_seq = 0;
		bool has_latest = false;
		u8 probe[sizeof(struct zwpt_table)];
		u8 vbuf[sizeof(struct zwpt_table)];

		if (!n)
			return -ENOSPC;
		/* Identify block holding highest valid seq so full-pool rotation preserves power-fail atomicity */
		for (i = 0; i < n; i++) {
			struct zwpt_table tmp;
			u32 tmp_seq = best_seq;
			bool tmp_found = has_latest;
			u8 scan_buf[SPINAND_PAGE_SIZE];

			if (zx_cfg_pool_scan_blk(blks[i], scan_buf, &tmp, &tmp_seq, &tmp_found)) {
				best_seq = tmp_seq;
				has_latest = true;
				latest_blk = blks[i];
			}
		}

		next->crc32 = crc32(0, (const u8 *)next, offsetof(struct zwpt_table, crc32));
		memset(page_buf, 0xff, sizeof(page_buf));
		memcpy(page_buf, next, sizeof(*next));

		g_cfg_pool_unlock = true;
		/* 64-page 0-erase sequential append with read-back verify & failover across healthy blocks */
		for (i = 0; i < n && !wrote; i++) {
			blk = blks[i];
			for (p = 0; p < SPINAND_PAGES_PER_BLK; p++) {
				u8 ecc = 0;

				if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK + p, probe, 0, sizeof(probe), &ecc))
					continue;
				if (ecc != 2 && zx_buf_all_ff(probe, sizeof(probe))) {
					u32 pg_idx = blk * SPINAND_PAGES_PER_BLK + p;

					if (!zx_spifc_write_page_raw(pg_idx, page_buf) &&
					    !zx_spifc_read_page_raw(pg_idx, vbuf, 0, sizeof(vbuf), &ecc) &&
					    ecc != 2 && !memcmp(vbuf, next, sizeof(*next)))
						wrote = 1;
					break;
				}
			}
		}
		/* Pool full: erase a non-latest block first for power-fail atomicity, then fall back to latest */
		for (i = 0; i < n && !wrote; i++) {
			u8 ecc = 0;

			blk = blks[i];
			if (n > 1U && has_latest && blk == latest_blk)
				continue;
			if (!zx_spifc_erase_block_raw(blk) &&
			    !zx_spifc_write_page_raw(blk * SPINAND_PAGES_PER_BLK, page_buf) &&
			    !zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK, vbuf, 0, sizeof(vbuf), &ecc) &&
			    ecc != 2 && !memcmp(vbuf, next, sizeof(*next)))
				wrote = 1;
		}
		if (!wrote && has_latest) {
			u8 ecc = 0;

			if (!zx_spifc_erase_block_raw(latest_blk) &&
			    !zx_spifc_write_page_raw(latest_blk * SPINAND_PAGES_PER_BLK, page_buf) &&
			    !zx_spifc_read_page_raw(latest_blk * SPINAND_PAGES_PER_BLK, vbuf, 0, sizeof(vbuf), &ecc) &&
			    ecc != 2 && !memcmp(vbuf, next, sizeof(*next)))
				wrote = 1;
		}
		g_cfg_pool_unlock = false;
		if (!wrote)
			return -EIO;
		g_active_parts = *next;
		g_parts_custom = true;
		return 0;
	}
#else
	if (zx_bootmeta_overlaps_live_kernel())
		return -ENOSPC;
	next->crc32 = crc32(0, (const u8 *)next, offsetof(struct zwpt_table, crc32));
	memset(page_buf, 0xff, sizeof(page_buf));
	memcpy(page_buf, next, sizeof(*next));

	zx_spifc_set_bootmeta_unlock(true);
	for (blk = ZWRT_ZWPT_BLK_START; blk < ZWRT_ZWPT_BLK_END && wrote < 2; blk++) {
		if (zx_spifc_block_is_bad(blk))
			continue;
		if (zx_spifc_erase_block_raw(blk))
			continue;
		if (!zx_spifc_write_page_raw(blk * SPINAND_PAGES_PER_BLK, page_buf))
			wrote++;
	}
	zx_spifc_set_bootmeta_unlock(false);
	if (!wrote)
		return -EIO;
	g_active_parts = *next;
	g_parts_custom = true;
	return 0;
#endif
}

int zwpt_apply_preset(const char *preset_name)
{
	struct zwpt_table next;
	u32 blk, fence_end = zx_spifc_fence_end();

	zwpt_ensure_loaded();
	if (!strcmp(preset_name, "reset")) {
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
		(void)blk;
		return -EROFS;
#elif ZWRT_USE_MTD1_CFG_POOL
		u32 blks[3], n = zx_cfg_pool_probe_blks(blks), i;
		g_cfg_pool_unlock = true;
		for (i = 0; i < n; i++)
			zx_spifc_erase_block_raw(blks[i]);
		g_cfg_pool_unlock = false;
		(void)blk;
#else
		if (zx_bootmeta_overlaps_live_kernel())
			return -ENOSPC;
		zx_spifc_set_bootmeta_unlock(true);
		for (blk = ZWRT_ZWPT_BLK_START; blk < ZWRT_ZWPT_BLK_END; blk++)
			if (!zx_spifc_block_is_bad(blk))
				zx_spifc_erase_block_raw(blk);
		zx_spifc_set_bootmeta_unlock(false);
#endif
		zwpt_set_default_ram();
		g_parts_custom = false;
		return 0;
	}

	memset(&next, 0, sizeof(next));
	memcpy(next.magic, "ZWPT", 4);
	next.version = 1;
	next.seq = g_active_parts.seq + 1;

#if ZWRT_USE_MTD1_CFG_POOL
	if (!strcmp(preset_name, "unified-242m") && BOARD_FENCE_START <= 0x00d00000U) {
		if (fence_end <= 0x01d00000U || !zx_spifc_range_is_writable(0x00d00000U, fence_end - 0x00d00000U))
			return -EROFS;
		next.count = 2;
		strcpy(next.parts[0].name, "kernel");
		next.parts[0].offset = 0x00d00000U;
		next.parts[0].size   = 0x01000000U;
		strcpy(next.parts[1].name, "ubi");
		next.parts[1].offset = 0x01d00000U;
		next.parts[1].size   = fence_end - 0x01d00000U;
	} else if (!strcmp(preset_name, "zwrt-full") && BOARD_FENCE_START <= 0x00d00000U) {
		if (fence_end <= 0x01a00000U || !zx_spifc_range_is_writable(0x00d00000U, fence_end - 0x00d00000U))
			return -EROFS;
		next.count = 2;
		strcpy(next.parts[0].name, "kernel");
		next.parts[0].offset = 0x00d00000U;
		next.parts[0].size   = 0x00c00000U;
		strcpy(next.parts[1].name, "ubi");
		next.parts[1].offset = 0x01a00000U;
		next.parts[1].size   = fence_end - 0x01a00000U;
	} else
#endif
	if (!strcmp(preset_name, "zwrt-full") || !strcmp(preset_name, "default") ||
	    !strcmp(preset_name, "prod-single-104") || !strcmp(preset_name, "syzygy-dual-ubi")) {
		u32 i;
		next.count = BOARD_USER_PART_COUNT;
		for (i = 0; i < BOARD_USER_PART_COUNT; i++) {
			u32 off = g_board_def_parts[i].offset;
			u32 sz  = g_board_def_parts[i].size;
			if (off + sz > fence_end && fence_end > off)
				sz = fence_end - off;
			if (!zx_spifc_range_is_writable(off, sz))
				return -EROFS;
			strlcpy(next.parts[i].name, g_board_def_parts[i].name, sizeof(next.parts[i].name));
			next.parts[i].offset = off;
			next.parts[i].size   = sz;
		}
	} else if (!strcmp(preset_name, "openwrt-single-ubi")) {
		u32 u_off = (BOARD_RO_HOLE_END > BOARD_RO_HOLE_START) ? BOARD_RO_HOLE_END : BOARD_FENCE_START;
		if (fence_end <= u_off || !zx_spifc_range_is_writable(u_off, fence_end - u_off))
			return -EINVAL;
		next.count = 1;
		strcpy(next.parts[0].name, "ubi");
		next.parts[0].offset = u_off;
		next.parts[0].size   = fence_end - u_off;
	} else {
		return -EINVAL;
	}

	return zwpt_commit_table(&next);
}

int zwpt_save_custom_spec(const char *spec, u32 *seq_out)
{
	struct zwpt_table next;
	const char *p = spec;
	u32 fence_end = zx_spifc_fence_end();

	if (!spec || !*spec)
		return -EINVAL;
	zwpt_ensure_loaded();
	memset(&next, 0, sizeof(next));
	memcpy(next.magic, "ZWPT", 4);
	next.version = 1;
	next.seq = g_active_parts.seq + 1;

	while (*p && next.count < ZWPT_MAX_PARTS) {
		const char *c1 = strchr(p, ':');
		const char *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
		const char *comma = c2 ? strchr(c2 + 1, ',') : NULL;
		size_t nlen;
		u32 off, sz, i;

		if (!c1 || !c2)
			return -EINVAL;
		nlen = c1 - p;
		if (nlen == 0 || nlen >= sizeof(next.parts[0].name))
			return -EINVAL;
		memcpy(next.parts[next.count].name, p, nlen);
		next.parts[next.count].name[nlen] = '\0';
		off = (u32)hextoul(c1 + 1, NULL);
		sz  = (u32)hextoul(c2 + 1, NULL);
		if ((off & (SPINAND_BLK_SIZE - 1)) || (sz & (SPINAND_BLK_SIZE - 1)) || sz == 0)
			return -EINVAL;
		if (!zx_spifc_range_is_writable(off, sz))
			return -EROFS;
		(void)fence_end;
		for (i = 0; i < next.count; i++) {
			u32 o2 = next.parts[i].offset, s2 = next.parts[i].size;
			if (!strcmp(next.parts[i].name, next.parts[next.count].name) ||
			    !(off + sz <= o2 || o2 + s2 <= off))
				return -EINVAL;
		}
		next.parts[next.count].offset = off;
		next.parts[next.count].size   = sz;
		next.count++;
		if (!comma)
			break;
		p = comma + 1;
	}
	if (next.count == 0)
		return -EINVAL;
	if (zwpt_commit_table(&next))
		return -EIO;
	if (seq_out)
		*seq_out = next.seq;
	return 0;
}

static bool ubi_peb_is_clean_empty(u32 blk);
static u32 zx_collect_concat_ubi_segs(u32 seg_offs[4], u32 seg_sizes[4]);

static __maybe_unused u32 raw_ctx_done_blks(const struct zx_raw_flash_ctx *ctx)
{
	u32 d = 0, s;

	for (s = 0; s < ctx->seg_idx && s < ctx->nsegs; s++)
		d += ctx->seg_sizes[s] / SPINAND_BLK_SIZE;
	if (ctx->seg_idx < ctx->nsegs) {
		u32 sb = ctx->seg_offs[ctx->seg_idx] / SPINAND_BLK_SIZE;
		if (ctx->cur_blk > sb)
			d += min_t(u32, ctx->cur_blk, ctx->end_blk) - sb;
	}
	return min_t(u32, d, ctx->total_blks);
}

noinline int zx_nand_raw_ctx_init(struct zx_raw_flash_ctx *ctx, u32 part_off, u32 part_sz,
			 const u8 *data, u32 len, bool tail_clean)
{
	if (!ctx)
		return -EINVAL;
	memset(ctx, 0, sizeof(*ctx));
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)part_off; (void)part_sz; (void)data; (void)len; (void)tail_clean;
	return -EROFS;
#else
	u32 eff_end;
	if ((part_off & (SPINAND_BLK_SIZE - 1)) || (part_sz & (SPINAND_BLK_SIZE - 1)))
		return -EINVAL;
	if (!zx_spifc_range_is_writable(part_off, part_sz))
		return -EROFS;
	if (len > part_sz)
		return -ENOSPC;

	eff_end = (part_off == ZWRT_DEF_KERN_OFF && part_sz == ZWRT_DEF_KERN_SIZE &&
		   ZWRT_BOOTMETA_OFF > ZWRT_DEF_KERN_OFF &&
		   ZWRT_BOOTMETA_OFF < (ZWRT_DEF_KERN_OFF + ZWRT_DEF_KERN_SIZE) &&
		   len <= (ZWRT_BOOTMETA_OFF - ZWRT_DEF_KERN_OFF) && g_parts_custom) ?
		  ZWRT_BOOTMETA_OFF : (part_off + part_sz);

	ctx->seg_offs[0]  = part_off;
	ctx->seg_sizes[0] = eff_end - part_off;
	ctx->nsegs        = 1;
	ctx->seg_idx      = 0;
	ctx->cur_blk      = part_off / SPINAND_BLK_SIZE;
	ctx->end_blk      = eff_end / SPINAND_BLK_SIZE;
	ctx->data         = data;
	ctx->len          = len;
	ctx->written      = 0;
	ctx->tail_clean   = tail_clean;
	ctx->total_blks   = ctx->end_blk - ctx->cur_blk;
	return 0;
#endif
}

int zx_nand_raw_part_ctx_init(struct zx_raw_flash_ctx *ctx, const char *part_name,
			      const u8 *data, u32 len, bool tail_clean)
{
	u32 part_off, part_sz;

	if (zwpt_get_part(part_name, &part_off, &part_sz))
		return -ENOENT;
	return zx_nand_raw_ctx_init(ctx, part_off, part_sz, data, len, tail_clean);
}

int zx_nand_raw_concat_ctx_init(struct zx_raw_flash_ctx *ctx, const u8 *data, u32 len)
{
	if (!ctx)
		return -EINVAL;
	memset(ctx, 0, sizeof(*ctx));
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)data; (void)len;
	return -EROFS;
#else
	u32 s;
	ctx->nsegs = zx_collect_concat_ubi_segs(ctx->seg_offs, ctx->seg_sizes);
	if (!ctx->nsegs)
		return -ENOENT;
	for (s = 0; s < ctx->nsegs; s++) {
		if (!zx_spifc_range_is_writable(ctx->seg_offs[s], ctx->seg_sizes[s]))
			return -EROFS;
		ctx->total_blks += ctx->seg_sizes[s] / SPINAND_BLK_SIZE;
	}
	if ((u64)len > (u64)ctx->total_blks * SPINAND_BLK_SIZE)
		return -ENOSPC;
	ctx->seg_idx          = 0;
	ctx->cur_blk          = ctx->seg_offs[0] / SPINAND_BLK_SIZE;
	ctx->end_blk          = (ctx->seg_offs[0] + ctx->seg_sizes[0]) / SPINAND_BLK_SIZE;
	ctx->data             = data;
	ctx->len              = len;
	ctx->tail_clean       = true;
	ctx->clean_dirty_only = true;
	return 0;
#endif
}

noinline int zx_nand_raw_ctx_step(struct zx_raw_flash_ctx *ctx)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)ctx;
	return -EROFS;
#else
	u8 *page_buf = g_raw_page_buf;
	u8 *verify_buf = g_raw_verify_buf;
	u32 scanned = 0, erased = 0;

	if (!ctx)
		return -EINVAL;

	while (ctx->seg_idx < ctx->nsegs) {
		if (ctx->cur_blk >= ctx->end_blk) {
			ctx->seg_idx++;
			if (ctx->seg_idx < ctx->nsegs) {
				ctx->cur_blk = ctx->seg_offs[ctx->seg_idx] / SPINAND_BLK_SIZE;
				ctx->end_blk = (ctx->seg_offs[ctx->seg_idx] +
						ctx->seg_sizes[ctx->seg_idx]) / SPINAND_BLK_SIZE;
			}
			continue;
		}

		if (ctx->written < ctx->len) {
			u32 p_idx, blk = ctx->cur_blk;
			u32 blk_bytes = min_t(u32, ctx->len - ctx->written, SPINAND_BLK_SIZE);
			bool blk_failed = false;

			zx_wdt_pet_all();
			if (zx_spifc_block_is_bad(blk)) {
				ctx->cur_blk++;
				ctx->done_blks = raw_ctx_done_blks(ctx);
				if (++scanned >= 16U)
					return 1;
				continue;
			}
			if (zx_spifc_erase_block_raw(blk)) {
				ctx->consec_bad++;
				if (ctx->consec_bad >= ZX_NAND_MAX_CONSEC_BAD) {
					printf("zwrt_nand: ABORT after %u consecutive E_FAIL @ blk %u (protecting remaining blocks)\n",
					       ctx->consec_bad, blk);
					return -EIO;
				}
				printf("zwrt_nand: runtime E_FAIL @ blk %u (0x%08x), marking bad & skipping (%u/%u)\n",
				       blk, blk * SPINAND_BLK_SIZE, ctx->consec_bad, ZX_NAND_MAX_CONSEC_BAD);
				zx_spifc_mark_block_bad(blk);
				ctx->cur_blk++;
				ctx->done_blks = raw_ctx_done_blks(ctx);
				return 1;
			}
			for (p_idx = 0; p_idx < SPINAND_PAGES_PER_BLK &&
			     (p_idx * SPINAND_PAGE_SIZE) < blk_bytes; p_idx++) {
				u32 off_in_blk = p_idx * SPINAND_PAGE_SIZE;
				u32 chunk = min_t(u32, blk_bytes - off_in_blk, SPINAND_PAGE_SIZE);
				u32 page = blk * SPINAND_PAGES_PER_BLK + p_idx;
				u8 ecc = 0;
				int wret = 0, rret = 0, cmp = 0;

				memset(page_buf, 0xff, SPINAND_PAGE_SIZE);
				memcpy(page_buf, ctx->data + ctx->written + off_in_blk, chunk);
				/* Preserve SPI-NAND on-die ECC NOP=1: never program erased all-0xFF pages! */
				if (!page_is_all_ff(page_buf))
					wret = zx_spifc_write_page_raw(page, page_buf);
				if (!wret)
					rret = zx_spifc_read_page_raw(page, verify_buf, 0, SPINAND_PAGE_SIZE, &ecc);
				if (!wret && !rret && ecc != 2)
					cmp = memcmp(page_buf, verify_buf, SPINAND_PAGE_SIZE);
				if (wret || rret || ecc == 2 || cmp) {
					ctx->consec_bad++;
					zx_spifc_erase_block_raw(blk);
					if (ctx->consec_bad >= ZX_NAND_MAX_CONSEC_BAD) {
						printf("zwrt_nand: ABORT after %u consecutive P_FAIL/verify @ blk %u pg %u (w=%d r=%d ecc=%u cmp=%d)\n",
						       ctx->consec_bad, blk, p_idx, wret, rret, ecc, cmp != 0);
						return -EIO;
					}
					printf("zwrt_nand: runtime P_FAIL/verify @ blk %u pg %u (w=%d r=%d ecc=%u cmp=%d), marking bad (%u/%u)\n",
					       blk, p_idx, wret, rret, ecc, cmp != 0, ctx->consec_bad, ZX_NAND_MAX_CONSEC_BAD);
					zx_spifc_mark_block_bad(blk);
					blk_failed = true;
					break;
				}
			}
			if (!blk_failed) {
				ctx->written += blk_bytes;
				ctx->consec_bad = 0;
			}
			ctx->cur_blk++;
			ctx->done_blks = raw_ctx_done_blks(ctx);
			if (ctx->written >= ctx->len && !ctx->tail_clean)
				return 0;
			return 1;
		}

		if (!ctx->tail_clean) {
			ctx->done_blks = ctx->total_blks;
			return 0;
		}

		zx_wdt_pet_all();
		if (!zx_spifc_block_is_bad(ctx->cur_blk)) {
			if (!ctx->clean_dirty_only) {
				zx_spifc_erase_block_raw(ctx->cur_blk);
				erased++;
			} else if (!ubi_peb_is_clean_empty(ctx->cur_blk)) {
				if (zx_spifc_erase_block_raw(ctx->cur_blk) == -EIO) {
					ctx->consec_bad++;
					if (ctx->consec_bad >= ZX_NAND_MAX_CONSEC_BAD) {
						printf("zwrt_nand: ABORT tail clean after %u consecutive E_FAIL @ blk %u\n",
						       ctx->consec_bad, ctx->cur_blk);
						return -EIO;
					}
					zx_spifc_mark_block_bad(ctx->cur_blk);
				} else {
					ctx->consec_bad = 0;
				}
				erased++;
			}
		}
		ctx->cur_blk++;
		scanned++;
		ctx->done_blks = raw_ctx_done_blks(ctx);
		if (erased >= (ctx->clean_dirty_only ? 2U : 4U) || scanned >= 16U)
			return 1;
	}

	ctx->done_blks = ctx->total_blks;
	return (ctx->written >= ctx->len) ? 0 : -ENOSPC;
#endif
}

int zx_nand_flash_range(u32 part_off, u32 part_sz, const u8 *data, u32 len, bool tail_clean)
{
	struct zx_raw_flash_ctx ctx;
	int ret;

	ret = zx_nand_raw_ctx_init(&ctx, part_off, part_sz, data, len, tail_clean);
	if (ret)
		return ret;
	while ((ret = zx_nand_raw_ctx_step(&ctx)) > 0)
		;
	return ret;
}

int zx_nand_flash_partition(const char *part_name, const u8 *data, u32 len, bool tail_clean)
{
	u32 part_off, part_sz;

	if (zwpt_get_part(part_name, &part_off, &part_sz))
		return -ENOENT;
	return zx_nand_flash_range(part_off, part_sz, data, len, tail_clean);
}

int zx_nand_erase_partition(const char *part_name)
{
	return zx_nand_flash_partition(part_name, NULL, 0, true);
}

/* --- UBI On-Flash Format & Native Volume Manager --- */
#define UBI_EC_MAGIC     0x55424923U
#define UBI_VID_MAGIC    0x55424921U
#define UBI_LAYOUT_VOLID 0x7fffefffU
#define UBI_VID_OFFSET   SPINAND_PAGE_SIZE
#define UBI_DATA_OFFSET  (2U * SPINAND_PAGE_SIZE)
#define UBI_LEB_SIZE     (SPINAND_BLK_SIZE - UBI_DATA_OFFSET)
#define UBI_VTBL_RECS    128U

struct ubi_ec_hdr {
	__be32 magic;
	u8     version;
	u8     padding1[3];
	__be64 ec;
	__be32 vid_hdr_offset;
	__be32 data_offset;
	__be32 image_seq;
	u8     padding2[32];
	__be32 hdr_crc;
} __packed;

struct ubi_vid_hdr {
	__be32 magic;
	u8     version;
	u8     vol_type;
	u8     copy_flag;
	u8     compat;
	__be32 vol_id;
	__be32 lnum;
	u8     padding1[4];
	__be32 data_size;
	__be32 used_ebs;
	__be32 data_pad;
	__be32 data_crc;
	u8     padding2[4];
	__be64 sqnum;
	u8     padding3[12];
	__be32 hdr_crc;
} __packed;

struct ubi_vtbl_rec {
	__be32 reserved_pebs;
	__be32 alignment;
	__be32 data_pad;
	u8     vol_type;
	u8     upd_marker;
	__be16 name_len;
	char   name[128];
	u8     flags;
	u8     padding[23];
	__be32 crc;
} __packed;

static struct ubi_vtbl_rec g_ubi_vtbl[UBI_VTBL_RECS];

static inline u32 ubi_raw_crc32(const void *buf, u32 len)
{
	return ~crc32(0, buf, len);
}

static bool ubi_peb_is_clean_empty(u32 blk)
{
	u8 hdr64[64];
	u32 base_pg = blk * SPINAND_PAGES_PER_BLK, k;
	u8 ecc0 = 0, ecc1 = 0;

	if (zx_spifc_read_page_raw(base_pg + 0, hdr64, 0, 64, &ecc0) || ecc0 == 2)
		return false;
	for (k = 0; k < 64; k++)
		if (hdr64[k] != 0xffU)
			return false;
	if (zx_spifc_read_page_raw(base_pg + 1, hdr64, 0, 64, &ecc1) || ecc1 == 2)
		return false;
	for (k = 0; k < 64; k++)
		if (hdr64[k] != 0xffU)
			return false;
	return true;
}

static noinline bool ubi_read_peb_headers(u32 blk, struct ubi_ec_hdr *ec,
				 struct ubi_vid_hdr *vid, bool *has_vid)
{
	u32 base_pg = blk * SPINAND_PAGES_PER_BLK;
	u8 ecc = 0;

	if (has_vid)
		*has_vid = false;
	if (zx_spifc_read_page_raw(base_pg + 0, (u8 *)ec, 0, sizeof(*ec), &ecc) || ecc == 2)
		return false;
	if (be32_to_cpu(ec->magic) != UBI_EC_MAGIC || ec->version != 1)
		return false;
	if (be32_to_cpu(ec->vid_hdr_offset) != UBI_VID_OFFSET ||
	    be32_to_cpu(ec->data_offset) != UBI_DATA_OFFSET)
		return false;
	if (be32_to_cpu(ec->hdr_crc) != ubi_raw_crc32(ec, sizeof(*ec) - 4))
		return false;

	if (vid && has_vid) {
		if (!zx_spifc_read_page_raw(base_pg + 1, (u8 *)vid, 0, sizeof(*vid), &ecc) &&
		    ecc != 2 &&
		    be32_to_cpu(vid->magic) == UBI_VID_MAGIC && vid->version == 1 &&
		    be32_to_cpu(vid->hdr_crc) == ubi_raw_crc32(vid, sizeof(*vid) - 4))
			*has_vid = true;
	}
	return true;
}

static noinline int ubi_write_peb_at_blk(u32 blk, u64 new_ec, u32 image_seq, u64 sqnum,
				u32 vol_id, u32 lnum, u8 vol_type, u8 compat,
				const u8 *payload, u32 payload_len, u32 used_ebs)
{
	u8 *page0 = g_raw_page_buf;
	u8 *page1 = g_raw_page_buf;
	u8 *dpage = g_raw_page_buf;
	u8 *vpage = g_raw_verify_buf;
	struct ubi_ec_hdr *ec = (struct ubi_ec_hdr *)page0;
	struct ubi_vid_hdr *vid = (struct ubi_vid_hdr *)page1;
	u32 base_pg = blk * SPINAND_PAGES_PER_BLK;
	u8 ecc = 0;

	memset(page0, 0xff, SPINAND_PAGE_SIZE);
	memset(ec, 0, sizeof(*ec));
	ec->magic          = cpu_to_be32(UBI_EC_MAGIC);
	ec->version        = 1;
	ec->ec             = cpu_to_be64(new_ec);
	ec->vid_hdr_offset = cpu_to_be32(UBI_VID_OFFSET);
	ec->data_offset    = cpu_to_be32(UBI_DATA_OFFSET);
	ec->image_seq      = cpu_to_be32(image_seq);
	ec->hdr_crc        = cpu_to_be32(ubi_raw_crc32(ec, sizeof(*ec) - 4));

	if (zx_spifc_erase_block_raw(blk))
		return -EIO;
	if (zx_spifc_write_page_raw(base_pg + 0, page0) ||
	    zx_spifc_read_page_raw(base_pg + 0, vpage, 0, SPINAND_PAGE_SIZE, &ecc) ||
	    ecc == 2 || memcmp(page0, vpage, SPINAND_PAGE_SIZE))
		return -EIO;

	if (!payload)
		return 0;

	memset(page1, 0xff, SPINAND_PAGE_SIZE);
	memset(vid, 0, sizeof(*vid));
	vid->magic    = cpu_to_be32(UBI_VID_MAGIC);
	vid->version  = 1;
	vid->vol_type = vol_type;
	vid->compat   = compat;
	vid->vol_id   = cpu_to_be32(vol_id);
	vid->lnum     = cpu_to_be32(lnum);
	if (vol_type == 2) {
		vid->data_size = cpu_to_be32(payload_len);
		vid->used_ebs  = cpu_to_be32(used_ebs);
		vid->data_crc  = cpu_to_be32(ubi_raw_crc32(payload, payload_len));
	}
	vid->sqnum   = cpu_to_be64(sqnum);
	vid->hdr_crc = cpu_to_be32(ubi_raw_crc32(vid, sizeof(*vid) - 4));

	if (zx_spifc_write_page_raw(base_pg + 1, page1) ||
	    zx_spifc_read_page_raw(base_pg + 1, vpage, 0, SPINAND_PAGE_SIZE, &ecc) ||
	    ecc == 2 || memcmp(page1, vpage, SPINAND_PAGE_SIZE))
		return -EIO;

	u32 off = 0, p_idx = 2;
	while (off < payload_len) {
		u32 n = min_t(u32, payload_len - off, SPINAND_PAGE_SIZE);
		memset(dpage, 0xff, SPINAND_PAGE_SIZE);
		memcpy(dpage, payload + off, n);
		if ((!page_is_all_ff(dpage) && zx_spifc_write_page_raw(base_pg + p_idx, dpage)) ||
		    zx_spifc_read_page_raw(base_pg + p_idx, vpage, 0, SPINAND_PAGE_SIZE, &ecc) ||
		    ecc == 2 || memcmp(dpage, vpage, SPINAND_PAGE_SIZE))
			return -EIO;
		p_idx++;
		off += n;
	}
	return 0;
}

static noinline int write_ubi_peb(u32 *cur_blk_io, u32 end_blk, u32 image_seq, u64 *sqnum_io,
			 u32 vol_id, u32 lnum, u8 vol_type, u8 compat,
			 const u8 *payload, u32 payload_len, u32 used_ebs)
{
	u64 sq = payload ? (++(*sqnum_io)) : 0;
	u32 consec_bad = 0;

	while (*cur_blk_io < end_blk) {
		u32 blk = (*cur_blk_io)++;

		zx_wdt_pet_all();
		if (zx_spifc_block_is_bad(blk))
			continue;
		if (ubi_write_peb_at_blk(blk, 1, image_seq, sq, vol_id, lnum,
					 vol_type, compat, payload, payload_len, used_ebs)) {
			consec_bad++;
			zx_spifc_erase_block_raw(blk);
			if (consec_bad >= ZX_NAND_MAX_CONSEC_BAD) {
				printf("zwrt_nand: ABORT UBI PEB write after %u consecutive failures @ blk %u\n",
				       consec_bad, blk);
				return -EIO;
			}
			zx_spifc_mark_block_bad(blk);
			continue;
		}
		return 0;
	}
	return -ENOSPC;
}

static void ubi_init_empty_vtbl(struct ubi_vtbl_rec vtbl[UBI_VTBL_RECS])
{
	u32 i, empty_crc;

	memset(vtbl, 0, sizeof(struct ubi_vtbl_rec) * UBI_VTBL_RECS);
	empty_crc = ubi_raw_crc32(&vtbl[0], sizeof(struct ubi_vtbl_rec) - 4);
	for (i = 0; i < UBI_VTBL_RECS; i++)
		vtbl[i].crc = cpu_to_be32(empty_crc);
}

static __maybe_unused u32 ubi_ctx_done_blks(const struct zx_ubi_wrap_ctx *ctx)
{
	u32 d = 0, s;

	for (s = 0; s < ctx->seg_idx && s < ctx->nsegs; s++)
		d += ctx->seg_sizes[s] / SPINAND_BLK_SIZE;
	if (ctx->seg_idx < ctx->nsegs) {
		u32 sb = ctx->seg_offs[ctx->seg_idx] / SPINAND_BLK_SIZE;
		u32 eb = (ctx->seg_offs[ctx->seg_idx] + ctx->seg_sizes[ctx->seg_idx]) / SPINAND_BLK_SIZE;

		if (ctx->cur_blk > sb)
			d += min_t(u32, ctx->cur_blk, eb) - sb;
	}
	return min_t(u32, d, ctx->total_blks);
}

static __maybe_unused int write_ubi_peb_concat(u32 *seg_idx_io, u32 *cur_blk_io,
				const u32 seg_offs[4], const u32 seg_sizes[4], u32 nsegs,
				u32 image_seq, u64 *sqnum_io,
				u32 vol_id, u32 lnum, u8 vol_type, u8 compat,
				const u8 *payload, u32 payload_len, u32 used_ebs);

noinline int zx_nand_ubi_wrap_ctx_init(struct zx_ubi_wrap_ctx *ctx, const char *part_name,
			      const struct ubi_vol_spec *vols, u32 nvols, bool is_concat)
{
	if (!ctx || !vols || !nvols || nvols > 4)
		return -EINVAL;
	memset(ctx, 0, sizeof(*ctx));
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)part_name; (void)is_concat;
	return -EROFS;
#else
	u32 i, s;
	if (is_concat) {
		ctx->nsegs = zx_collect_concat_ubi_segs(ctx->seg_offs, ctx->seg_sizes);
		if (!ctx->nsegs)
			return -ENOENT;
	} else {
		if (!part_name || zwpt_get_part(part_name, &ctx->seg_offs[0], &ctx->seg_sizes[0]))
			return -ENOENT;
		ctx->nsegs = 1;
	}

	for (s = 0; s < ctx->nsegs; s++) {
		if (!zx_spifc_range_is_writable(ctx->seg_offs[s], ctx->seg_sizes[s]))
			return -EROFS;
		ctx->total_blks += ctx->seg_sizes[s] / SPINAND_BLK_SIZE;
	}

	ubi_init_empty_vtbl(g_ubi_vtbl);
	{
		u32 need_pebs = 2U;

		for (i = 0; i < nvols; i++) {
			u32 nlen = min_t(u32, strlen(vols[i].name), 127);
			u32 lebs = vols[i].data_len ? ((vols[i].data_len + UBI_LEB_SIZE - 1) / UBI_LEB_SIZE) : 1;

			need_pebs += lebs;
			ctx->vols[i]     = vols[i];
			ctx->vol_lebs[i] = lebs;
			memset(&g_ubi_vtbl[i], 0, sizeof(g_ubi_vtbl[i]));
			g_ubi_vtbl[i].reserved_pebs = cpu_to_be32(lebs);
			g_ubi_vtbl[i].alignment     = cpu_to_be32(1);
			g_ubi_vtbl[i].vol_type      = vols[i].vol_type ? vols[i].vol_type : 1;
			g_ubi_vtbl[i].name_len      = cpu_to_be16(nlen);
			memcpy(g_ubi_vtbl[i].name, vols[i].name, nlen);
			g_ubi_vtbl[i].flags         = vols[i].autoresize ? 1 : 0;
			g_ubi_vtbl[i].crc           = cpu_to_be32(ubi_raw_crc32(&g_ubi_vtbl[i], sizeof(g_ubi_vtbl[i]) - 4));
		}
		if (need_pebs > ctx->total_blks)
			return -ENOSPC;
	}

	ctx->nvols     = nvols;
	ctx->seg_idx   = 0;
	ctx->cur_blk   = ctx->seg_offs[0] / SPINAND_BLK_SIZE;
	ctx->image_seq = 0x47373631U;
	ctx->sqnum     = 0;
	ctx->phase     = 0;
	return 0;
#endif
}

noinline int zx_nand_ubi_wrap_ctx_step(struct zx_ubi_wrap_ctx *ctx)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)ctx;
	return -EROFS;
#else
	if (!ctx)
		return -EINVAL;

	if (ctx->phase == 0) {
		if (write_ubi_peb_concat(&ctx->seg_idx, &ctx->cur_blk,
					 ctx->seg_offs, ctx->seg_sizes, ctx->nsegs,
					 ctx->image_seq, &ctx->sqnum,
					 UBI_LAYOUT_VOLID, ctx->vtbl_idx, 1, 5,
					 (const u8 *)g_ubi_vtbl, sizeof(g_ubi_vtbl), 2))
			return -EIO;
		ctx->vtbl_idx++;
		if (ctx->vtbl_idx >= 2U)
			ctx->phase = 1;
		ctx->done_blks = ubi_ctx_done_blks(ctx);
		return 1;
	}

	if (ctx->phase == 1) {
		while (ctx->vol_idx < ctx->nvols &&
		       (!ctx->vols[ctx->vol_idx].data || !ctx->vols[ctx->vol_idx].data_len))
			ctx->vol_idx++;

		if (ctx->vol_idx >= ctx->nvols) {
			ctx->phase = 2;
			ctx->done_blks = ubi_ctx_done_blks(ctx);
			return 1;
		}

		{
			u32 vi = ctx->vol_idx;
			u32 leb = ctx->leb_idx;
			u32 off = leb * UBI_LEB_SIZE;
			u32 chunk = min_t(u32, ctx->vols[vi].data_len - off, UBI_LEB_SIZE);
			u8 vtype = ctx->vols[vi].vol_type ? ctx->vols[vi].vol_type : 1;

			if (write_ubi_peb_concat(&ctx->seg_idx, &ctx->cur_blk,
						 ctx->seg_offs, ctx->seg_sizes, ctx->nsegs,
						 ctx->image_seq, &ctx->sqnum,
						 vi, leb, vtype, 0,
						 ctx->vols[vi].data + off, chunk, ctx->vol_lebs[vi]))
				return -EIO;
			ctx->leb_idx++;
			if (ctx->leb_idx >= ctx->vol_lebs[vi]) {
				ctx->leb_idx = 0;
				ctx->vol_idx++;
			}
			ctx->done_blks = ubi_ctx_done_blks(ctx);
			return 1;
		}
	}

	/*
	 * Exact reference @ 0x8100c48c..0x8100c540 trailing PEB sanitizer:
	 * Keep already-erased 0xFF PEBs untouched (preserving wear history & NOP=1),
	 * and erase only dirty PEBs to clean 0xFF so Linux UBI assigns mean_ec.
	 */
	{
		u32 scanned = 0, erased = 0;

		while (ctx->seg_idx < ctx->nsegs && scanned < 16U && erased < 2U) {
			u32 sb = ctx->seg_offs[ctx->seg_idx] / SPINAND_BLK_SIZE;
			u32 eb = (ctx->seg_offs[ctx->seg_idx] + ctx->seg_sizes[ctx->seg_idx]) / SPINAND_BLK_SIZE;

			if (ctx->cur_blk < sb)
				ctx->cur_blk = sb;
			if (ctx->cur_blk >= eb) {
				ctx->seg_idx++;
				if (ctx->seg_idx < ctx->nsegs)
					ctx->cur_blk = ctx->seg_offs[ctx->seg_idx] / SPINAND_BLK_SIZE;
				continue;
			}
			zx_wdt_pet_all();
			if (!zx_spifc_block_is_bad(ctx->cur_blk) &&
			    !ubi_peb_is_clean_empty(ctx->cur_blk)) {
				if (zx_spifc_erase_block_raw(ctx->cur_blk) == -EIO) {
					ctx->consec_bad++;
					if (ctx->consec_bad >= ZX_NAND_MAX_CONSEC_BAD) {
						printf("zwrt_nand: ABORT UBI tail clean after %u consecutive E_FAIL @ blk %u\n",
						       ctx->consec_bad, ctx->cur_blk);
						return -EIO;
					}
					zx_spifc_mark_block_bad(ctx->cur_blk);
				} else {
					ctx->consec_bad = 0;
				}
				erased++;
			}
			ctx->cur_blk++;
			scanned++;
		}
		ctx->done_blks = ubi_ctx_done_blks(ctx);
		if (ctx->seg_idx < ctx->nsegs)
			return 1;
		ctx->done_blks = ctx->total_blks;
		return 0;
	}
#endif
}

int zx_nand_ubi_wrap_flash(const char *part_name, const struct ubi_vol_spec *vols, u32 nvols)
{
	struct zx_ubi_wrap_ctx ctx;
	int ret;

	ret = zx_nand_ubi_wrap_ctx_init(&ctx, part_name, vols, nvols, false);
	if (ret)
		return ret;
	while ((ret = zx_nand_ubi_wrap_ctx_step(&ctx)) > 0)
		;
	return ret;
}

/* --- Multi-segment mtd-concat UBI & raw image helpers (ubiconcat0..2 / ubi-part0..1) --- */
static u32 zx_collect_concat_ubi_segs(u32 seg_offs[4], u32 seg_sizes[4])
{
	static const char * const names[] = {
		"ubiconcat0", "ubiconcat1", "ubiconcat2",
		"ubi-part0", "ubi-part1",
	};
	u32 i, n = 0;

	for (i = 0; i < ARRAY_SIZE(names) && n < 4U; i++) {
		u32 off, sz;

		if (zwpt_get_part(names[i], &off, &sz) == 0 && sz >= SPINAND_BLK_SIZE) {
			seg_offs[n]  = off;
			seg_sizes[n] = sz;
			n++;
		}
	}
	return n;
}

bool zx_nand_has_concat_ubi(void)
{
	u32 offs[4], szs[4];

	return zx_collect_concat_ubi_segs(offs, szs) > 0U;
}

static __maybe_unused int write_ubi_peb_concat(u32 *seg_idx_io, u32 *cur_blk_io,
				const u32 seg_offs[4], const u32 seg_sizes[4], u32 nsegs,
				u32 image_seq, u64 *sqnum_io,
				u32 vol_id, u32 lnum, u8 vol_type, u8 compat,
				const u8 *payload, u32 payload_len, u32 used_ebs)
{
	while (*seg_idx_io < nsegs) {
		u32 end_blk = (seg_offs[*seg_idx_io] + seg_sizes[*seg_idx_io]) / SPINAND_BLK_SIZE;

		if (*cur_blk_io < end_blk &&
		    write_ubi_peb(cur_blk_io, end_blk, image_seq, sqnum_io,
				  vol_id, lnum, vol_type, compat,
				  payload, payload_len, used_ebs) == 0)
			return 0;
		(*seg_idx_io)++;
		if (*seg_idx_io < nsegs)
			*cur_blk_io = seg_offs[*seg_idx_io] / SPINAND_BLK_SIZE;
	}
	return -ENOSPC;
}

int zx_nand_ubi_wrap_flash_concat(const struct ubi_vol_spec *vols, u32 nvols)
{
	struct zx_ubi_wrap_ctx ctx;
	int ret;

	ret = zx_nand_ubi_wrap_ctx_init(&ctx, NULL, vols, nvols, true);
	if (ret)
		return ret;
	while ((ret = zx_nand_ubi_wrap_ctx_step(&ctx)) > 0)
		;
	return ret;
}

int zx_nand_flash_concat_raw(const u8 *data, u32 len)
{
	struct zx_raw_flash_ctx ctx;
	int ret;

	ret = zx_nand_raw_concat_ctx_init(&ctx, data, len);
	if (ret)
		return ret;
	while ((ret = zx_nand_raw_ctx_step(&ctx)) > 0)
		;
	return ret;
}

int zx_nand_wipe_concat_volume(const char *vol_name)
{
	static const char * const names[] = {
		"ubiconcat0", "ubiconcat1", "ubiconcat2",
		"ubi-part0", "ubi-part1",
	};
	u32 i;
	int rc = -ENOENT;

	for (i = 0; i < ARRAY_SIZE(names); i++) {
		u32 off, sz;

		if (zwpt_get_part(names[i], &off, &sz) == 0) {
			if (zx_ubi_edit_volume(names[i], "wipe", -1, vol_name, 0, 0, false, NULL) == 0)
				rc = 0;
		}
	}
	return rc;
}

static int ubi_read_leb_data(u32 blk, u8 *dst, u32 len)
{
	u8 page_buf[SPINAND_PAGE_SIZE];
	u32 base_pg = blk * SPINAND_PAGES_PER_BLK + 2U;
	u32 done = 0, p = 0;

	if (len > UBI_LEB_SIZE)
		return -EINVAL;
	while (done < len) {
		u32 chunk = min_t(u32, len - done, SPINAND_PAGE_SIZE);
		u8 ecc = 0;

		if (zx_spifc_read_page_raw(base_pg + p, page_buf, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2)
			return -EIO;
		memcpy(dst + done, page_buf, chunk);
		done += chunk;
		p++;
	}
	return 0;
}

static int ubi_scan_internal(const char *part_name, struct zx_ubi_scan_summary *sum,
			     struct ubi_vtbl_rec vtbl_out[UBI_VTBL_RECS])
{
	static u32 seen_leb_bmap[ZX_UBI_MAX_VOLS][64]; /* 16 vols x 2048 LEBs unique bitmap */
	u32 part_off, part_sz, start_blk, end_blk, blk, i;
	u32 fence_end = zx_spifc_fence_end();
	u32 mapped_cnt[UBI_VTBL_RECS] = { 0 };
	u32 ec_pebs = 0, empty_ff_pebs = 0;
	u64 vtbl_sq[2] = { 0, 0 };
	u64 ec_sum = 0;

	memset(seen_leb_bmap, 0, sizeof(seen_leb_bmap));

	memset(sum, 0, sizeof(*sum));
	sum->vtbl_blk[0] = sum->vtbl_blk[1] = 0xffffffffU;

	if (zwpt_get_part(part_name ?: "ubi", &part_off, &part_sz))
		return -ENOENT;
	if (!zx_spifc_range_is_writable(part_off, part_sz))
		return -EROFS;
	(void)fence_end;

	sum->part_off   = part_off;
	sum->part_size  = part_sz;
	sum->total_pebs = part_sz / SPINAND_BLK_SIZE;
	start_blk       = part_off / SPINAND_BLK_SIZE;
	end_blk         = start_blk + sum->total_pebs;

	for (blk = start_blk; blk < end_blk; blk++) {
		struct ubi_ec_hdr ec;
		struct ubi_vid_hdr vid;
		bool has_vid = false;
		u64 cur_ec;

		if ((blk & 63U) == 0)
			zx_wdt_pet_all();
		if (zx_spifc_block_is_bad(blk)) {
			sum->bad_pebs++;
			continue;
		}
		if (!ubi_read_peb_headers(blk, &ec, &vid, &has_vid)) {
			if (ubi_peb_is_clean_empty(blk))
				empty_ff_pebs++;
			else
				sum->non_ubi_pebs++;
			continue;
		}
		cur_ec = be64_to_cpu(ec.ec);
		if (ec_pebs == 0) {
			sum->min_ec = sum->max_ec = cur_ec;
			sum->image_seq = be32_to_cpu(ec.image_seq);
		} else {
			if (cur_ec < sum->min_ec) sum->min_ec = cur_ec;
			if (cur_ec > sum->max_ec) sum->max_ec = cur_ec;
		}
		ec_sum += cur_ec;
		ec_pebs++;
		sum->ubi_pebs++;

		if (!has_vid) {
			sum->free_pebs++;
			continue;
		}
		u64 sq = be64_to_cpu(vid.sqnum);
		u32 vid_vol = be32_to_cpu(vid.vol_id);
		u32 vid_lnum = be32_to_cpu(vid.lnum);

		if (sq > sum->max_sqnum)
			sum->max_sqnum = sq;
		if (vid_vol == UBI_LAYOUT_VOLID && vid_lnum < 2U) {
			if (sum->vtbl_blk[vid_lnum] == 0xffffffffU || sq > vtbl_sq[vid_lnum]) {
				/* Recycle superseded duplicate layout PEB count */
				sum->vtbl_blk[vid_lnum] = blk;
				vtbl_sq[vid_lnum] = sq;
			}
		} else if (vid_vol < UBI_VTBL_RECS) {
			if (vid_vol < ZX_UBI_MAX_VOLS && vid_lnum < 2048U) {
				u32 w = vid_lnum >> 5, b = BIT(vid_lnum & 31U);
				if (!(seen_leb_bmap[vid_vol][w] & b)) {
					seen_leb_bmap[vid_vol][w] |= b;
					mapped_cnt[vid_vol]++;
				}
			} else {
				mapped_cnt[vid_vol]++;
			}
		}
	}

	if (ec_pebs > 0) {
		sum->formatted = true;
		sum->avg_ec = ec_sum / ec_pebs;
		/* Linux drivers/mtd/ubi/attach.c parity: clean erased PEBs join UBI free pool */
		sum->ubi_pebs  += empty_ff_pebs;
		sum->free_pebs += empty_ff_pebs;
	} else {
		sum->non_ubi_pebs += empty_ff_pebs;
	}

	ubi_init_empty_vtbl(vtbl_out);
	for (i = 0; i < 2; i++) {
		u32 first = (vtbl_sq[1] > vtbl_sq[0]) ? 1U : 0U;
		u32 slot = (i == 0) ? first : (1U - first);

		if (sum->vtbl_blk[slot] == 0xffffffffU)
			continue;
		if (!ubi_read_leb_data(sum->vtbl_blk[slot], (u8 *)vtbl_out,
				       sizeof(struct ubi_vtbl_rec) * UBI_VTBL_RECS)) {
			bool crc_ok = true;
			u32 v;
			for (v = 0; v < UBI_VTBL_RECS; v++) {
				if (be32_to_cpu(vtbl_out[v].crc) !=
				    ubi_raw_crc32(&vtbl_out[v], sizeof(struct ubi_vtbl_rec) - 4)) {
					crc_ok = false;
					break;
				}
			}
			if (crc_ok) {
				sum->has_vtbl = true;
				break;
			}
		}
	}

	if (sum->has_vtbl) {
		for (i = 0; i < UBI_VTBL_RECS; i++) {
			u32 rpebs = be32_to_cpu(vtbl_out[i].reserved_pebs);
			u16 nlen  = be16_to_cpu(vtbl_out[i].name_len);

			if (!rpebs && !nlen)
				continue;
			sum->reserved_total += rpebs;
			if (sum->vol_count < ZX_UBI_MAX_VOLS) {
				struct zx_ubi_vol_entry *ve = &sum->vols[sum->vol_count++];
				u32 copy_len = min_t(u32, nlen, (u32)(sizeof(ve->name) - 1U));
				memset(ve, 0, sizeof(*ve));
				ve->vol_id        = i;
				ve->reserved_pebs = rpebs;
				ve->mapped_pebs   = mapped_cnt[i];
				ve->alignment     = be32_to_cpu(vtbl_out[i].alignment);
				ve->vol_type      = vtbl_out[i].vol_type;
				ve->upd_marker    = vtbl_out[i].upd_marker;
				ve->autoresize    = (vtbl_out[i].flags & 1U) ? 1 : 0;
				memcpy(ve->name, vtbl_out[i].name, copy_len);
				ve->name[copy_len] = '\0';
			}
		}
	}
	return 0;
}

noinline int zx_ubi_scan_partition(const char *part_name, struct zx_ubi_scan_summary *out)
{
	if (!out)
		return -EINVAL;
	return ubi_scan_internal(part_name, out, g_ubi_vtbl);
}

static noinline int ubi_find_free_peb(u32 start_blk, u32 end_blk, u32 avoid0, u32 avoid1,
			     u64 avg_ec, u32 *blk_out, u64 *ec_out)
{
	u32 blk;

	for (blk = start_blk; blk < end_blk; blk++) {
		struct ubi_ec_hdr ec;
		struct ubi_vid_hdr vid;
		bool has_vid = false;

		if (blk == avoid0 || blk == avoid1 || zx_spifc_block_is_bad(blk))
			continue;
		if (ubi_read_peb_headers(blk, &ec, &vid, &has_vid)) {
			if (!has_vid) {
				*blk_out = blk;
				*ec_out  = be64_to_cpu(ec.ec) + 1ULL;
				return 0;
			}
		} else if (ubi_peb_is_clean_empty(blk)) {
			*blk_out = blk;
			*ec_out  = avg_ec ? avg_ec : 1ULL;
			return 0;
		}
	}
	return -ENOSPC;
}

static noinline int ubi_commit_vtbl_copies(const struct zx_ubi_scan_summary *sum,
				  const struct ubi_vtbl_rec vtbl[UBI_VTBL_RECS],
				  u64 *sqnum_io)
{
	u32 start_blk = sum->part_off / SPINAND_BLK_SIZE;
	u32 end_blk   = start_blk + sum->total_pebs;
	u32 copy, wrote = 0;
	u32 chosen[2] = { sum->vtbl_blk[0], sum->vtbl_blk[1] };

	for (copy = 0; copy < 2; copy++) {
		u32 blk = chosen[copy], attempt;
		u64 next_ec = (sum->avg_ec ? sum->avg_ec : 1ULL) + 1ULL;
		struct ubi_ec_hdr ec;

		for (attempt = 0; attempt < 4; attempt++) {
			if (attempt == 0 && blk != 0xffffffffU &&
			    ubi_read_peb_headers(blk, &ec, NULL, NULL)) {
				next_ec = be64_to_cpu(ec.ec) + 1ULL;
			} else {
				if (ubi_find_free_peb(start_blk, end_blk, chosen[0], chosen[1],
						      sum->avg_ec, &blk, &next_ec))
					break;
				chosen[copy] = blk;
			}
			if (!ubi_write_peb_at_blk(blk, next_ec, sum->image_seq ?: 0x47373631U,
						  ++(*sqnum_io), UBI_LAYOUT_VOLID, copy, 1, 5,
						  (const u8 *)vtbl,
						  sizeof(struct ubi_vtbl_rec) * UBI_VTBL_RECS, 2)) {
				wrote++;
				break;
			}
			zx_spifc_erase_block_raw(blk);
			zx_spifc_mark_block_bad(blk);
			blk = 0xffffffffU;
		}
	}
	return (wrote == 2) ? 0 : (wrote ? 0 : -EIO);
}

int zx_ubi_format_partition(const char *part_name)
{
	u32 part_off, part_sz, start_blk, end_blk, blk;
	u32 fence_end = zx_spifc_fence_end();
	u32 vtbl_written = 0, image_seq = 0x47373631U;
	u64 sqnum = 0;

	if (zwpt_get_part(part_name ?: "ubi", &part_off, &part_sz))
		return -ENOENT;
	if (!zx_spifc_range_is_writable(part_off, part_sz))
		return -EROFS;
	(void)fence_end;

	ubi_init_empty_vtbl(g_ubi_vtbl);
	start_blk = part_off / SPINAND_BLK_SIZE;
	end_blk   = (part_off + part_sz) / SPINAND_BLK_SIZE;

	for (blk = start_blk; blk < end_blk; blk++) {
		struct ubi_ec_hdr old_ec;
		u64 next_ec = 1ULL;

		zx_wdt_pet_all();
		if (zx_spifc_block_is_bad(blk))
			continue;
		if (ubi_read_peb_headers(blk, &old_ec, NULL, NULL)) {
			next_ec = be64_to_cpu(old_ec.ec) + 1ULL;
			image_seq = be32_to_cpu(old_ec.image_seq);
		}
		if (vtbl_written < 2) {
			if (!ubi_write_peb_at_blk(blk, next_ec, image_seq, ++sqnum,
						  UBI_LAYOUT_VOLID, vtbl_written, 1, 5,
						  (const u8 *)g_ubi_vtbl, sizeof(g_ubi_vtbl), 2))
				vtbl_written++;
		} else {
			ubi_write_peb_at_blk(blk, next_ec, image_seq, 0, 0, 0, 0, 0, NULL, 0, 0);
		}
	}
	return (vtbl_written == 2) ? 0 : -EIO;
}

static noinline int ubi_recycle_volume_pebs(const struct zx_ubi_scan_summary *sum,
				   u32 target_vol_id, u32 min_lnum, u32 *recycled_out)
{
	u32 start_blk = sum->part_off / SPINAND_BLK_SIZE;
	u32 end_blk   = start_blk + sum->total_pebs;
	u32 blk, recycled = 0;

	for (blk = start_blk; blk < end_blk; blk++) {
		struct ubi_ec_hdr ec;
		struct ubi_vid_hdr vid;
		bool has_vid = false;

		if ((blk & 63U) == 0)
			zx_wdt_pet_all();
		if (zx_spifc_block_is_bad(blk))
			continue;
		if (!ubi_read_peb_headers(blk, &ec, &vid, &has_vid) || !has_vid)
			continue;
		if (be32_to_cpu(vid.vol_id) == target_vol_id &&
		    be32_to_cpu(vid.lnum) >= min_lnum) {
			if (ubi_write_peb_at_blk(blk, be64_to_cpu(ec.ec) + 1ULL,
						 sum->image_seq ?: be32_to_cpu(ec.image_seq),
						 0, 0, 0, 0, 0, NULL, 0, 0))
				return -EIO;
			recycled++;
		}
	}
	if (recycled_out)
		*recycled_out = recycled;
	return 0;
}

static bool ubi_valid_vol_name(const char *s)
{
	size_t n = s ? strlen(s) : 0, i;
	if (!n || n > 63U)
		return false;
	for (i = 0; i < n; i++) {
		unsigned char c = (unsigned char)s[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		      (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
			return false;
	}
	return true;
}

int zx_ubi_edit_volume(const char *part_name, const char *op, int vol_id,
		       const char *name, u32 pebs, u8 vol_type, bool autoresize,
		       u32 *affected_pebs_out)
{
	struct zx_ubi_scan_summary sum;
	u32 i, usable_data_pebs, other_reserved = 0, affected = 0;
	u64 sqnum;
	int ret;

	if (!op)
		return -EINVAL;
	if (!strcmp(op, "format"))
		return zx_ubi_format_partition(part_name);

	ret = ubi_scan_internal(part_name, &sum, g_ubi_vtbl);
	if (ret)
		return ret;
	if (!sum.formatted || !sum.has_vtbl)
		return -ENODEV;
	sqnum = sum.max_sqnum;

	/* Resolve volume by name when vol_id < 0 */
	if (vol_id < 0 && name && *name && strcmp(op, "create") != 0) {
		for (i = 0; i < UBI_VTBL_RECS; i++) {
			u16 nl = be16_to_cpu(g_ubi_vtbl[i].name_len);
			if (nl == strlen(name) && !strncmp(g_ubi_vtbl[i].name, name, nl)) {
				vol_id = (int)i;
				break;
			}
		}
	}

	/* Reserve at least 4 PEBs for 2x VTBL + wear-leveling headroom */
	usable_data_pebs = (sum.ubi_pebs > 4U) ? (sum.ubi_pebs - 4U) : 0U;

	if (!strcmp(op, "wipe")) {
		if (vol_id < 0 || vol_id >= (int)UBI_VTBL_RECS ||
		    !be16_to_cpu(g_ubi_vtbl[vol_id].name_len))
			return -ENOENT;
		ret = ubi_recycle_volume_pebs(&sum, (u32)vol_id, 0, &affected);
		if (ret)
			return ret;
		if (g_ubi_vtbl[vol_id].upd_marker) {
			g_ubi_vtbl[vol_id].upd_marker = 0;
			g_ubi_vtbl[vol_id].crc = cpu_to_be32(
				ubi_raw_crc32(&g_ubi_vtbl[vol_id], sizeof(struct ubi_vtbl_rec) - 4));
			if (ubi_commit_vtbl_copies(&sum, g_ubi_vtbl, &sqnum))
				return -EIO;
		}
		if (affected_pebs_out)
			*affected_pebs_out = affected;
		return 0;
	}

	if (!strcmp(op, "remove")) {
		struct ubi_vtbl_rec empty_rec;
		if (vol_id < 0 || vol_id >= (int)UBI_VTBL_RECS ||
		    !be16_to_cpu(g_ubi_vtbl[vol_id].name_len))
			return -ENOENT;
		ret = ubi_recycle_volume_pebs(&sum, (u32)vol_id, 0, &affected);
		if (ret)
			return ret;
		memset(&empty_rec, 0, sizeof(empty_rec));
		empty_rec.crc = cpu_to_be32(ubi_raw_crc32(&empty_rec, sizeof(empty_rec) - 4));
		g_ubi_vtbl[vol_id] = empty_rec;
		if (affected_pebs_out)
			*affected_pebs_out = affected;
		return ubi_commit_vtbl_copies(&sum, g_ubi_vtbl, &sqnum);
	}

	if (!strcmp(op, "rename")) {
		size_t nlen = name ? strlen(name) : 0;
		if (vol_id < 0 || vol_id >= (int)UBI_VTBL_RECS ||
		    !be16_to_cpu(g_ubi_vtbl[vol_id].name_len))
			return -ENOENT;
		if (!ubi_valid_vol_name(name))
			return -EINVAL;
		for (i = 0; i < UBI_VTBL_RECS; i++) {
			u16 nl = be16_to_cpu(g_ubi_vtbl[i].name_len);
			if ((int)i != vol_id && nl == nlen && !strncmp(g_ubi_vtbl[i].name, name, nlen))
				return -EEXIST;
		}
		memset(g_ubi_vtbl[vol_id].name, 0, sizeof(g_ubi_vtbl[vol_id].name));
		memcpy(g_ubi_vtbl[vol_id].name, name, nlen);
		g_ubi_vtbl[vol_id].name_len = cpu_to_be16((u16)nlen);
		g_ubi_vtbl[vol_id].crc = cpu_to_be32(
			ubi_raw_crc32(&g_ubi_vtbl[vol_id], sizeof(struct ubi_vtbl_rec) - 4));
		return ubi_commit_vtbl_copies(&sum, g_ubi_vtbl, &sqnum);
	}

	if (!strcmp(op, "resize")) {
		if (vol_id < 0 || vol_id >= (int)UBI_VTBL_RECS ||
		    !be16_to_cpu(g_ubi_vtbl[vol_id].name_len) || pebs == 0)
			return -EINVAL;
		for (i = 0; i < UBI_VTBL_RECS; i++) {
			if ((int)i != vol_id) {
				other_reserved += be32_to_cpu(g_ubi_vtbl[i].reserved_pebs);
				if (autoresize)
					g_ubi_vtbl[i].flags &= ~1U; /* UBI allows at most 1 autoresize vol */
				g_ubi_vtbl[i].crc = cpu_to_be32(
					ubi_raw_crc32(&g_ubi_vtbl[i], sizeof(struct ubi_vtbl_rec) - 4));
			}
		}
		if (pebs + other_reserved > usable_data_pebs)
			return -ENOSPC;
		if (pebs < be32_to_cpu(g_ubi_vtbl[vol_id].reserved_pebs) &&
		    g_ubi_vtbl[vol_id].vol_type == 1) {
			if (ubi_recycle_volume_pebs(&sum, (u32)vol_id, pebs, &affected))
				return -EIO;
		}
		g_ubi_vtbl[vol_id].reserved_pebs = cpu_to_be32(pebs);
		g_ubi_vtbl[vol_id].flags = autoresize ? 1U : 0U;
		g_ubi_vtbl[vol_id].crc = cpu_to_be32(
			ubi_raw_crc32(&g_ubi_vtbl[vol_id], sizeof(struct ubi_vtbl_rec) - 4));
		if (affected_pebs_out)
			*affected_pebs_out = affected;
		return ubi_commit_vtbl_copies(&sum, g_ubi_vtbl, &sqnum);
	}

	if (!strcmp(op, "create")) {
		size_t nlen = name ? strlen(name) : 0;
		if (!ubi_valid_vol_name(name) || pebs == 0)
			return -EINVAL;
		if (vol_id < 0) {
			for (i = 0; i < UBI_VTBL_RECS; i++) {
				if (!be16_to_cpu(g_ubi_vtbl[i].name_len) &&
				    !be32_to_cpu(g_ubi_vtbl[i].reserved_pebs)) {
					vol_id = (int)i;
					break;
				}
			}
		}
		if (vol_id < 0 || vol_id >= (int)UBI_VTBL_RECS)
			return -ENOSPC;
		if (be16_to_cpu(g_ubi_vtbl[vol_id].name_len))
			return -EEXIST;
		for (i = 0; i < UBI_VTBL_RECS; i++) {
			u16 nl = be16_to_cpu(g_ubi_vtbl[i].name_len);
			if (nl == nlen && !strncmp(g_ubi_vtbl[i].name, name, nlen))
				return -EEXIST;
			other_reserved += be32_to_cpu(g_ubi_vtbl[i].reserved_pebs);
			if (autoresize && (g_ubi_vtbl[i].flags & 1U)) {
				g_ubi_vtbl[i].flags &= ~1U;
				g_ubi_vtbl[i].crc = cpu_to_be32(
					ubi_raw_crc32(&g_ubi_vtbl[i], sizeof(struct ubi_vtbl_rec) - 4));
			}
		}
		if (pebs + other_reserved > usable_data_pebs)
			return -ENOSPC;
		memset(&g_ubi_vtbl[vol_id], 0, sizeof(struct ubi_vtbl_rec));
		g_ubi_vtbl[vol_id].reserved_pebs = cpu_to_be32(pebs);
		g_ubi_vtbl[vol_id].alignment     = cpu_to_be32(1);
		g_ubi_vtbl[vol_id].vol_type      = (vol_type == 2) ? 2 : 1;
		g_ubi_vtbl[vol_id].name_len      = cpu_to_be16((u16)nlen);
		memcpy(g_ubi_vtbl[vol_id].name, name, nlen);
		g_ubi_vtbl[vol_id].flags         = autoresize ? 1U : 0U;
		g_ubi_vtbl[vol_id].crc           = cpu_to_be32(
			ubi_raw_crc32(&g_ubi_vtbl[vol_id], sizeof(struct ubi_vtbl_rec) - 4));
		return ubi_commit_vtbl_copies(&sum, g_ubi_vtbl, &sqnum);
	}

	return -EINVAL;
}

int zx_ubi_write_volume(const char *part_name, u32 vol_id, const u8 *data, u32 len)
{
	struct zx_ubi_scan_summary sum;
	u32 needed_lebs, old_rpebs, other_reserved = 0, usable_pebs, i, leb;
	u32 start_blk, end_blk;
	u8 vtype;
	u64 sqnum;
	int ret;

	if (!data || !len || vol_id >= UBI_VTBL_RECS)
		return -EINVAL;
	ret = ubi_scan_internal(part_name, &sum, g_ubi_vtbl);
	if (ret)
		return ret;
	if (!sum.formatted || !sum.has_vtbl || !be16_to_cpu(g_ubi_vtbl[vol_id].name_len))
		return -ENOENT;

	needed_lebs = (len + UBI_LEB_SIZE - 1U) / UBI_LEB_SIZE;
	for (i = 0; i < UBI_VTBL_RECS; i++) {
		if (i != vol_id)
			other_reserved += be32_to_cpu(g_ubi_vtbl[i].reserved_pebs);
	}
	usable_pebs = (sum.ubi_pebs > 4U) ? (sum.ubi_pebs - 4U) : 0U;
	if (needed_lebs + other_reserved > usable_pebs)
		return -ENOSPC;

	sqnum = sum.max_sqnum;
	if (ubi_recycle_volume_pebs(&sum, vol_id, 0, NULL))
		return -EIO;

	start_blk = sum.part_off / SPINAND_BLK_SIZE;
	end_blk   = start_blk + sum.total_pebs;
	vtype     = g_ubi_vtbl[vol_id].vol_type ? g_ubi_vtbl[vol_id].vol_type : 1;

	for (leb = 0; leb < needed_lebs; leb++) {
		u32 blk = 0, off = leb * UBI_LEB_SIZE;
		u32 chunk = min_t(u32, len - off, UBI_LEB_SIZE);
		u64 next_ec = 1;

		if (ubi_find_free_peb(start_blk, end_blk, sum.vtbl_blk[0], sum.vtbl_blk[1],
				      sum.avg_ec, &blk, &next_ec))
			return -ENOSPC;
		if (ubi_write_peb_at_blk(blk, next_ec, sum.image_seq ?: 0x47373631U,
					 ++sqnum, vol_id, leb, vtype, 0,
					 data + off, chunk, needed_lebs))
			return -EIO;
	}

	old_rpebs = be32_to_cpu(g_ubi_vtbl[vol_id].reserved_pebs);
	if (needed_lebs > old_rpebs || g_ubi_vtbl[vol_id].upd_marker) {
		if (needed_lebs > old_rpebs)
			g_ubi_vtbl[vol_id].reserved_pebs = cpu_to_be32(needed_lebs);
		g_ubi_vtbl[vol_id].upd_marker = 0;
		g_ubi_vtbl[vol_id].crc = cpu_to_be32(
			ubi_raw_crc32(&g_ubi_vtbl[vol_id], sizeof(struct ubi_vtbl_rec) - 4));
		return ubi_commit_vtbl_copies(&sum, g_ubi_vtbl, &sqnum);
	}
	return 0;
}

int zx_ubi_read_volume(const char *part_name, u32 vol_id, u8 *dst, u32 max_len,
		       u32 *out_len, char *vol_name_out, size_t name_cap)
{
	struct zx_ubi_scan_summary sum;
	u32 start_blk, end_blk, blk, rpebs, max_lnum = 0, total_bytes = 0, l;
	bool any_mapped = false;
	u8 vtype;
	int ret;
	/* Up to 256 LEBs = 31.75 MiB fits inside 32 MiB ZWRT_DUMP_SCRATCH_ADDR */
	u32 leb_blk[264];
	u32 leb_len[264];
	u64 leb_sq[264];

	if (!dst || !out_len || vol_id >= UBI_VTBL_RECS)
		return -EINVAL;
	ret = ubi_scan_internal(part_name, &sum, g_ubi_vtbl);
	if (ret)
		return ret;
	if (!sum.formatted || !sum.has_vtbl || !be16_to_cpu(g_ubi_vtbl[vol_id].name_len))
		return -ENOENT;

	if (vol_name_out && name_cap > 0) {
		u32 nl = min_t(u32, be16_to_cpu(g_ubi_vtbl[vol_id].name_len), (u32)(name_cap - 1U));
		memcpy(vol_name_out, g_ubi_vtbl[vol_id].name, nl);
		vol_name_out[nl] = '\0';
	}

	rpebs = be32_to_cpu(g_ubi_vtbl[vol_id].reserved_pebs);
	vtype = g_ubi_vtbl[vol_id].vol_type;
	for (l = 0; l < ARRAY_SIZE(leb_blk); l++) {
		leb_blk[l] = 0xffffffffU;
		leb_len[l] = 0;
		leb_sq[l]  = 0;
	}

	start_blk = sum.part_off / SPINAND_BLK_SIZE;
	end_blk   = start_blk + sum.total_pebs;
	for (blk = start_blk; blk < end_blk; blk++) {
		struct ubi_ec_hdr ec;
		struct ubi_vid_hdr vid;
		bool has_vid = false;
		u32 lnum;
		u64 sq;

		if ((blk & 63U) == 0)
			zx_wdt_pet_all();
		if (zx_spifc_block_is_bad(blk))
			continue;
		if (!ubi_read_peb_headers(blk, &ec, &vid, &has_vid) || !has_vid)
			continue;
		if (be32_to_cpu(vid.vol_id) != vol_id)
			continue;
		lnum = be32_to_cpu(vid.lnum);
		if (lnum >= rpebs || lnum >= ARRAY_SIZE(leb_blk))
			return -EFBIG;
		sq = be64_to_cpu(vid.sqnum);
		if (leb_blk[lnum] == 0xffffffffU || sq > leb_sq[lnum]) {
			leb_blk[lnum] = blk;
			leb_sq[lnum]  = sq;
			leb_len[lnum] = (vtype == 2) ? min_t(u32, be32_to_cpu(vid.data_size), UBI_LEB_SIZE)
						     : UBI_LEB_SIZE;
			if (!any_mapped || lnum > max_lnum)
				max_lnum = lnum;
			any_mapped = true;
		}
	}

	if (!any_mapped) {
		*out_len = 0;
		return 0;
	}
	for (l = 0; l <= max_lnum; l++) {
		u32 chunk = (leb_blk[l] != 0xffffffffU) ? leb_len[l] : UBI_LEB_SIZE;
		if (total_bytes + chunk > max_len)
			return -EFBIG;
		if (leb_blk[l] == 0xffffffffU) {
			memset(dst + total_bytes, 0xff, chunk);
		} else {
			if (ubi_read_leb_data(leb_blk[l], dst + total_bytes, chunk))
				return -EIO;
		}
		total_bytes += chunk;
	}
	*out_len = total_bytes;
	return 0;
}

int zx_ubi_find_volume_by_name(const char *part_name, const char *vol_name,
			       u32 *vol_id_out)
{
	struct zx_ubi_scan_summary sum;
	size_t nlen;
	u32 i;
	int ret;

	if (!vol_name || !*vol_name)
		return -EINVAL;
	ret = ubi_scan_internal(part_name, &sum, g_ubi_vtbl);
	if (ret)
		return ret;
	if (!sum.formatted || !sum.has_vtbl)
		return -ENOENT;
	nlen = strlen(vol_name);
	for (i = 0; i < UBI_VTBL_RECS; i++) {
		u16 nl = be16_to_cpu(g_ubi_vtbl[i].name_len);
		if (nl == nlen && !strncmp(g_ubi_vtbl[i].name, vol_name, nlen)) {
			if (vol_id_out)
				*vol_id_out = i;
			return 0;
		}
	}
	return -ENOENT;
}

noinline bool zx_ubi_read_blk_ec_seq(u32 blk, u32 *seq_out)
{
	struct ubi_ec_hdr ec;

	if (zx_spifc_block_is_bad(blk))
		return false;
	if (!ubi_read_peb_headers(blk, &ec, NULL, NULL))
		return false;
	if (seq_out)
		*seq_out = be32_to_cpu(ec.image_seq);
	return true;
}

/* --- Dual-Slot U-Boot Updater & Persistent LAN IP --- */
static noinline bool zx_slot_data_crc_ok(u32 s_pg, u8 *pg_buf)
{
	u32 dsize = be32_to_cpup((const __be32 *)(pg_buf + 12));
	u32 exp_dcrc = be32_to_cpup((const __be32 *)(pg_buf + 24));
	u32 first = min_t(u32, dsize, SPINAND_PAGE_SIZE - 64U);
	u32 dcrc = crc32(0, pg_buf + 64, first);
	u32 rem = dsize - first, p;

	for (p = 1U; rem > 0U && p < UBOOT_SLOT_PAGES; p++) {
		u8 ecc = 0;
		u32 take = min_t(u32, rem, SPINAND_PAGE_SIZE);

		if (zx_spifc_read_page_raw(s_pg + p, pg_buf, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2)
			return false;
		dcrc = crc32(dcrc, pg_buf, take);
		rem -= take;
	}
	return rem == 0U && dcrc == exp_dcrc;
}

static bool zx_verify_live_mtd1_slots_safe(u8 *pg_buf, u8 slot_mask, u8 *damaged_mask_out)
{
	if (damaged_mask_out)
		*damaged_mask_out = 0;
#if BOARD_NAND_PAGE_SIZE != 2048U && !(BOARD_NAND_PAGE_SIZE == 4096U && BOARD_MTD1_SIZE == 0x00300000U)
	(void)pg_buf;
	(void)slot_mask;
	printf("zwrt_slot: 4K-page mtd1 write unverified (RAM-only)\n");
	return false;
#else
#if BOARD_MTD1_SIZE == 0x00200000U
	if (!zx_mtd1_layout_verified()) {
		printf("zwrt_slot: 2m stock env CRC32 at 0x180000 unverified\n");
		return false;
	}
#endif
	const u32 slot_a = UBOOT_SLOT_A_OFF;
	const u32 slot_b = UBOOT_SLOT_B_OFF;
	const u32 cfg_off = ZWRT_CFG_POOL_OFF;
	const u32 guard_offs[2] = { slot_a + UBOOT_SLOT_SIZE, slot_b + UBOOT_SLOT_SIZE };
	const u32 slot_offs[2]  = { slot_a, slot_b };
	u32 s2_off = 0, s2_len = 0, s2_end = 0, i, p;
	u8 ecc = 0;

	if (zx_spifc_read_page_raw(0, pg_buf, 0, 64, &ecc) || ecc == 2) {
		printf("zwrt_slot: S1 read failed (ecc=%u)\n", ecc);
		return false;
	}
	if (memcmp(pg_buf + 0x10, "133s", 4) && memcmp(pg_buf + 0x10, "132s", 4)) {
#if BOARD_MTD1_SIZE == 0x00200000U
		/* Plaintext 2 MiB Stage-1 ('2mBL' in zwrt_uboot_install.c:735): ARM64 B @ 0x800 */
		if (zx_spifc_read_page_raw(1U, pg_buf, 0, 64, &ecc) || ecc == 2 ||
		    (le32_to_cpup((const __le32 *)pg_buf) & 0xfc000000U) != 0x14000000U) {
			printf("zwrt_slot: S1 magic mismatch\n");
			return false;
		}
#else
		printf("zwrt_slot: S1 magic mismatch\n");
		return false;
#endif
	}
	{
		static const u32 s2_cands[3] = { 0x20000U, 0x40000U, 0x80000U };
		for (i = 0; i < 3; i++) {
			u32 cand = s2_cands[i];
			if (cand >= slot_a)
				continue;
			if (zx_spifc_block_is_bad(cand / SPINAND_BLK_SIZE))
				continue;
			if (!zx_spifc_read_page_raw(cand / SPINAND_PAGE_SIZE, pg_buf, 0, 64, &ecc) && ecc != 2 &&
			    (!memcmp(pg_buf + 0x10, "133s", 4) || !memcmp(pg_buf + 0x10, "132s", 4))) {
				s2_off = cand;
				s2_len = le32_to_cpup((const __le32 *)(pg_buf + 0x14));
				s2_end = s2_off + 0x200U + s2_len;
				break;
			}
		}
	}
#if BOARD_MTD1_SIZE == 0x00200000U
	/* Plaintext 2 MiB Stage-2 (e.g. SG350H raw2 @ 0x20000..~0x0d1630): no '133s'/'132s' hdr.
	 * Mirror host zwrt_uboot_install.c: scan backwards from slotA to verify factory Stage-2
	 * ends within [0x20000, UBOOT_SLOT_A_OFF).
	 */
	if (!s2_off) {
		u32 first_pg = SPINAND_BLK_SIZE / SPINAND_PAGE_SIZE;
		u32 end_pg = slot_a / SPINAND_PAGE_SIZE;
		u32 last_used = SPINAND_BLK_SIZE;

		for (p = end_pg; p > first_pg; p--) {
			u32 pg = p - 1U;
			u32 k;

			if (zx_spifc_block_is_bad(pg / SPINAND_PAGES_PER_BLK))
				continue;
			if (zx_spifc_read_page_raw(pg, pg_buf, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2) {
				printf("zwrt_slot: raw2 scan pg 0x%x err (ecc=%u)\n", pg, ecc);
				return false;
			}
			for (k = SPINAND_PAGE_SIZE; k > 0; k--) {
				if (pg_buf[k - 1U] != 0xffU) {
					last_used = pg * SPINAND_PAGE_SIZE + k;
					break;
				}
			}
			if (last_used > SPINAND_BLK_SIZE)
				break;
		}
		if (last_used > SPINAND_BLK_SIZE) {
			s2_off = SPINAND_BLK_SIZE;
			s2_end = last_used;
			s2_len = s2_end - s2_off;
		}
	}
#endif
#if BOARD_MTD1_SIZE == 0x00100000U
	/* 1 MiB mtd0 (SR1010): Stage-1 SPL @ 0x0..0x40000 ("132s" @ +0x10), Stage-2 lives in
	 * firmware-slot1/2 (0x600000 / 0x2f00000), single ZWRT slot @ 0x40000..0x80000, stock Env
	 * range @ 0x80000..0x100000. Verify Stage-1 header fits strictly below slot_a (0x40000).
	 */
	if (zx_spifc_block_is_bad(0) ||
	    zx_spifc_read_page_raw(0, pg_buf, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2) {
		printf("zwrt_slot: 1M Stage-1 read err (ecc=%u)\n", ecc);
		return false;
	}
	if (!memcmp(pg_buf + 0x10, "132s", 4) || !memcmp(pg_buf + 0x10, "133s", 4)) {
		s2_off = 0U;
		s2_len = le32_to_cpup((const __le32 *)(pg_buf + 0x14));
		s2_end = 0x200U + s2_len;
	}
	if (!s2_len || s2_len > slot_a || s2_end > slot_a) {
		printf("zwrt_slot: 1M S1 bounds bad (len=0x%x slotA=0x%x)\n", s2_len, slot_a);
		return false;
	}
	(void)guard_offs;
	(void)cfg_off;
#else
	if (!s2_off || !s2_len || s2_len > slot_a || s2_end > slot_a) {
		printf("zwrt_slot: S2 bounds bad (off=0x%x len=0x%x slotA=0x%x)\n",
		       s2_off, s2_len, slot_a);
		return false;
	}

	for (i = 0; i < 2; i++) {
		u32 g_off = guard_offs[i];
		u32 g_blk = g_off / SPINAND_BLK_SIZE;

		/* 2 MiB contiguous layouts (2m-512k / 2m-128k) have no spare guard gap */
		if (g_off == slot_b || g_off == cfg_off ||
		    g_off == UBOOT_STOCK_ENV_OFF)
			continue;
		if (zx_spifc_block_is_bad(g_blk)) {
			printf("zwrt_slot: guard blk %u bad\n", g_blk);
			return false;
		}
		for (p = 0; p < SPINAND_PAGES_PER_BLK; p++) {
			if (zx_spifc_read_page_raw(g_blk * SPINAND_PAGES_PER_BLK + p, pg_buf, 0, SPINAND_PAGE_SIZE, &ecc) ||
			    ecc == 2 || !page_is_all_ff(pg_buf)) {
				printf("zwrt_slot: guard blk %u pg %u not FF (ecc=%u)\n",
				       g_blk, p, ecc);
				return false;
			}
		}
	}
#endif
	{
		enum { SLOT_VIRGIN = 0, SLOT_VALID = 1, SLOT_DAMAGED = 2 };
		const bool is_dual = (slot_offs[1] != slot_offs[0]);
		u8 state[2] = { SLOT_VIRGIN, SLOT_VIRGIN };
		u8 dmg_mask = 0;

		for (i = 0; i < 2; i++) {
			u32 s_pg = slot_offs[i] / SPINAND_PAGE_SIZE;
			u32 s_blk = slot_offs[i] / SPINAND_BLK_SIZE, b;
			if (i == 1 && !is_dual)
				continue;
			for (b = 0; b < UBOOT_SLOT_BLKS; b++) {
				if (zx_spifc_block_is_bad(s_blk + b)) {
					printf("zwrt_slot: slot %u has bad blk\n", i);
					return false;
				}
			}
			if (zx_spifc_read_page_raw(s_pg, pg_buf, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2) {
				printf("zwrt_slot: slot %u hdr read err (ecc=%u)\n", i, ecc);
				state[i] = SLOT_DAMAGED;
				dmg_mask |= BIT(i);
				continue;
			}
			if (!page_is_all_ff(pg_buf)) {
				if (!zx_page_is_valid_uimg(pg_buf) || !zx_slot_data_crc_ok(s_pg, pg_buf)) {
					printf("zwrt_slot: slot %u bad uimg\n", i);
					state[i] = SLOT_DAMAGED;
					dmg_mask |= BIT(i);
				} else {
					state[i] = SLOT_VALID;
				}
			} else {
				state[i] = SLOT_VIRGIN;
				for (p = 1; p < UBOOT_SLOT_PAGES; p++) {
					if (zx_spifc_read_page_raw(s_pg + p, pg_buf, 0, SPINAND_PAGE_SIZE, &ecc) ||
					    ecc == 2 || !page_is_all_ff(pg_buf)) {
						printf("zwrt_slot: slot %u virgin pg %u not FF\n", i, p);
						state[i] = SLOT_DAMAGED;
						dmg_mask |= BIT(i);
						break;
					}
				}
			}
		}

		/*
		 * Self-heal invariant: allow overwriting a single damaged slot ONLY on
		 * dual-slot layouts when the sibling slot holds a verified ZWRT uImage
		 * (proving ZWRT dual-slot deployment; virgin sibling still fails closed
		 * to protect OEM blobs) AND the requested slot_mask heals the damaged
		 * slot rather than overwriting the sole healthy copy alone.
		 */
		if (dmg_mask) {
			u32 d = (dmg_mask == BIT(0)) ? 0U : 1U;
			u32 sib = d ^ 1U;

			if (!is_dual || dmg_mask == 0x03U || state[sib] != SLOT_VALID)
				return false;
			if (!(slot_mask & BIT(d))) {
				printf("zwrt_slot: slot %u sole healthy (slot %u bad)\n", sib, d);
				return false;
			}
			printf("zwrt_slot: heal slot %u (sib %u ok)\n", d, sib);
			if (damaged_mask_out)
				*damaged_mask_out = dmg_mask;
		}
	}
	return true;
#endif
}

int zwrt_update_uboot_slots(const u8 *uimg, u32 len, u8 slot_mask)
{
	u8 pg_src[SPINAND_PAGE_SIZE] __attribute__((aligned(8)));
	u8 readback[SPINAND_PAGE_SIZE] __attribute__((aligned(8)));
	u32 magic, hcrc, dsize, pay_len, load, ep, dcrc, calc_hcrc, calc_dcrc, first_insn;
	u8 hdr_copy[64], damaged_mask = 0;
	u32 slot_offs[2] = { UBOOT_SLOT_B_OFF, UBOOT_SLOT_A_OFF }; /* Canary Slot B first! */
	u8  slot_bits[2] = { BIT(1), BIT(0) };
	int s;

	if (!uimg || len < 64 || len > UBOOT_SLOT_SIZE || !(slot_mask & 3))
		return -EINVAL;
	if (!zx_verify_live_mtd1_slots_safe(readback, slot_mask, &damaged_mask)) {
		printf("zwrt_nand: REFUSED mtd1 slot write (unverified Stage-2/guard layout)\n");
		return -EROFS;
	}
	/* If Slot A is damaged and Slot B is the sole healthy copy, heal Slot A
	 * first (with readback verification) before touching Slot B on slot=both. */
	if (damaged_mask == BIT(0) && UBOOT_SLOT_A_OFF != UBOOT_SLOT_B_OFF) {
		slot_offs[0] = UBOOT_SLOT_A_OFF;
		slot_offs[1] = UBOOT_SLOT_B_OFF;
		slot_bits[0] = BIT(0);
		slot_bits[1] = BIT(1);
	}

	magic = be32_to_cpup((const __be32 *)(uimg + 0));
	hcrc  = be32_to_cpup((const __be32 *)(uimg + 4));
	dsize = be32_to_cpup((const __be32 *)(uimg + 12));
	load  = be32_to_cpup((const __be32 *)(uimg + 16));
	ep    = be32_to_cpup((const __be32 *)(uimg + 20));
	dcrc  = be32_to_cpup((const __be32 *)(uimg + 24));

	if (magic != 0x27051956U || load != ZWRT_UBOOT_TEXT_BASE || ep != ZWRT_UBOOT_TEXT_BASE ||
	    dsize > (len - 64U))
		return -EINVAL;
	pay_len = 64U + dsize;

	memcpy(hdr_copy, uimg, 64);
	memset(hdr_copy + 4, 0, 4);
	calc_hcrc = crc32(0, hdr_copy, 64);
	calc_dcrc = crc32(0, uimg + 64, dsize);
	first_insn = le32_to_cpup((const __le32 *)(uimg + 64));
	if (calc_hcrc != hcrc || calc_dcrc != dcrc || ((first_insn >> 26) != 0x05))
		return -EBADMSG;

	for (s = 0; s < 2; s++) {
		u32 base_off = slot_offs[s];
		u32 base_blk = base_off / SPINAND_BLK_SIZE;
		u32 b, p_idx;

		if (!(slot_mask & slot_bits[s]))
			continue;
		/* Single-slot tail layout aliases Slot A and Slot B: skip only if s==0 already wrote it */
		if (s == 1 && (slot_mask & slot_bits[0]) && slot_offs[1] == slot_offs[0])
			continue;

		g_slot_unlock_min_page = base_off / SPINAND_PAGE_SIZE;
		g_slot_unlock_max_page = (base_off + UBOOT_SLOT_SIZE) / SPINAND_PAGE_SIZE;

		for (b = 0; b < UBOOT_SLOT_BLKS; b++) {
			int eret;
			if (zx_spifc_block_is_bad(base_blk + b)) {
				printf("zwrt_slot: bad blk %u (slot %u)\n", base_blk + b, s);
				g_slot_unlock_min_page = g_slot_unlock_max_page = 0;
				return -EIO;
			}
			eret = zx_spifc_erase_block_raw(base_blk + b);
			if (eret) {
				printf("zwrt_slot: erase blk %u failed (%d)\n", base_blk + b, eret);
				g_slot_unlock_min_page = g_slot_unlock_max_page = 0;
				return -EIO;
			}
		}
		for (p_idx = 0; p_idx < UBOOT_SLOT_PAGES; p_idx++) {
			u32 page = g_slot_unlock_min_page + p_idx;
			u32 pg_off = p_idx * SPINAND_PAGE_SIZE;
			u8 ecc = 0;
			int wret = 0, rret = 0;

			memset(pg_src, 0xff, sizeof(pg_src));
			if (pg_off < pay_len)
				memcpy(pg_src, uimg + pg_off, min_t(u32, pay_len - pg_off, SPINAND_PAGE_SIZE));

			if (!page_is_all_ff(pg_src))
				wret = zx_spifc_write_page_raw(page, pg_src);
			if (!wret)
				rret = zx_spifc_read_page_raw(page, readback, 0, SPINAND_PAGE_SIZE, &ecc);
			if (wret || rret || ecc == 2 || memcmp(pg_src, readback, SPINAND_PAGE_SIZE)) {
				printf("zwrt_slot: pg 0x%x fail w=%d r=%d ecc=%u cmp=%d\n",
				       page, wret, rret, ecc,
				       (!wret && !rret) ? !!memcmp(pg_src, readback, SPINAND_PAGE_SIZE) : -1);
				g_slot_unlock_min_page = g_slot_unlock_max_page = 0;
				return -EIO;
			}
		}
		g_slot_unlock_min_page = g_slot_unlock_max_page = 0;
	}
	return 0;
}

static noinline bool zx_uimg_buf_valid(const u8 *buf, u32 *dsize_out)
{
	u32 dsize;

	if (!zx_page_is_valid_uimg(buf))
		return false;
	dsize = be32_to_cpup((const __be32 *)(buf + 12));
	if (dsize < 1024U || dsize > (UBOOT_SLOT_SIZE - 64U))
		return false;
	if (crc32(0, buf + 64, dsize) != be32_to_cpup((const __be32 *)(buf + 24)))
		return false;
	*dsize_out = dsize;
	return true;
}

int zwrt_save_lan_ip(u8 third_octet)
{
	u8 *slot_img = (u8 *)ZWRT_DUMP_SCRATCH_ADDR;
	u32 dsize = 0, dcrc, hcrc, hit_off = 0;
	__be32 *hdr32 = (__be32 *)slot_img;
	char ip_s[20], srv_s[20];

	if (third_octet > 254)
		return -EINVAL;
	{
		int r1 = zx_nand_read_skip_bad(UBOOT_SLOT_A_OFF, UBOOT_SLOT_SIZE, slot_img, UBOOT_SLOT_SIZE);
		if (r1 || !zx_uimg_buf_valid(slot_img, &dsize)) {
			int r2 = zx_nand_read_skip_bad(UBOOT_SLOT_B_OFF, UBOOT_SLOT_SIZE, slot_img, UBOOT_SLOT_SIZE);
			if (r2 || !zx_uimg_buf_valid(slot_img, &dsize)) {
				printf("zwrtip: no valid slot (rA=%d rB=%d)\n", r1, r2);
				return -EBADMSG;
			}
		}
	}

	if (!zwrt_find_ip_record_offset(slot_img, 64U, 64U + dsize, &hit_off)) {
		printf("zwrtip: IP record not found in %u B\n", dsize);
		return -EPROTO;
	}

	slot_img[hit_off + 10] = third_octet;
	dcrc = crc32(0, slot_img + 64, dsize);
	hdr32[6] = cpu_to_be32(dcrc);
	hdr32[1] = 0;
	hcrc = crc32(0, slot_img, 64);
	hdr32[1] = cpu_to_be32(hcrc);

	if (zwrt_update_uboot_slots(slot_img, 64 + dsize, 0x03))
		return -EIO;

	g_ip_cfg.ip[2] = third_octet;
	snprintf(ip_s, sizeof(ip_s), "192.168.%u.1", third_octet);
	snprintf(srv_s, sizeof(srv_s), "192.168.%u.100", third_octet);
	zwrt_sync_net_ip_vars(ip_s, srv_s);
	return 0;
}

static int do_zwrtip(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	u8 c = 0;

	(void)cmdtp;
	(void)flag;
	if (argc < 2) {
		printf("Current LAN IP: %s (use: zwrtip 192.168.<0..254>.1)\n",
		       env_get("ipaddr") ?: "192.168.1.1");
		return CMD_RET_SUCCESS;
	}
	if (!zwrt_parse_lan_ipv4(argv[1], &c)) {
		printf("zwrtip: invalid IPv4 (must be 192.168.<0..254>.1)\n");
		return CMD_RET_FAILURE;
	}
	if (zwrt_save_lan_ip(c)) {
		printf("zwrtip: dual-slot save failed\n");
		return CMD_RET_FAILURE;
	}
	printf("zwrtip: SAVED 192.168.%u.1 to Slot B+A\n", c);
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(zwrtip, 2, 0, do_zwrtip,
	   "get/set recovery LAN IP", "[192.168.X.1]");

static int do_zwrtnand(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	u32 b, bad = 0;

	(void)cmdtp;
	(void)flag;
	if (zx_spifc_init())
		return CMD_RET_FAILURE;
	if (argc >= 3 && !strcmp(argv[1], "preset"))
		return zwpt_apply_preset(argv[2]) ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
	if (argc >= 2 && !strcmp(argv[1], "ubi")) {
		struct zx_ubi_scan_summary s;
		u32 i;
#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
		if (argc >= 4 && !strcmp(argv[2], "wipe")) {
			u32 rec = 0;
			int rc = zx_ubi_edit_volume("ubi", "wipe", -1, argv[3], 0, 0, false, &rec);
			printf("UBI wipe '%s': rc=%d (recycled %u PEBs)\n", argv[3], rc, rec);
			return rc ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
		}
#endif
		{
			const char *p1 = (argc >= 3 && strcmp(argv[2], "wipe")) ? argv[2] :
					 (!zwpt_get_part("ubi", NULL, NULL) ? "ubi" : "rootfs");
			const char *p2 = (argc < 3 && zwpt_get_part("ubi", NULL, NULL) &&
					  !zwpt_get_part("rootfs_data", NULL, NULL)) ? "rootfs_data" : NULL;
			int pass;

			for (pass = 0; pass < 2; pass++) {
				const char *pn = (pass == 0) ? p1 : p2;
				if (!pn)
					continue;
				if (zx_ubi_scan_partition(pn, &s))
					return (pass == 0) ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
				printf("UBI[%s] @ 0x%08x (%u MiB): fmt=%u vtbl=%u pebs=%u/%u/%u ec=%llu/%llu/%llu\n",
				       pn, s.part_off, s.part_size >> 20, s.formatted ? 1U : 0U,
				       s.has_vtbl ? 1U : 0U, s.total_pebs, s.ubi_pebs, s.free_pebs,
				       s.min_ec, s.avg_ec, s.max_ec);
				for (i = 0; i < s.vol_count; i++) {
					printf("  vol[%u] %-16s rsvd=%4u map=%4u (%uK) t=%u auto=%u\n",
					       s.vols[i].vol_id, s.vols[i].name, s.vols[i].reserved_pebs,
					       s.vols[i].mapped_pebs, s.vols[i].reserved_pebs * 124U,
					       s.vols[i].vol_type, s.vols[i].autoresize);
				}
			}
			return CMD_RET_SUCCESS;
		}
	}

	for (b = 0; b < SPINAND_TOTAL_BLKS; b++)
		if (zx_spifc_block_is_bad(b))
			bad++;
	printf(BOARD_BANNER_NAME " SPI-NAND: %s | bad_blocks=%u/%u | fence=[0x%08x..0x%08x) | active_layout=%s\n",
	       g_info.model, bad, SPINAND_TOTAL_BLKS,
	       ZWRT_FENCE_START, g_info.fence_end, zwpt_active_layout_name());
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(zwrtnand, 5, 0, do_zwrtnand,
	   "SPI-NAND/UBI/ZWPT manager",
	   "[info|ubi|preset <name>]");
