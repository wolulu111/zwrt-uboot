/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * ZTE ZX279133 (11 models) & ZX279132 (G7615 V1) Multi-Board U-Boot v2026.10 Header
 * Hardware profiles auto-generated from compiled ZWRT Device Trees in zwrt_board_profiles.h.
 */
#ifndef _ZTE_ZX27913X_H_
#define _ZTE_ZX27913X_H_

#include <linux/types.h>
#include <linux/bitops.h>
#include "zwrt_board_profiles.h"

#define ZX_DENALI_REG_BASE       0x01000000UL
#define ZX_DENALI_DATA_BASE      0x01080000UL
#define ZX_LSP0_CRM_BASE         0x10d00000UL
#define ZX_UART0_BASE            0x10d0d000UL
#define ZX_SPIFC_BASE            0x10d0f000UL
#define ZX_GPIO_BASE             0x10d10000UL
#define ZX_IDM_CCI_BASE          0x10e00078UL
#define ZX_TOPCRM_BASE           0x10e10000UL
#define ZX_UNI_SERDES_RST_REG    0x10e10070UL
#define ZX_BOOT_CTRL_REG         0x10e10170UL
#define ZX_WDT_RESET_FALLBACK    0x10e10204UL
#define ZX_WDT_RESET_MASK_REG    0x10e10208UL
#define ZX_PINCTRL_BASE          0x10e20000UL
#define ZX_LSP1_CRM_BASE         0x14f00000UL
#define ZX_MDIO0_BASE            0x14f01000UL
#define ZX_MDIO1_BASE            0x14f02000UL
#define ZX_I2C0_BASE             0x14f03000UL
#define ZX_SSP0_BASE             0x14f05000UL
#define ZX_WDT0_BASE             0x14f09000UL
#define ZX_EFUSE_BASE            0x14f11000UL
#define ZX_UNI_SERDES_BASE       0x16100000UL
#define ZX_PON_ROUTE_REG         0x17000080UL
#define ZX_PPS_BASE              0x18000000UL
#define ZX_NPPT_BASE             0x19000000UL
#define ZX_IDM_BASE              0x19280000UL
#define ZX_XPCS0_BASE            0x1a000000UL
#define ZX_XPCS1_BASE            0x1b000000UL

#ifndef BOARD_IS_ZX279131
#define BOARD_IS_ZX279131        0
#endif
#ifndef BOARD_IS_ZX279132
#define BOARD_IS_ZX279132        0
#endif

#define SPINAND_PAGE_SIZE        BOARD_NAND_PAGE_SIZE
#define SPINAND_PAGES_PER_BLK    64U
#define SPINAND_BLK_SIZE         (SPINAND_PAGE_SIZE * SPINAND_PAGES_PER_BLK)
#define SPINAND_PLANE_COL_BIT    (SPINAND_PAGE_SIZE << 1)
#define SPINAND_MAX_BLKS         4096U		/* Supports up to 512 MiB SPI-NAND */
#define SPINAND_TOTAL_BLKS       zx_spifc_total_blks()

#ifndef BOARD_MTD1_SIZE
#define BOARD_MTD1_SIZE          0x00300000U	/* 3 MiB default (2 MiB = 0x00200000U) */
#endif
#ifndef BOARD_STOCK_ENV_SIZE
#define BOARD_STOCK_ENV_SIZE     0x00020000U	/* 128 KiB default (SG350H = 0x00080000U) */
#endif
#ifndef BOARD_EXT_PHY_MDIO_BUS
#define BOARD_EXT_PHY_MDIO_BUS   0U		/* 0 = MDIO0@0x14f01000, 1 = MDIO1@0x14f02000 */
#endif
#ifndef BOARD_EXT_PHY_ADDR
#define BOARD_EXT_PHY_ADDR       0xffU		/* 0xff = auto-probe */
#endif

#if BOARD_MTD1_SIZE == 0x00200000U
/*
 * 2 MiB boot/u-boot partition: runtime CRC32 auto-detection in zx27913x_spifc_nand.c
 * mirrors host zwrt_uboot_install.c to distinguish 2m-512k (512 KiB stock Env @ 0x180000,
 * slots @ 0x0e0000/0x120000, cfg @ 0x160000) vs 2m-128k (128 KiB stock Env @ 0x180000,
 * slots @ 0x100000/0x140000, cfg @ 0x1a0000), failing closed if stock Env CRC32 is unverified.
 */
struct zx_mtd1_layout {
	u32  slot_a;
	u32  slot_b;
	u32  cfg_off;
	u32  cfg_size;
	u32  env_size;
	bool probed;
	bool verified;
	bool tail_slot;
};
const struct zx_mtd1_layout *zx_mtd1_layout(void);
static inline bool zx_mtd1_layout_verified(void)  { return zx_mtd1_layout()->verified; }
static inline bool zx_mtd1_tail_slot_active(void) { return zx_mtd1_layout()->tail_slot; }
#define UBOOT_SLOT_A_OFF         (zx_mtd1_layout()->slot_a)
#define UBOOT_SLOT_B_OFF         (zx_mtd1_layout()->slot_b)
#define UBOOT_SLOT_SIZE          0x00040000U
#define UBOOT_STOCK_ENV_OFF      0x00180000U
#define UBOOT_STOCK_ENV_SIZE     (zx_mtd1_layout()->env_size)
#define ZWRT_CFG_POOL_OFF        (zx_mtd1_layout()->cfg_off)
#define ZWRT_CFG_POOL_SIZE       (zx_mtd1_layout()->cfg_size)
#elif BOARD_MTD1_SIZE == 0x00100000U
/*
 * 1 MiB mtd0 bootloader (e.g. ZXSLC SR1010):
 *   0x000000..0x040000 (256 KiB): Stage-1 SPL (RO)
 *   0x040000..0x080000 (256 KiB): single-slot ZWRT U-Boot .uimg (disjoint from saveenv)
 *   0x080000..0x100000 (512 KiB): stock Env erase range (offset=0x80000, length=0x80000)
 * Stage-2 U-Boot (1.5 MiB) lives at the head of firmware-slot1/2 (0x600000 / 0x2f00000).
 */
#define UBOOT_SLOT_A_OFF         0x00040000U
#define UBOOT_SLOT_B_OFF         0x00040000U
#define UBOOT_SLOT_SIZE          0x00040000U
#define UBOOT_STOCK_ENV_OFF      0x00080000U
#define UBOOT_STOCK_ENV_SIZE     0x00080000U
#define ZWRT_CFG_POOL_OFF        0x00000000U
#define ZWRT_CFG_POOL_SIZE       0x00000000U
#elif BOARD_NAND_PAGE_SIZE == 4096U
/* 3 MiB u-boot partition on 4 KiB-page / 256 KiB-PEB SPI-NAND (e.g. G100):
 * PEB 7 (0x1c0000) Slot A, PEB 8 (0x200000) Slot B, PEB 10 (0x280000) 256K stock Env,
 * PEB 11 (0x2c0000) 256K cfg pool — strictly 256 KiB aligned and disjoint from Env.
 */
#define UBOOT_SLOT_A_OFF         0x001c0000U
#define UBOOT_SLOT_B_OFF         0x00200000U
#define UBOOT_SLOT_SIZE          0x00040000U
#define UBOOT_STOCK_ENV_OFF      0x00280000U
#define UBOOT_STOCK_ENV_SIZE     0x00040000U
#define ZWRT_CFG_POOL_OFF        0x002c0000U
#define ZWRT_CFG_POOL_SIZE       0x00040000U
#else
/* 3 MiB u-boot partition tail dual-slot + 3-block zero-wear cfg pool (SOBS v1.0) */
#define UBOOT_SLOT_A_OFF         0x001c0000U
#define UBOOT_SLOT_B_OFF         0x00220000U
#define UBOOT_SLOT_SIZE          0x00040000U
#define UBOOT_STOCK_ENV_OFF      0x00280000U
#define UBOOT_STOCK_ENV_SIZE     0x00020000U
#define ZWRT_CFG_POOL_OFF        0x002a0000U
#define ZWRT_CFG_POOL_SIZE       0x00060000U
#endif
#if BOARD_MTD1_SIZE == 0x00100000U
static inline bool zx_mtd1_tail_slot_active(void) { return true; }
#elif BOARD_MTD1_SIZE != 0x00200000U
static inline bool zx_mtd1_tail_slot_active(void) { return false; }
#endif
#define UBOOT_SLOT_A_PAGE        (UBOOT_SLOT_A_OFF / SPINAND_PAGE_SIZE)
#define UBOOT_SLOT_B_PAGE        (UBOOT_SLOT_B_OFF / SPINAND_PAGE_SIZE)
#define UBOOT_SLOT_PAGES         (UBOOT_SLOT_SIZE / SPINAND_PAGE_SIZE)
#define UBOOT_SLOT_BLKS          (UBOOT_SLOT_SIZE / SPINAND_BLK_SIZE)

/* Per-board DTS-derived hardware RO fence & runtime-probed NAND geometry */
#define ZWRT_FENCE_START         BOARD_FENCE_START
#define ZWRT_FLASH_TOTAL         zx_spifc_flash_total()
#define ZWRT_BBT_GUARD_OFF       zx_spifc_bbt_guard_off()
#define ZWRT_FENCE_MIN_PAGE      (BOARD_FENCE_START / SPINAND_PAGE_SIZE)

/*
 * Zero-wear warm-reboot cookie:
 *   - ZX279132: 0x9fffff80 (inside secmon@9ef80000, SOBS v1.0 / Syzygy compatible)
 *   - ZX279133: 0x8fafff80 (page 0x8faff000..0x8fb00000: strictly above the 2 MiB
 *     BTTL SEC ipsec_reserved@8f800000..8fa00000 ring, avoids NPU reserved pools
 *     and stays below 256M/512M/1G DDR top; dynamically protected via /reserved-memory)
 */
#if BOARD_IS_ZX279132
#define ZWRT_WARM_COOKIE_ADDR      (BOARD_DRAM_TOP - 0x80UL)
#else
#define ZWRT_WARM_COOKIE_ADDR      0x8fafff80UL
#define ZWRT_WARM_COOKIE_NODE      "zwrt-warm-cookie@8faff000"
#endif
#define ZWRT_WARM_COOKIE_ALT_ADDR  0x8fafff80UL
#define ZWRT_WARM_COOKIE_MAGIC     0x53595a48U /* "SYZH" */
#define ZWRT_WARM_COOKIE_INV       0xaca6a5b7U /* ~ZWRT_WARM_COOKIE_MAGIC */

/* Unified mtd1 tail 3-block reverse zero-wear G76P/ZWPT pool on BOTH ZX279132 & ZX279133 */
#define ZWRT_USE_MTD1_CFG_POOL     1
#define ZWRT_CFG_BLK_MIN           (ZWRT_CFG_POOL_OFF / SPINAND_BLK_SIZE)
#define ZWRT_CFG_BLK_MAX           ((ZWRT_CFG_POOL_OFF + ZWRT_CFG_POOL_SIZE) / SPINAND_BLK_SIZE)
#define ZWRT_CFG_POOL_MIN_PAGE     (ZWRT_CFG_POOL_OFF / SPINAND_PAGE_SIZE)
#define ZWRT_CFG_POOL_MAX_PAGE     ((ZWRT_CFG_POOL_OFF + ZWRT_CFG_POOL_SIZE) / SPINAND_PAGE_SIZE)
#if BOARD_IS_ZX279132 && BOARD_FENCE_START > 0x01980000U
#define ZWRT_LEGACY_G76P_BLK_START (0x01980000U / SPINAND_BLK_SIZE)
#define ZWRT_LEGACY_G76P_BLK_END   (0x01a00000U / SPINAND_BLK_SIZE)
#else
#define ZWRT_LEGACY_G76P_BLK_START 0U
#define ZWRT_LEGACY_G76P_BLK_END   0U
#endif

#define ZWRT_BOOTMETA_OFF    BOARD_BOOTMETA_OFF
#define ZWRT_BOOTMETA_SIZE   0x00100000U
#define ZWRT_ZWBM_BLK_START  (BOARD_BOOTMETA_OFF / SPINAND_BLK_SIZE)
#define ZWRT_ZWBM_BLK_END    ((BOARD_BOOTMETA_OFF / SPINAND_BLK_SIZE) + 4U)
#define ZWRT_ZWPT_BLK_START  ((BOARD_BOOTMETA_OFF / SPINAND_BLK_SIZE) + 4U)
#define ZWRT_ZWPT_BLK_END    ((BOARD_BOOTMETA_OFF / SPINAND_BLK_SIZE) + 8U)

#define ZWRT_DEF_KERN_OFF    BOARD_DEF_KERN_OFF
#define ZWRT_DEF_KERN_SIZE   BOARD_DEF_KERN_SIZE
#define ZWRT_DEF_UBI_OFF     BOARD_DEF_UBI_OFF
#define ZWRT_DEF_UBI_SIZE    BOARD_DEF_UBI_SIZE

#define ZX_NET_ABORT_LISTEN_PORT 37541U
#define ZX_NET_ABORT_REPLY_PORT  37540U
#define ZX_DNS_PORT              53U
#define ZX_TELNET_PORT           23U

#define ZWRT_KERNEL_LOAD_ADDR      0x80200000UL
#define ZWRT_UBOOT_TEXT_BASE       0x81000000UL
#define ZWRT_TRAMP_STAGE_ADDR      0x83ef0000UL
#define ZWRT_DTB_STAGE_ADDR        0x83f00000UL
#define ZWRT_INITRD_STAGE_ADDR     0x85000000UL
#define ZWRT_DUMP_SCRATCH_ADDR     0x89000000UL
#define ZWRT_STREAM_CACHE_BASE     0x8c000000UL
#define ZWRT_ETH_SE_HASH_BASE      0x8d000000UL
#define ZWRT_ETH_BMU_BASE          0x8e000000UL
#define ZWRT_ETH_DMA_BASE          0x90000000UL
#define ZWRT_UPLOAD_BUF_ADDR       0x91000000UL
#define ZWRT_UPLOAD_MAX_SIZE       0x0c000000UL

struct zwrt_ip_record {
	char magic[8];
	u8   ip[4];
	u32  reserved;
} __packed;

struct zwbm_record {
	char magic[4];
	u32  version;
	u32  seq;
	u8   active_slot;
	u8   try_count;
	u8   force_httpd;
	u8   reserved0;
	char last_err[40];
	u32  crc32;
} __packed;

#define ZWPT_MAX_PARTS 10

struct zwpt_entry {
	char name[24];
	u32  offset;
	u32  size;
} __packed;

struct zwpt_table {
	char magic[4];
	u32  version;
	u32  seq;
	u32  count;
	struct zwpt_entry parts[ZWPT_MAX_PARTS];
	u32  crc32;
} __packed;

extern u32 g_boot_mode;
extern u32 g_entry_el;
extern u64 g_orig_vbar_el3;
extern u64 g_orig_scr_el3;
extern u64 g_orig_vbar_el2;

extern struct zwrt_ip_record g_ip_cfg;
void zwrt_sync_net_ip_vars(const char *ip_s, const char *srv_s);
void zwrt_digest32_to_hex(const u8 digest[32], char out_hex[65]);
void zwrt_sha256_to_hex(const u8 *data, u32 len, char out_hex[65]);
void zx_wdt_pet_all(void);
int  zx_gpio_get_value(unsigned int gpio);
void zx_gpio_set_output(unsigned int gpio, int value);
int  zx_pinctrl_mux_gpio(unsigned int gpio);
void zx_pinctrl_mux_mdio0(void);
void zx_pinctrl_mux_ssp0(void);
void zx_pinctrl_decouple_ssp0_pads(void);
bool zx_board_phy_rst_just_released(void);
extern bool g_zwrt_cli_idle;
void zwrt_bg_quiesce_for_linux(void);
u32  zx_board_stock_lsp1_14(void);
u32  zx_board_stock_pinctrl_mux(unsigned int idx);
int  zx_board_pre_snap_pin_mux(unsigned int pin);
void zx_board_restore_pre_linux_clocks(void);
bool zwrt_poll_recovery_key(const char **name_out);
const char *zwrt_keys_status_str(void);
void zwrt_blink_recovery_cue(void);
void zwrt_set_los_failsafe_led(bool on);
bool zx_board_led_set_role(enum zx_led_role role, bool on);
void zx_board_leds_clear_all(void);
void zx_led_sr_set(unsigned int bit_idx, bool on);
void zx_led_sr_clear_all(void);

struct zx_spinand_info {
	bool initialized;
	bool has_tail_bbt;
	bool is_denali;
	u8   denali_ecc_bits;
	u32  boot_ctrl;
	u32  fence_end;
	u32  spifc_ver;
	u32  spifc_timing;
	u8   id[3];
	const char *model;
	u32  size_mib;
	u32  oob_size;
	u8   planes;
	u8   ecc_mode;
	u8   flags;
};

int zx_spifc_init(void);
const struct zx_spinand_info *zx_spifc_get_info(void);
void zx_spifc_read_jedec4(u8 id_addr0[4], u8 id_dummy[4]);
u32  zx_spifc_fence_end(void);
u32  zx_spifc_flash_total(void);
u32  zx_spifc_total_blks(void);
u32  zx_spifc_bbt_guard_off(void);
bool zx_spifc_range_is_writable(u32 flash_off, u32 len);
bool zx_nand_page_is_fenced_writable(u32 page);
void zx_spifc_set_bootmeta_unlock(bool en);
/* Optional SR1010 external Stage-2 RO protection & AES-128-ECB FIT boot */
#ifndef BOARD_SR1010_AES_FIT
#define BOARD_SR1010_AES_FIT     0
#endif
#ifndef BOARD_USES_PON_SERDES
#define BOARD_USES_PON_SERDES    0
#endif
#define ZX_PON_SERDES_BASE       0x16000000UL
#ifndef BOARD_STAGE2_SKIP_BYTES
#define BOARD_STAGE2_SKIP_BYTES  0U
#endif
#ifndef BOARD_STAGE2_SLOT1_OFF
#define BOARD_STAGE2_SLOT1_OFF   0U
#endif
#ifndef BOARD_STAGE2_SLOT2_OFF
#define BOARD_STAGE2_SLOT2_OFF   0U
#endif
#if BOARD_SR1010_AES_FIT
void zx_spifc_set_stage2_unlock(bool en);
#endif
#define ZX_HAS_DENALI_DRIVER     (!BOARD_IS_ZX279132 && IS_ENABLED(CONFIG_ZTE_ZX27913X_DENALI_NAND))
#define ZX_HAS_SPIFC_DRIVER      IS_ENABLED(CONFIG_ZTE_ZX27913X_SPIFC_NAND)

#if ZX_HAS_DENALI_DRIVER
int  zx_denali_init(struct zx_spinand_info *info, u32 boot_ctrl);
void zx_denali_read_jedec4(u8 id_addr0[4], u8 id_dummy[4]);
void zx_denali_quiesce_for_linux(void);
int  zx_denali_read_page_raw(u32 page, u8 *buf, u32 col, u32 len, u8 *ecc_level_out);
int  zx_denali_write_page_raw(u32 page, const u8 *buf);
int  zx_denali_erase_block_raw(u32 blk);
int  zx_denali_mark_block_bad(u32 blk);
#endif
void zx_pinctrl_mux_mdio1(void);
bool zx_bootmeta_overlaps_live_kernel(void);
u32  zx_cfg_pool_good_blks(void);
void zx_spifc_quiesce_for_linux(void);
int zx_spifc_read_page_raw(u32 page, u8 *buf, u32 col, u32 len, u8 *ecc_level_out);
int zx_spifc_block_is_bad(u32 blk);
int zx_spifc_mark_block_bad(u32 blk);
int zx_spifc_erase_block_raw(u32 blk);
int zx_spifc_write_page_raw(u32 page, const u8 *buf);
int zx_nand_read_skip_bad(u32 part_off, u32 part_span, u8 *dst, u32 len);
int zx_nand_flash_partition(const char *part_name, const u8 *data, u32 len, bool tail_clean);
int zx_nand_erase_partition(const char *part_name);
int zx_nand_patch_bytes(u32 flash_off, const u8 *data, u32 len, u32 *blks_touched_out);
int zx_nand_erase_range_fenced(u32 flash_off, u32 len, u32 *erased_out, u32 *skipped_bad_out);

struct ubi_vol_spec {
	const char *name;
	const u8   *data;
	u32         data_len;
	u8          vol_type;
	u8          autoresize;
};

struct zx_raw_flash_ctx {
	u32       seg_offs[4];
	u32       seg_sizes[4];
	u32       nsegs;
	u32       seg_idx;
	u32       cur_blk;
	u32       end_blk;
	const u8 *data;
	u32       len;
	u32       written;
	bool      tail_clean;
	bool      clean_dirty_only;
	u8        consec_bad;
	u32       done_blks;
	u32       total_blks;
};

struct zx_ubi_wrap_ctx {
	u32                 seg_offs[4];
	u32                 seg_sizes[4];
	u32                 nsegs;
	u32                 seg_idx;
	u32                 cur_blk;
	u32                 image_seq;
	u64                 sqnum;
	struct ubi_vol_spec vols[4];
	u32                 vol_lebs[4];
	u32                 nvols;
	u8                  phase;
	u8                  consec_bad;
	u32                 vtbl_idx;
	u32                 vol_idx;
	u32                 leb_idx;
	u32                 done_blks;
	u32                 total_blks;
};

int zx_nand_raw_ctx_init(struct zx_raw_flash_ctx *ctx, u32 part_off, u32 part_sz,
			 const u8 *data, u32 len, bool tail_clean);
int zx_nand_raw_part_ctx_init(struct zx_raw_flash_ctx *ctx, const char *part_name,
			      const u8 *data, u32 len, bool tail_clean);
int zx_nand_raw_concat_ctx_init(struct zx_raw_flash_ctx *ctx, const u8 *data, u32 len);
int zx_nand_raw_ctx_step(struct zx_raw_flash_ctx *ctx);
int zx_nand_ubi_wrap_ctx_init(struct zx_ubi_wrap_ctx *ctx, const char *part_name,
			      const struct ubi_vol_spec *vols, u32 nvols, bool is_concat);
int zx_nand_ubi_wrap_ctx_step(struct zx_ubi_wrap_ctx *ctx);

int zx_nand_ubi_wrap_flash(const char *part_name, const struct ubi_vol_spec *vols, u32 nvols);
bool zx_nand_has_concat_ubi(void);
int zx_nand_ubi_wrap_flash_concat(const struct ubi_vol_spec *vols, u32 nvols);
int zx_nand_flash_concat_raw(const u8 *data, u32 len);
int zx_nand_wipe_concat_volume(const char *vol_name);

#define ZX_UBI_MAX_VOLS 16

struct zx_ubi_vol_entry {
	u32  vol_id;
	u32  reserved_pebs;
	u32  mapped_pebs;
	u32  alignment;
	u8   vol_type;
	u8   upd_marker;
	u8   autoresize;
	char name[64];
};

struct zx_ubi_scan_summary {
	bool formatted;
	bool has_vtbl;
	u32  part_off;
	u32  part_size;
	u32  total_pebs;
	u32  bad_pebs;
	u32  ubi_pebs;
	u32  free_pebs;
	u32  non_ubi_pebs;
	u32  reserved_total;
	u32  image_seq;
	u64  min_ec;
	u64  max_ec;
	u64  avg_ec;
	u64  max_sqnum;
	u32  vtbl_blk[2];
	u32  vol_count;
	struct zx_ubi_vol_entry vols[ZX_UBI_MAX_VOLS];
};

int zx_ubi_scan_partition(const char *part_name, struct zx_ubi_scan_summary *out);
int zx_ubi_format_partition(const char *part_name);
int zx_ubi_edit_volume(const char *part_name, const char *op, int vol_id,
		       const char *name, u32 pebs, u8 vol_type, bool autoresize,
		       u32 *affected_pebs_out);
int zx_ubi_write_volume(const char *part_name, u32 vol_id, const u8 *data, u32 len);
int zx_ubi_read_volume(const char *part_name, u32 vol_id, u8 *dst, u32 max_len,
		       u32 *out_len, char *vol_name_out, size_t name_cap);
int zx_ubi_find_volume_by_name(const char *part_name, const char *vol_name,
			       u32 *vol_id_out);

void zwpt_get_table(struct zwpt_table *out, bool *is_custom);
int zwpt_get_part(const char *name, u32 *off_out, u32 *size_out);
int zwpt_apply_preset(const char *preset_name);
int zwpt_save_custom_spec(const char *spec, u32 *seq_out);
const char *zwpt_active_layout_name(void);
int zx_nand_flash_range(u32 part_off, u32 part_sz, const u8 *data, u32 len, bool tail_clean);
int zwrt_update_uboot_slots(const u8 *uimg, u32 len, u8 slot_mask);
int zwrt_save_lan_ip(u8 third_octet);

static inline bool zwrt_parse_lan_ipv4(const char *s, u8 *third_out)
{
	unsigned int oct[4] = { 0, 0, 0, 0 };
	int idx;

	if (!s)
		return false;
	for (idx = 0; idx < 4; idx++) {
		unsigned int val = 0, digits = 0;

		while (*s >= '0' && *s <= '9') {
			val = val * 10U + (unsigned int)(*s - '0');
			if (val > 255U || ++digits > 3U)
				return false;
			s++;
		}
		if (!digits)
			return false;
		oct[idx] = val;
		if (idx < 3) {
			if (*s != '.')
				return false;
			s++;
		}
	}
	if (*s != '\0' || oct[0] != 192U || oct[1] != 168U || oct[2] > 254U || oct[3] != 1U)
		return false;
	if (third_out)
		*third_out = (u8)oct[2];
	return true;
}

static inline bool zwrt_find_ip_record_offset(const u8 *buf, u32 start_off,
					       u32 end_off, u32 *hit_off_out)
{
	u32 i, hits = 0, hit = 0;

	if (!buf || end_off < start_off || (end_off - start_off) < 16U)
		return false;
	for (i = start_off; i + 16U <= end_off; i++) {
		bool is_zw = (buf[i] == 'Z' && buf[i + 1] == 'W' && buf[i + 2] == 'R' &&
		              buf[i + 3] == 'T' && buf[i + 4] == 'I' && buf[i + 5] == 'P' &&
		              buf[i + 6] == '0' && buf[i + 7] == '\0');
		bool is_lg = (buf[i] == 'G' && buf[i + 1] == '7' && buf[i + 2] == '6' &&
		              buf[i + 3] == '1' && buf[i + 4] == '5' && buf[i + 5] == 'I' &&
		              buf[i + 6] == 'P' && buf[i + 7] == '\0');
		if ((is_zw || is_lg) &&
		    buf[i + 8] == 192U && buf[i + 9] == 168U &&
		    buf[i + 10] <= 254U && buf[i + 11] == 1U &&
		    buf[i + 12] == 0U && buf[i + 13] == 0U &&
		    buf[i + 14] == 0U && buf[i + 15] == 0U) {
			hits++;
			hit = i;
		}
	}
	if (hits != 1U)
		return false;
	if (hit_off_out)
		*hit_off_out = hit;
	return true;
}

int zx_mdio_c22_diag_read(u8 phy, u8 reg);
int zx_mdio_c22_write_ext(u8 phy, u8 reg, u16 val);
int zx_mdio_c45_read(u8 phy, u8 mmd, u16 reg);
int zx_mdio_c45_write(u8 phy, u8 mmd, u16 reg, u16 val);
int zx_mdio_c45_modify(u8 phy, u8 mmd, u16 reg, u16 mask, u16 set);
void zx_eth_reset_phys(bool for_linux);
void zx_eth_quiesce_for_linux(void);
void zx_eth_poll_link_changes(void);
u32  zx_eth_get_active_mask(void);
bool zx_eth_any_phy_linked_fast(void);
void zx_eth_leds_init(void);
void zx_eth_leds_idle_poll(void);
void zx_eth_dump_hw_diag(void);

struct zx_lan1_diag {
	bool enabled;
	bool probed;
	bool direct_soc;
	bool trunk_up;
	bool link_up;
	bool is_2500basex;
	u8   phy_addr;
	u8   phy_kind;
	u8   ssp_cfg_used;
	u16  zx201_id;
	u32  phy_id;
	u32  speed;
	u8   duplex;
	u32  ssp_probe_4c[3];
	u32  ssp_probe_00;
	u32  ssp_probe_38;
	u32  ssp_probe_e4;
	u32  soc_serdes_cc;
	u32  soc_serdes_pll;
	u32  soc_serdes_cdr;
	u32  zx201_serdes_pll;
	u32  zx201_serdes_cdr;
	u32  zx201_link_stat;
	u32  nppt_pcs_stat;
};

#if defined(CONFIG_ZTE_ZX27913X_LAN1_2G5)
#define ZX_LAN1_2G5_COMPILED true
void zx279201_lan1_early_init(void);
bool zx279201_lan1_probe_topology(void);
bool zx279201_lan1_sync(bool verbose, u32 *speed_out, u8 *duplex_out);
bool zx279201_lan1_uses_tag(void);
void zx279201_format_ssp_diag(char *buf, size_t cap);
void zx279201_lan1_quiesce_for_linux(void);
int  zx279201_lan1_set_enabled(bool en);
void zx279201_lan1_get_diag(struct zx_lan1_diag *out);
u16  zx_xpcs0_diag_read(u8 mmd, u16 reg);
#else
#define ZX_LAN1_2G5_COMPILED false
static inline void zx279201_lan1_early_init(void) { }
static inline bool zx279201_lan1_probe_topology(void) { return false; }
static inline bool zx279201_lan1_sync(bool verbose, u32 *speed_out, u8 *duplex_out)
{
	(void)verbose; (void)speed_out; (void)duplex_out;
	return false;
}
static inline bool zx279201_lan1_uses_tag(void) { return false; }
static inline void zx279201_format_ssp_diag(char *buf, size_t cap)
{
	if (buf && cap)
		buf[0] = '\0';
}
static inline void zx279201_lan1_quiesce_for_linux(void) { }
static inline int zx279201_lan1_set_enabled(bool en) { (void)en; return -19; }
static inline void zx279201_lan1_get_diag(struct zx_lan1_diag *out)
{
	if (out) { out->enabled = false; out->probed = false; out->direct_soc = false; out->trunk_up = false; out->link_up = false; }
}
static inline u16 zx_xpcs0_diag_read(u8 mmd, u16 reg) { (void)mmd; (void)reg; return 0; }
#endif

bool zwrt_psci_is_ready(void);
const char *zwrt_psci_mode_name(void);
void zwrt_psci_probe_report(void);
typedef void (*zwrt_psci_cand_cb_t)(const char *src, ulong addr, u32 len,
				    const char *sha_hex, const char *tag, void *priv);
u32 zwrt_scan_psci_candidates(bool include_mtd1, zwrt_psci_cand_cb_t cb, void *priv);
bool zwrt_inspect_kernel_header(const u8 *hdr, u32 max_part_sz, u32 *total_len_out, const char **kind_out);
const char *zwbm_get_reason(void);
int zwbm_read(struct zwbm_record *out);
int zwbm_write(const struct zwbm_record *rec);
int zwbm_set_reason(const char *reason);
int zwrt_load_flash_kernel_info(u32 *k_off_out, u32 *fit_sz_out,
				 const char **kind_out, bool *in_ubi_out);
int zwrt_boot_ram_image(const u8 *buf, u32 len, bool sync_dtb_parts);
int zwrt_boot_flash_now(void);
#define ZX_ABORT_NONE      0
#define ZX_ABORT_FAILSAFE  1
#define ZX_ABORT_CLI       2

int zwrt_boot_auto(void);
int zx_net_abort_poll_window(u32 window_ms);

#endif /* _ZTE_ZX27913X_H_ */
