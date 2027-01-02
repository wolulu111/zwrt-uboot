// SPDX-License-Identifier: GPL-2.0+
/*
 * ZWRT Universal Self-Contained Single-Binary U-Boot Chainload Installer
 * for ZTE ZX279133 / ZX279132 NAND Boards (SPI-NAND & Denali Parallel NAND).
 *
 * Clean-room GPL-2.0+ implementation. Zero runtime dependencies (static musl ELF):
 *   - Embeds the verified 256 KiB standalone ARM64 uImage at compile time.
 *   - Auto-discovers the boot/uboot MTD partition via /proc/mtd (no hardcoded mtd1).
 *   - Auto-aligns all 4 ZTE boot partition layouts:
 *       * 3m      (3 MiB: Slot A 0x1c0000, Slot B 0x220000, Env 0x280000 128K, Cfg 0x2a0000)
 *       * 3m-4k   (3 MiB 4K/256K: Slot A 0x1c0000, Slot B 0x200000, Env 0x280000 256K, Cfg 0x2c0000)
 *       * 2m-512k (2 MiB: Slot A 0x0e0000, Slot B 0x120000, Cfg 0x160000 128K, Env 0x180000 512K)
 *       * 2m      (2 MiB: Slot A 0x100000, Slot B 0x140000, Env 0x180000 128K, Cfg 0x1a0000)
 *   - Auto-detects stock Stage-2 `go` command availability (`go 81000000 wps` vs
 *     `bootm go wps`) and supports mathematically verified 22-byte Stage-2 `bootzpon`
 *     dispatch hook (`run o;bootzpon` + `o=run ub_a; run ub_b` + `bootdelay=3`) on
 *     Stage-1 `K*1024` partial-verify boards (e.g. ZX279132 G100 / G7615V2).
 *   - Anti-brick fail-closed invariants:
 *       1. Board compatible & SoC family (`133s`/`132s`) mismatch refusal.
 *       2. Full-partition bad-block check (`MEMGETBADBLOCK`).
 *       3. Dynamic Stage-1/Stage-2 boundary verification (`last_used <= slot_a`) +
 *          Stage-1 `K*1024` / `BTL#` & Stage-2 `ADRP+ADD` / `cmd_tbl_t` / `Elf64_Rela` proofs.
 *       4. Foreign-data collision guard in `[slot_a .. env_off)` & G76P/ZWPT pool preservation.
 *       5. Hard write-fence whitelist (Blk 0 & `[0x40000..0x40800)` sig tail strictly immutable).
 *       6. Mandatory verified full backup before erase + signal-shielded power-fail-safe order
 *          (`Slot B -> Slot A -> Env [-> S2 Str -> S2 Ptr]`) + full read-back verification.
 */

#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#ifdef __linux__
#include <mtd/mtd-user.h>
#include <sys/ioctl.h>
#include <sys/reboot.h>
#endif

#include "zwrt_uimg_embedded.h"

#ifndef MTD_WRITEABLE
#define MTD_WRITEABLE 0x400
#endif

#define ERASE_BLK_SIZE     0x020000U /* 128 KiB standard 2K-page NAND eraseblock */
#define ERASE_BLK_SIZE_4K  0x040000U /* 256 KiB 4K-page NAND eraseblock (e.g. G100) */
#define MAX_ERASE_BLK_SIZE ERASE_BLK_SIZE_4K
#define SLOT_SIZE         0x040000U /* 256 KiB dual-slot uImage capacity */
#define UIMG_MAGIC        0x27051956U
#define UIMG_LOAD_ADDR    0x81000000U
#define UIMG_HDR_LEN      64U
#define UIMG_ARCH_ARM64   22U
#define UIMG_TYPE_STAND   1U
#define UIMG_COMP_NONE    0U
#define MAX_PART_SIZE     0x300000U
#define MAX_ENV_ENTRIES   512U

enum inst_action {
	ACT_CHECK = 0,
	ACT_FLASH,
	ACT_ROLLBACK,
	ACT_UNINSTALL,
	ACT_EXPORT_STITCHED,
	ACT_EXPORT_UIMG,
};

struct layout_profile {
	const char *name;
	uint32_t part_size;
	uint32_t slot_a;
	uint32_t guard1;
	uint32_t slot_b;
	uint32_t guard2;
	uint32_t env_scan_min;
	uint32_t cfg_pool_off;
	uint32_t cfg_pool_size;
};

static const struct layout_profile PROF_3M = {
	.name = "3m",
	.part_size = 0x300000U,
	.slot_a = 0x1c0000U,
	.guard1 = 0x200000U,
	.slot_b = 0x220000U,
	.guard2 = 0x260000U,
	.env_scan_min = 0x260000U,
	.cfg_pool_off = 0x2a0000U,
	.cfg_pool_size = 0x060000U,
};

/*
 * G7716V6 (2 KiB-page SPI-NAND): factory Stage-1 @0x0..0xda200 (S2 @0x20010),
 * followed by two identical 384 KiB signed blobs at 0x140000 and 0x1a0000.
 * The classic 3m Slot A (0x1c0000) collides with the second blob, so the only
 * virgin window [0x200000, 0x280000) is used for Slot A/Slot B (256 KiB each).
 * Stock Env stays at 0x280000 (128 KiB), cfg pool at 0x2a0000 (384 KiB).
 */
static const struct layout_profile PROF_3M_G7716V6 = {
	.name = "3m-g7716v6",
	.part_size = 0x300000U,
	.slot_a = 0x200000U,
	.guard1 = 0x240000U,
	.slot_b = 0x240000U,
	.guard2 = 0x280000U,
	.env_scan_min = 0x280000U,
	.cfg_pool_off = 0x2a0000U,
	.cfg_pool_size = 0x060000U,
};

static const struct layout_profile PROF_3M_4K = {
	.name = "3m-4k",
	.part_size = 0x300000U,
	.slot_a = 0x1c0000U,
	.guard1 = 0x200000U,
	.slot_b = 0x200000U,
	.guard2 = 0x240000U,
	.env_scan_min = 0x240000U,
	.cfg_pool_off = 0x2c0000U,
	.cfg_pool_size = 0x040000U,
};

static const struct layout_profile PROF_2M = {
	.name = "2m",
	.part_size = 0x200000U,
	.slot_a = 0x100000U,
	.guard1 = 0x140000U,
	.slot_b = 0x140000U,
	.guard2 = 0x180000U,
	.env_scan_min = 0x160000U,
	.cfg_pool_off = 0x1a0000U,
	.cfg_pool_size = 0x060000U,
};

static const struct layout_profile PROF_2M_512K = {
	.name = "2m-512k",
	.part_size = 0x200000U,
	.slot_a = 0x0e0000U,
	.guard1 = 0x120000U,
	.slot_b = 0x120000U,
	.guard2 = 0x160000U,
	.env_scan_min = 0x160000U,
	.cfg_pool_off = 0x160000U,
	.cfg_pool_size = 0x020000U,
};

/*
 * 2 MiB + 512 KiB Env boards whose factory Stage-2 ends before 0x100000,
 * e.g. CMCC FXM6000 (V6F4.AA1.03: Stage-2 ends at ~0xF2A00, 512 KiB Env
 * @0x180000). Classic 2m Slot A/B (0x100000/0x140000) stay free, while the
 * 512 KiB Env tail leaves no room for a G76P/ZWPT cfg pool.
 */
static const struct layout_profile PROF_2M_512K_EARLY = {
	.name = "2m-512k-early",
	.part_size = 0x200000U,
	.slot_a = 0x100000U,
	.guard1 = 0x140000U,
	.slot_b = 0x140000U,
	.guard2 = 0x180000U,
	.env_scan_min = 0x160000U,
	.cfg_pool_off = 0U,
	.cfg_pool_size = 0U,
};

/*
 * 2 MiB + 512 KiB Env boards whose factory Stage-2 extends past the classic
 * 2m-512k slots, e.g. CMDC HX5-9saLite (Stage-2 ends at 0x126660, while
 * 2m-512k Slot A starts at 0x0e0000 and Slot B at 0x120000). The only free
 * window is the 256 KiB tail slot [0x140000, 0x180000), so both slots alias
 * there and there is no G76P/ZWPT cfg pool (block 11 overlaps the tail image).
 */
static const struct layout_profile PROF_2M_TAIL = {
	.name = "2m-tail",
	.part_size = 0x200000U,
	.slot_a = 0x140000U,
	.guard1 = 0x140000U,
	.slot_b = 0x140000U,
	.guard2 = 0x180000U,
	.env_scan_min = 0x180000U,
	.cfg_pool_off = 0U,
	.cfg_pool_size = 0U,
};

struct env_kv {
	char *key;
	char *val;
};

struct bootzpon_hook {
	bool supported;
	bool already_patched;
	bool s1_verified;
	const char *s1_desc;
	char s1_sha256[65];
	bool s1_btl_unlocked;
	uint32_t s1_btl_off;
	uint32_t s1_k1024_off;
	bool s2_enc_prefix_ok;
	uint32_t str_off;
	uint32_t adrp_off;
	uint32_t cmd_tbl_off;
	uint32_t rela_off;
	uint64_t orig_va;
	uint64_t new_va;
	uint32_t str_blk;
	uint32_t ptr_blk;
	char reject_reason[128];
};

struct boot_audit {
	const struct layout_profile *prof;
	uint32_t img_size;
	char s1_magic[5];
	uint32_t s1_len;
	bool s1_k1024;
	char s2_magic[5];
	uint32_t s2_off;
	uint32_t s2_len;
	uint32_t s2_end;
	uint32_t last_factory_used;
	bool has_bootzpon;
	bool has_go_cmd;
	bool use_bootm_go;
	struct bootzpon_hook bz;
	uint32_t env_off;
	uint32_t env_size;
	uint32_t env_crc;
	bool has_existing_slots;
	bool has_cfg_pool;
	char cfg_pool_magic[5];
	struct env_kv env[MAX_ENV_ENTRIES];
	size_t env_count;
};

struct uimg_meta {
	uint32_t uimg_len;
	uint32_t dsize;
	uint32_t hcrc;
	uint32_t dcrc;
	uint32_t ip_off;
	uint8_t ip[4];
	char name[33];
};

struct mtd_target {
	bool is_sim;
	char dev_path[PATH_MAX];
	char part_name[64];
	uint32_t size;
	uint32_t erasesize;
	uint32_t writesize;
	uint32_t flags;
	bool writable;
	int bad_blocks;
};

struct write_fence {
	uint32_t erasesize;
	uint32_t slot_a;
	uint32_t slot_b;
	uint32_t env_off;
	uint32_t env_size;
	uint32_t cfg_off;
	uint32_t cfg_size;
	bool allow_bz_hook;
	uint32_t bz_str_blk;
	uint32_t bz_ptr_blk;
};

struct cli_opts {
	enum inst_action action;
	const char *mtd_dev;
	const char *sim_file;
	const char *sim_out;
	const char *uimg_path;
	const char *backup_path;
	const char *rollback_path;
	const char *export_path;
	const char *ip_override;
	bool force_board;
	bool force_bootzpon;
	bool no_patch_bootzpon;
	bool force_bootm_go;
	bool force_go_cmd;
	bool do_reboot;
	bool no_backup;
};

/* ---------- Endian, CRC32 (IEEE 802.3), and SHA-256 (FIPS 180-4) ---------- */

static uint32_t rd_be32(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
	       ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void wr_be32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static uint32_t rd_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr_le32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

static uint64_t rd_le64(const uint8_t *p)
{
	return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}

static void wr_le64(uint8_t *p, uint64_t v)
{
	wr_le32(p, (uint32_t)v);
	wr_le32(p + 4, (uint32_t)(v >> 32));
}

static void set_flash_signal_shield(bool enable)
{
	sigset_t ss;
	sigemptyset(&ss);
	sigaddset(&ss, SIGINT);
	sigaddset(&ss, SIGHUP);
	sigaddset(&ss, SIGTERM);
	sigprocmask(enable ? SIG_BLOCK : SIG_UNBLOCK, &ss, NULL);
}

static uint32_t g_crc32_tab[256];
static bool g_crc32_ready = false;

static void crc32_init_tab(void)
{
	if (g_crc32_ready)
		return;
	for (uint32_t i = 0; i < 256; i++) {
		uint32_t c = i;
		for (int j = 0; j < 8; j++)
			c = (c & 1U) ? (0xedb88320U ^ (c >> 1)) : (c >> 1);
		g_crc32_tab[i] = c;
	}
	g_crc32_ready = true;
}

static uint32_t calc_crc32(const uint8_t *buf, size_t len)
{
	crc32_init_tab();
	uint32_t c = 0xffffffffU;
	for (size_t i = 0; i < len; i++)
		c = g_crc32_tab[(c ^ buf[i]) & 0xffU] ^ (c >> 8);
	return c ^ 0xffffffffU;
}

struct sha256_ctx {
	uint32_t s[8];
	uint64_t bitlen;
	uint8_t buf[64];
	size_t buflen;
};

static const uint32_t SHA256_K[64] = {
	0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
	0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
	0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
	0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
	0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
	0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
	0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
	0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
	0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
	0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
	0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
	0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
	0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
	0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
	0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
	0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

static uint32_t ror32(uint32_t v, unsigned int n)
{
	return (v >> n) | (v << (32U - n));
}

static void sha256_transform(struct sha256_ctx *c, const uint8_t b[64])
{
	uint32_t w[64];
	for (int i = 0; i < 16; i++)
		w[i] = rd_be32(b + i * 4);
	for (int i = 16; i < 64; i++) {
		uint32_t s0 = ror32(w[i - 15], 7) ^ ror32(w[i - 15], 18) ^ (w[i - 15] >> 3);
		uint32_t s1 = ror32(w[i - 2], 17) ^ ror32(w[i - 2], 19) ^ (w[i - 2] >> 10);
		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	uint32_t a = c->s[0], bb = c->s[1], cc = c->s[2], d = c->s[3];
	uint32_t e = c->s[4], f = c->s[5], g = c->s[6], h = c->s[7];
	for (int i = 0; i < 64; i++) {
		uint32_t S1 = ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t t1 = h + S1 + ch + SHA256_K[i] + w[i];
		uint32_t S0 = ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22);
		uint32_t maj = (a & bb) ^ (a & cc) ^ (bb & cc);
		uint32_t t2 = S0 + maj;
		h = g; g = f; f = e; e = d + t1;
		d = cc; cc = bb; bb = a; a = t1 + t2;
	}
	c->s[0] += a; c->s[1] += bb; c->s[2] += cc; c->s[3] += d;
	c->s[4] += e; c->s[5] += f; c->s[6] += g; c->s[7] += h;
}

static void sha256_hex(const uint8_t *data, size_t len, char out[65])
{
	struct sha256_ctx c;
	static const uint32_t iv[8] = {
		0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
		0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
	};
	memcpy(c.s, iv, sizeof(iv));
	c.bitlen = (uint64_t)len * 8ULL;
	c.buflen = 0;

	while (len >= 64) {
		sha256_transform(&c, data);
		data += 64;
		len -= 64;
	}
	memcpy(c.buf, data, len);
	c.buflen = len;
	c.buf[c.buflen++] = 0x80;
	if (c.buflen > 56) {
		memset(c.buf + c.buflen, 0, 64 - c.buflen);
		sha256_transform(&c, c.buf);
		c.buflen = 0;
	}
	memset(c.buf + c.buflen, 0, 56 - c.buflen);
	for (int i = 0; i < 8; i++)
		c.buf[56 + i] = (uint8_t)(c.bitlen >> (56 - i * 8));
	sha256_transform(&c, c.buf);

	for (int i = 0; i < 8; i++)
		snprintf(out + i * 8, 9, "%08x", c.s[i]);
	out[64] = '\0';
}

/* ---------- Buffer & File I/O Helpers ---------- */

static bool is_all_ff(const uint8_t *buf, size_t len)
{
	for (size_t i = 0; i < len; i++) {
		if (buf[i] != 0xffU)
			return false;
	}
	return true;
}

static bool is_valid_slot_uimg(const uint8_t *sc)
{
	uint32_t mg = rd_be32(sc + 0);
	uint32_t dsz = rd_be32(sc + 12);
	uint32_t ld = rd_be32(sc + 16);
	uint32_t ep = rd_be32(sc + 20);
	uint8_t hdr[UIMG_HDR_LEN];

	if (!(mg == UIMG_MAGIC && ld == UIMG_LOAD_ADDR &&
	      ep == UIMG_LOAD_ADDR &&
	      dsz > 0U && dsz <= (SLOT_SIZE - UIMG_HDR_LEN)))
		return false;
	/* Match U-Boot zx_page_is_valid_uimg(): header CRC32 must verify. */
	memcpy(hdr, sc, sizeof(hdr));
	memset(hdr + 4, 0, 4);
	return calc_crc32(hdr, sizeof(hdr)) == rd_be32(sc + 4);
}

static const char *find_env_val(const struct boot_audit *a, const char *key);

/*
 * True when a 2 MiB + 512 KiB Env boot partition keeps classic 2m slot
 * positions 0x100000/0x140000 (early layout): factory Stage-2 occupies
 * 0x0e0000 and 0x0f0000 (not blank and not a deployed 2m-512k Slot A
 * uImage) while both 256 KiB windows [0x100000,0x140000) and
 * [0x140000,0x180000) are blank/valid uImages, OR one slot is already a
 * deployed 2m-512k-early uImage (Slot A valid uImage, or verified 512K Env
 * ub_ra targets 0x100000 with valid Slot B) so a corrupted sibling fails
 * closed under 2m-512k-early rather than misclassifying as 2m-tail.
 * Mirrors U-Boot zx_ensure_2m_env_probed() and stitch_zte_mtd1.py.
 */
static bool is_early_512k_layout(const uint8_t *img, uint32_t img_size,
				 const struct boot_audit *a)
{
	bool s10_uimg, s14_uimg, s10_ok, s14_ok, env_early;
	const char *ub_ra;

	if (img_size < 0x200000U)
		return false;
	if (is_all_ff(img + 0x0e0000U, 0x800U) ||
	    is_valid_slot_uimg(img + 0x0e0000U))
		return false;
	if (is_all_ff(img + 0x0f0000U, 0x800U) ||
	    is_valid_slot_uimg(img + 0x0f0000U))
		return false;
	s10_uimg = is_valid_slot_uimg(img + 0x100000U);
	s14_uimg = is_valid_slot_uimg(img + 0x140000U);
	s10_ok = is_all_ff(img + 0x100000U, SLOT_SIZE) || s10_uimg;
	s14_ok = is_all_ff(img + 0x140000U, SLOT_SIZE) || s14_uimg;
	ub_ra = find_env_val(a, "ub_ra");
	env_early = (ub_ra && strstr(ub_ra, " 100000 ") != NULL);
	return (s10_ok && s14_ok) || s10_uimg || (env_early && s14_uimg);
}

/*
 * True when a 2 MiB + 512 KiB Env boot partition cannot use 2m-512k because
 * its factory Stage-2 body extends past the classic Slot A/B region
 * (0x0e0000..0x120000), as on HX5-9saLite where Stage-2 ends at 0x126660.
 * Requirements: no classic slot A/B uImage is present, the extended Stage-2
 * body is dense non-FF data staying below 0x140000, and the 256 KiB tail
 * window [0x140000, 0x180000) is either blank or already holds a valid
 * standalone ZWRT uImage. Short foreign blobs or 2m-512k slots with small
 * payloads therefore stay on the classic profile and fail closed as before.
 */
static bool is_tail_slot_layout(const uint8_t *img, uint32_t img_size,
				const struct boot_audit *a)
{
	const struct layout_profile *p = &PROF_2M_512K;
	uint32_t end;

	if (a->prof != p || a->env_off != 0x180000U || a->env_size != 0x80000U)
		return false;
	{
		const char *ub_ra = find_env_val(a, "ub_ra");
		if (ub_ra && strstr(ub_ra, " 100000 ") != NULL)
			return false;
	}
	if (PROF_2M_TAIL.slot_a + SLOT_SIZE > img_size)
		return false;
	if (a->s2_end > PROF_2M_TAIL.slot_a)
		return false;
	/* Classic 2m-512k slots already populated: keep that layout even when the
	 * payload is small enough to leave [0x140000..0x180000) all-FF. */
	if (is_valid_slot_uimg(img + p->slot_a) || is_valid_slot_uimg(img + p->slot_b))
		return false;
	end = a->s2_off;
	for (uint32_t pos = PROF_2M_TAIL.slot_a; pos > a->s2_off; pos--) {
		if (img[pos - 1U] != 0xffU) {
			end = pos;
			break;
		}
	}
	/* Extended factory Stage-2 must span past the whole classic Slot A
	 * (0x0e0000..0x120000) and be dense body data, not a short foreign blob. */
	if (end <= p->slot_b || end > PROF_2M_TAIL.slot_a)
		return false;
	{
		uint32_t ext_len = end - p->slot_a;
		uint32_t used = 0;

		for (uint32_t i = p->slot_a; i < end; i++) {
			if (img[i] != 0xffU)
				used++;
		}
		if ((uint64_t)used * 100U < (uint64_t)ext_len * 80U)
			return false;
	}
	if (!is_all_ff(img + PROF_2M_TAIL.slot_a, SLOT_SIZE) &&
	    !is_valid_slot_uimg(img + PROF_2M_TAIL.slot_a))
		return false;
	return true;
}

static bool mem_contains(const uint8_t *hay, size_t hlen,
			 const void *needle, size_t nlen)
{
	if (nlen == 0 || hlen < nlen)
		return false;
	const uint8_t *nd = (const uint8_t *)needle;
	for (size_t i = 0; i <= hlen - nlen; i++) {
		if (hay[i] == nd[0] && memcmp(hay + i, nd, nlen) == 0)
			return true;
	}
	return false;
}

static int read_full_fd(int fd, uint8_t *buf, size_t len)
{
	size_t done = 0;
	while (done < len) {
		ssize_t r = read(fd, buf + done, len - done);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			return -errno;
		}
		if (r == 0)
			return -EIO;
		done += (size_t)r;
	}
	return 0;
}

static int write_full_fd(int fd, const uint8_t *buf, size_t len)
{
	size_t done = 0;
	while (done < len) {
		ssize_t w = write(fd, buf + done, len - done);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			return -errno;
		}
		if (w == 0)
			return -EIO;
		done += (size_t)w;
	}
	return 0;
}

static int load_file(const char *path, uint8_t **out_buf, size_t *out_len, size_t max_len)
{
	struct stat st;
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return -errno;
	if (fstat(fd, &st) != 0) {
		int e = -errno;
		close(fd);
		return e;
	}
	if (st.st_size <= 0 || (uint64_t)st.st_size > max_len) {
		close(fd);
		return -EINVAL;
	}
	uint8_t *buf = malloc((size_t)st.st_size);
	if (!buf) {
		close(fd);
		return -ENOMEM;
	}
	int ret = read_full_fd(fd, buf, (size_t)st.st_size);
	close(fd);
	if (ret != 0) {
		free(buf);
		return ret;
	}
	*out_buf = buf;
	*out_len = (size_t)st.st_size;
	return 0;
}

static int write_and_verify_file(const char *path, const uint8_t *buf, size_t len)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return -errno;
	int ret = write_full_fd(fd, buf, len);
	if (ret == 0 && fsync(fd) != 0)
		ret = -errno;
	close(fd);
	if (ret != 0)
		return ret;

	uint8_t *rb = NULL;
	size_t rblen = 0;
	ret = load_file(path, &rb, &rblen, len + 1);
	if (ret != 0)
		return ret;
	bool ok = (rblen == len && memcmp(rb, buf, len) == 0);
	free(rb);
	return ok ? 0 : -EIO;
}

static void free_audit_env(struct boot_audit *a)
{
	for (size_t i = 0; i < a->env_count; i++) {
		free(a->env[i].key);
		free(a->env[i].val);
	}
	a->env_count = 0;
}

/* ---------- uImage Validation & LAN IP Patching ---------- */

static int find_unique_zwrt_ip(const uint8_t *buf, uint32_t start, uint32_t end,
			       uint32_t *out_off)
{
	uint32_t hit = 0;
	int count = 0;
	if (end < start + 16U)
		return -ENOENT;
	for (uint32_t off = start; off <= end - 16U; off++) {
		bool mag = (memcmp(buf + off, "ZWRTIP0\0", 8) == 0) ||
			   (memcmp(buf + off, "G7615IP\0", 8) == 0);
		if (!mag)
			continue;
		if (buf[off + 8] == 192U && buf[off + 9] == 168U &&
		    buf[off + 10] <= 254U && buf[off + 11] == 1U &&
		    buf[off + 12] == 0U && buf[off + 13] == 0U &&
		    buf[off + 14] == 0U && buf[off + 15] == 0U) {
			hit = off;
			count++;
		}
	}
	if (count != 1)
		return -EINVAL;
	*out_off = hit;
	return 0;
}

static int parse_lan_ip(const char *s, uint8_t out[4])
{
	unsigned int a, b, c, d;
	char extra = 0;
	if (sscanf(s, "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) != 4)
		return -EINVAL;
	if (a != 192U || b != 168U || c > 254U || d != 1U)
		return -EINVAL;
	out[0] = (uint8_t)a;
	out[1] = (uint8_t)b;
	out[2] = (uint8_t)c;
	out[3] = (uint8_t)d;
	return 0;
}

static int prepare_slot_uimage(const uint8_t *raw_uimg, size_t raw_len,
			       const char *ip_override,
			       uint8_t slot_out[SLOT_SIZE],
			       struct uimg_meta *meta)
{
	if (raw_len < UIMG_HDR_LEN) {
		fprintf(stderr, "ERROR: uImage too short (%zu B)\n", raw_len);
		return -EINVAL;
	}
	uint32_t magic = rd_be32(raw_uimg + 0);
	uint32_t hcrc  = rd_be32(raw_uimg + 4);
	uint32_t dsize = rd_be32(raw_uimg + 12);
	uint32_t load  = rd_be32(raw_uimg + 16);
	uint32_t ep    = rd_be32(raw_uimg + 20);
	uint32_t dcrc  = rd_be32(raw_uimg + 24);
	uint8_t arch   = raw_uimg[29];
	uint8_t type   = raw_uimg[30];
	uint8_t comp   = raw_uimg[31];

	if (magic != UIMG_MAGIC || load != UIMG_LOAD_ADDR || ep != UIMG_LOAD_ADDR ||
	    arch != UIMG_ARCH_ARM64 || type != UIMG_TYPE_STAND || comp != UIMG_COMP_NONE) {
		fprintf(stderr, "ERROR: Invalid ARM64 standalone uImage header "
				"(magic=0x%08x load=0x%08x ep=0x%08x arch=%u type=%u comp=%u)\n",
			magic, load, ep, arch, type, comp);
		return -EINVAL;
	}
	uint32_t uimg_len = UIMG_HDR_LEN + dsize;
	if (uimg_len > raw_len || uimg_len > SLOT_SIZE) {
		fprintf(stderr, "ERROR: uImage len %u exceeds slot %u B (or file %zu B)\n",
			uimg_len, SLOT_SIZE, raw_len);
		return -EINVAL;
	}

	uint8_t hdr0[UIMG_HDR_LEN];
	memcpy(hdr0, raw_uimg, UIMG_HDR_LEN);
	memset(hdr0 + 4, 0, 4);
	if (calc_crc32(hdr0, UIMG_HDR_LEN) != hcrc) {
		fprintf(stderr, "ERROR: uImage header CRC32 mismatch\n");
		return -EINVAL;
	}
	if (calc_crc32(raw_uimg + UIMG_HDR_LEN, dsize) != dcrc) {
		fprintf(stderr, "ERROR: uImage payload CRC32 mismatch\n");
		return -EINVAL;
	}

	uint32_t first_insn = rd_le32(raw_uimg + UIMG_HDR_LEN);
	if ((first_insn >> 26) != 0x05U) {
		fprintf(stderr, "ERROR: uImage entry instruction 0x%08x is not ARM64 B\n",
			first_insn);
		return -EINVAL;
	}

	memset(slot_out, 0xff, SLOT_SIZE);
	memcpy(slot_out, raw_uimg, uimg_len);

	uint32_t ip_off = 0;
	if (find_unique_zwrt_ip(slot_out, UIMG_HDR_LEN, uimg_len, &ip_off) != 0) {
		fprintf(stderr, "ERROR: Expected exactly 1 ZWRTIP0/G7615IP record in uImage\n");
		return -EINVAL;
	}

	if (ip_override) {
		uint8_t new_ip[4];
		if (parse_lan_ip(ip_override, new_ip) != 0) {
			fprintf(stderr, "ERROR: Invalid --ip '%s' (must be 192.168.<0..254>.1)\n",
				ip_override);
			return -EINVAL;
		}
		slot_out[ip_off + 10] = new_ip[2];
		dcrc = calc_crc32(slot_out + UIMG_HDR_LEN, dsize);
		wr_be32(slot_out + 24, dcrc);
		wr_be32(slot_out + 4, 0);
		hcrc = calc_crc32(slot_out, UIMG_HDR_LEN);
		wr_be32(slot_out + 4, hcrc);
	}

	/* Re-verify final slot image */
	memcpy(hdr0, slot_out, UIMG_HDR_LEN);
	memset(hdr0 + 4, 0, 4);
	if (calc_crc32(hdr0, UIMG_HDR_LEN) != rd_be32(slot_out + 4) ||
	    calc_crc32(slot_out + UIMG_HDR_LEN, dsize) != rd_be32(slot_out + 24) ||
	    !is_all_ff(slot_out + uimg_len, SLOT_SIZE - uimg_len)) {
		fprintf(stderr, "ERROR: Internal slot verification failed\n");
		return -EIO;
	}

	meta->uimg_len = uimg_len;
	meta->dsize = dsize;
	meta->hcrc = rd_be32(slot_out + 4);
	meta->dcrc = rd_be32(slot_out + 24);
	meta->ip_off = ip_off;
	memcpy(meta->ip, slot_out + ip_off + 8, 4);
	memcpy(meta->name, slot_out + 32, 32);
	meta->name[32] = '\0';
	return 0;
}

/* ---------- Factory Boot Partition Audit & Env Builder ---------- */

static const uint8_t S1_K1024_INSNS[24] = {
	0x61, 0xea, 0x45, 0x79, 0x61, 0x00, 0x00, 0x34,
	0x21, 0x54, 0x16, 0x53, 0x02, 0x00, 0x00, 0x14,
	0x61, 0xb2, 0x40, 0xb9, 0xe0, 0x03, 0x16, 0xaa,
};

struct known_s1_entry {
	const char *sha256;
	const char *desc;
};

static const struct known_s1_entry G_VERIFIED_S1[] = {
	{
		"dffb69461c41cc7b4ef498695cd189c76fd327f6c0869ba61efe2751a784a051",
		"ZX279132 G100 / CT V2.0.0P1N50 [real-HW verified]"
	},
	{
		"86666630bf292303f0f5907c6fcfe393290bbd7249d50cd19ddebdb12ddd972b",
		"ZX279132 CU V2.0.5P1N11 [real-HW verified]"
	},
	{
		"632615d84b7cbfaeba5ff63dcc64144a6364b0dac33ef1d71deb6fa2a609aaba",
		"ZX279132 CMDC V2.0.0P1N5-2025 [real-HW verified]"
	},
	{
		"e07a9da9fd8d4d0c194ae74f5822d093b0441f88aece9aa04442f45f17af0f8c",
		"ZX279132 CMDC V2.0.0P1N5-2024 [real-HW verified]"
	},
};

/* Encrypted Stage-2 header prefix [0x20080..0x200b0) shared by K=0x80 (128 KiB) builds */
static const uint8_t G_S2_ENC_PREFIX[48] = {
	0x96, 0x77, 0x33, 0xb8, 0x3f, 0xb3, 0x02, 0x20,
	0xbb, 0xb2, 0xa7, 0x8a, 0xd0, 0x47, 0x9e, 0xb8,
	0x6c, 0x1a, 0x80, 0x2c, 0x51, 0x0e, 0x1f, 0x71,
	0xd2, 0x6a, 0x81, 0x71, 0xff, 0x4b, 0x4c, 0xd6,
	0x2f, 0x7c, 0xcd, 0x5f, 0x01, 0xc8, 0x4c, 0xb0,
	0x96, 0xe6, 0x7d, 0x90, 0x30, 0x2c, 0x20, 0x1c,
};

static const uint8_t BZ_PAT_STOCK[25] = {
	'b','o','o','t','z','p','o','n', 0,0,0,0,0,0,0,0,
	'B','o','o','t',' ','z','t','e',' '
};

static const uint8_t BZ_PAT_PATCHED[25] = {
	'r','u','n',' ','o',';','b','o','o','t','z','p','o','n', 0, 0,
	'b','o','o','t','z','p','o','n', 0
};

#define BZ_S2_CODE_OFF 0x20800U
#define BZ_S2_BASE_VA  0x88000000ULL
#define BZ_SIG_TAIL_END 0x40800U

static int count_adrp_add_refs(const uint8_t *img, uint64_t target_va, uint32_t *first_off)
{
	int count = 0;
	for (uint32_t off = BZ_S2_CODE_OFF; off + 8U <= 0x60000U; off += 4) {
		uint32_t insn1 = rd_le32(img + off);
		if ((insn1 & 0x9f000000U) != 0x90000000U)
			continue;
		uint32_t rd = insn1 & 0x1fU;
		uint32_t immlo = (insn1 >> 29) & 0x3U;
		uint32_t immhi = (insn1 >> 5) & 0x7ffffU;
		int64_t imm = (int64_t)((immhi << 2) | immlo);
		if (imm & (1LL << 20))
			imm -= (1LL << 21);
		uint64_t pc = BZ_S2_BASE_VA + (uint64_t)(off - BZ_S2_CODE_OFF);
		uint64_t page = (pc & ~0xfffULL) + (uint64_t)(imm << 12);
		if (page != (target_va & ~0xfffULL))
			continue;
		for (uint32_t k = 1; k <= 8 && off + 4U * k < 0x60000U; k++) {
			uint32_t insn2 = rd_le32(img + off + 4U * k);
			if ((insn2 & 0xffc00000U) == 0x91000000U) {
				uint32_t rn = (insn2 >> 5) & 0x1fU;
				uint32_t imm12 = (insn2 >> 10) & 0xfffU;
				if (rn == rd && page + imm12 == target_va) {
					if (count == 0 && first_off)
						*first_off = off;
					count++;
					break;
				}
			}
		}
	}
	return count;
}

static void audit_bootzpon_hook(const uint8_t *img, uint32_t img_size, struct boot_audit *a)
{
	struct bootzpon_hook *bz = &a->bz;
	memset(bz, 0, sizeof(*bz));

	if (img_size < 0x0a0000U || a->prof->part_size != 0x300000U ||
	    a->s2_off != 0x20000U || strcmp(a->s1_magic, "132s") != 0 ||
	    strcmp(a->s2_magic, "132s") != 0) {
		snprintf(bz->reject_reason, sizeof(bz->reject_reason),
			 "not a 3 MiB ZX279132 132s Stage-1/Stage-2 layout");
		return;
	}

	/* 1. Stage-1 SHA-256 whitelist + K*1024 partial-verify proof */
	sha256_hex(img, 0x20000U, bz->s1_sha256);
	for (size_t i = 0; i < sizeof(G_VERIFIED_S1) / sizeof(G_VERIFIED_S1[0]); i++) {
		if (strcmp(bz->s1_sha256, G_VERIFIED_S1[i].sha256) == 0) {
			bz->s1_verified = true;
			bz->s1_desc = G_VERIFIED_S1[i].desc;
			break;
		}
	}
	if ((rd_le32(img + 0x800U) & 0xfc000000U) != 0x14000000U ||
	    (rd_le32(img + BZ_S2_CODE_OFF) & 0xfc000000U) != 0x14000000U) {
		snprintf(bz->reject_reason, sizeof(bz->reject_reason),
			 "Stage-1/Stage-2 ARM64 branch entry instruction mismatch");
		return;
	}
	for (uint32_t off = 0x800U; off + sizeof(S1_K1024_INSNS) <= 0x1f800U; off += 4) {
		if (memcmp(img + off, S1_K1024_INSNS, sizeof(S1_K1024_INSNS)) == 0) {
			bz->s1_k1024_off = off;
			break;
		}
	}
	if (!bz->s1_k1024_off ||
	    !mem_contains(img + 0x800U, 0x1f000U, "secure uboot", 12) ||
	    !mem_contains(img + 0x800U, 0x1f000U, "backup header!!", 15)) {
		snprintf(bz->reject_reason, sizeof(bz->reject_reason),
			 "Stage-1 lacks verified K*1024 partial-verify logic");
		return;
	}
	bz->s2_enc_prefix_ok = (memcmp(img + 0x20080U, G_S2_ENC_PREFIX,
				       sizeof(G_S2_ENC_PREFIX)) == 0);

	/* 2. Check Stage-1 BTL# TTL rescue lockFlag=0 (informational) */
	uint32_t btl_str = 0;
	for (uint32_t off = 0x800U; off + 6U <= 0x20000U; off++) {
		if (memcmp(img + off, "BTL# ", 5) == 0) {
			btl_str = off;
			break;
		}
	}
	if (btl_str) {
		uint64_t btl_va = 0x00200000ULL + (uint64_t)btl_str;
		for (uint32_t off = 0x804U; off + 12U <= 0x1f800U && !bz->s1_btl_unlocked; off += 4) {
			uint32_t i1 = rd_le32(img + off);
			if ((i1 & 0x9f00001fU) != 0x90000000U)
				continue;
			int64_t imm = (int64_t)((((i1 >> 5) & 0x7ffffU) << 2) | ((i1 >> 29) & 0x3U));
			if (imm & (1LL << 20))
				imm -= (1LL << 21);
			uint64_t pc = 0x00200000ULL + (uint64_t)off;
			uint64_t page = (pc & ~0xfffULL) + (uint64_t)(imm << 12);
			if (page != (btl_va & ~0xfffULL))
				continue;
			for (uint32_t k = 1; k <= 3 && off + 4U * k < 0x1f800U; k++) {
				uint32_t i2 = rd_le32(img + off + 4U * k);
				if ((i2 & 0xffc003ffU) == 0x91000000U &&
				    page + ((i2 >> 10) & 0xfffU) == btl_va) {
					if ((rd_le32(img + off - 4U) & 0xffc003ffU) == 0x3900001fU) {
						bz->s1_btl_unlocked = true;
						bz->s1_btl_off = off - 4U;
					}
					break;
				}
			}
		}
	}

	/* 3. Locate unique bootzpon dispatch site in [0x60000..0x7ff00) */
	int stock_hits = 0, patched_hits = 0;
	uint32_t found_off = 0;
	for (uint32_t off = 0x60000U; off + 32U <= 0x80000U; off++) {
		if (memcmp(img + off, BZ_PAT_STOCK, 24) == 0) {
			found_off = off;
			stock_hits++;
		} else if (memcmp(img + off, BZ_PAT_PATCHED, 25) == 0) {
			found_off = off;
			patched_hits++;
		}
	}
	if ((stock_hits + patched_hits) != 1) {
		snprintf(bz->reject_reason, sizeof(bz->reject_reason),
			 "expected 1 bootzpon site in [0x60000..0x80000), got stock=%d patched=%d",
			 stock_hits, patched_hits);
		return;
	}
	bz->already_patched = (patched_hits == 1);
	bz->str_off = found_off;
	bz->orig_va = BZ_S2_BASE_VA + (uint64_t)(found_off - BZ_S2_CODE_OFF);
	bz->new_va  = bz->orig_va + 16ULL;

	/* 4. Prove ADRP+ADD in [0x20800..0x60000): exactly 1 ref to orig_va, 0 to new_va */
	int r0 = count_adrp_add_refs(img, bz->orig_va, &bz->adrp_off);
	int r16 = count_adrp_add_refs(img, bz->new_va, NULL);
	if (r0 != 1 || r16 != 0) {
		snprintf(bz->reject_reason, sizeof(bz->reject_reason),
			 "ADRP+ADD invariant failed (orig=%d new=%d)", r0, r16);
		return;
	}

	/* 5. Prove u64 pointer refs in Stage-2 [0x20800..0xa0000) */
	uint64_t expect_va = bz->already_patched ? bz->new_va : bz->orig_va;
	uint32_t hits[8];
	int nhits = 0, orig_left = 0;
	for (uint32_t off = BZ_S2_CODE_OFF; off + 8U <= 0xa0000U; off += 8) {
		uint64_t v = rd_le64(img + off);
		if (v == expect_va) {
			if (nhits < 8)
				hits[nhits] = off;
			nhits++;
		}
		if (bz->already_patched && v == bz->orig_va)
			orig_left++;
	}
	uint32_t cmd_off = 0, rela_off = 0;
	if (!bz->already_patched) {
		if (nhits != 2 || hits[0] < 0x80000U || hits[1] < 0x80000U || hits[1] < 16U) {
			snprintf(bz->reject_reason, sizeof(bz->reject_reason),
				 "stock u64 VA ref invariant failed (nhits=%d)", nhits);
			return;
		}
		cmd_off = hits[0];
		rela_off = hits[1];
	} else {
		if (orig_left != 0 || nhits != 4 || hits[0] < 0x80000U ||
		    hits[1] != hits[0] + 24U || hits[2] < 0x80000U || hits[2] < 16U) {
			snprintf(bz->reject_reason, sizeof(bz->reject_reason),
				 "patched u64 VA ref invariant failed (nhits=%d orig_left=%d)",
				 nhits, orig_left);
			return;
		}
		cmd_off = hits[0];
		rela_off = hits[2];
		uint64_t usage_va = BZ_S2_BASE_VA + (uint64_t)(hits[1] - BZ_S2_CODE_OFF);
		if (rd_le64(img + hits[3] - 16) != usage_va ||
		    rd_le64(img + hits[3] - 8) != 0x403ULL) {
			snprintf(bz->reject_reason, sizeof(bz->reject_reason),
				 "patched usage Elf64_Rela invariant failed");
			return;
		}
	}
	uint64_t cmd_va = BZ_S2_BASE_VA + (uint64_t)(cmd_off - BZ_S2_CODE_OFF);
	if (rd_le64(img + cmd_off + 8) != 2ULL ||
	    rd_le64(img + rela_off - 16) != cmd_va ||
	    rd_le64(img + rela_off - 8) != 0x403ULL ||
	    rd_le64(img + rela_off) != expect_va) {
		snprintf(bz->reject_reason, sizeof(bz->reject_reason),
			 "cmd_tbl_t / Elf64_Rela proof failed @0x%06x/0x%06x",
			 cmd_off, rela_off);
		return;
	}
	bz->cmd_tbl_off = cmd_off;
	bz->rela_off = rela_off;

	/* 6. Verify required Stage-2 commands exist */
	static const char *const req_cmds[] = {
		"nand", "bootm", "dcache", "icache", "go", "run"
	};
	for (size_t i = 0; i < sizeof(req_cmds) / sizeof(req_cmds[0]); i++) {
		size_t slen = strlen(req_cmds[i]) + 1;
		if (!mem_contains(img + BZ_S2_CODE_OFF, 0xa0000U - BZ_S2_CODE_OFF,
				  req_cmds[i], slen)) {
			snprintf(bz->reject_reason, sizeof(bz->reject_reason),
				 "required Stage-2 command '%s' missing", req_cmds[i]);
			return;
		}
	}

	/* 7. Geometry-aware block alignment & Stage-1 immutable zone guard */
	uint32_t eb = (a->prof == &PROF_3M_4K) ? ERASE_BLK_SIZE_4K : ERASE_BLK_SIZE;
	bz->str_blk = bz->str_off & ~(eb - 1U);
	bz->ptr_blk = bz->cmd_tbl_off & ~(eb - 1U);
	if (bz->str_blk < eb || bz->str_off < BZ_SIG_TAIL_END ||
	    bz->str_off + 25U > bz->str_blk + eb ||
	    bz->ptr_blk < 0x80000U || bz->ptr_blk == bz->str_blk ||
	    bz->rela_off + 8U > bz->ptr_blk + eb ||
	    bz->ptr_blk + eb > a->prof->slot_a) {
		snprintf(bz->reject_reason, sizeof(bz->reject_reason),
			 "hook block bounds violated (str_blk=0x%x ptr_blk=0x%x eb=0x%x)",
			 bz->str_blk, bz->ptr_blk, eb);
		return;
	}

	bz->supported = true;
}

static void apply_bootzpon_hook(uint8_t *want_img, const struct bootzpon_hook *bz)
{
	memcpy(want_img + bz->str_off, BZ_PAT_PATCHED, sizeof(BZ_PAT_PATCHED));
	wr_le64(want_img + bz->cmd_tbl_off, bz->new_va);
	wr_le64(want_img + bz->rela_off, bz->new_va);
}

static void revert_bootzpon_hook(uint8_t *want_img, const struct bootzpon_hook *bz)
{
	memcpy(want_img + bz->str_off, BZ_PAT_STOCK, sizeof(BZ_PAT_STOCK));
	wr_le64(want_img + bz->cmd_tbl_off, bz->orig_va);
	wr_le64(want_img + bz->rela_off, bz->orig_va);
}

static bool diff_only_in_bz_hook(const uint8_t *a, const uint8_t *b, uint32_t limit,
				 const struct bootzpon_hook *bz)
{
	for (uint32_t i = 0; i < limit; i++) {
		if (a[i] == b[i])
			continue;
		bool ok = (i >= bz->str_off && i < bz->str_off + sizeof(BZ_PAT_PATCHED)) ||
			  (i >= bz->cmd_tbl_off && i < bz->cmd_tbl_off + 8U) ||
			  (i >= bz->rela_off && i < bz->rela_off + 8U);
		if (!ok)
			return false;
	}
	return true;
}

static bool parse_env_blob(const uint8_t *blob, uint32_t env_sz,
			   struct boot_audit *a)
{
	uint32_t scrc = rd_le32(blob);
	uint32_t ccrc = calc_crc32(blob + 4, env_sz - 4);
	if (scrc != ccrc)
		return false;

	/* Quick check for '=' within initial 256 bytes */
	bool has_eq = false;
	for (uint32_t i = 4; i < 260 && i < env_sz; i++) {
		if (blob[i] == '=') {
			has_eq = true;
			break;
		}
		if (blob[i] == 0 && i + 1 < env_sz && blob[i + 1] == 0)
			break;
	}
	if (!has_eq)
		return false;

	free_audit_env(a);
	bool has_anchor_key = false;
	uint32_t pos = 4;
	while (pos < env_sz) {
		if (blob[pos] == 0 || blob[pos] == 0xffU)
			break;
		uint32_t end = pos;
		while (end < env_sz && blob[end] != 0)
			end++;
		if (end >= env_sz)
			break;
		const char *entry = (const char *)(blob + pos);
		const char *eq = strchr(entry, '=');
		if (eq && eq > entry) {
			if (a->env_count >= MAX_ENV_ENTRIES) {
				free_audit_env(a);
				return false;
			}
			size_t klen = (size_t)(eq - entry);
			size_t vlen = (size_t)((const char *)(blob + end) - (eq + 1));
			char *k = malloc(klen + 1);
			char *v = malloc(vlen + 1);
			if (!k || !v) {
				free(k);
				free(v);
				free_audit_env(a);
				return false;
			}
			memcpy(k, entry, klen);
			k[klen] = '\0';
			memcpy(v, eq + 1, vlen);
			v[vlen] = '\0';
			a->env[a->env_count].key = k;
			a->env[a->env_count].val = v;
			a->env_count++;
			if (strcmp(k, "bootcmd") == 0 ||
			    strcmp(k, "baudrate") == 0 ||
			    strcmp(k, "bootdelay") == 0)
				has_anchor_key = true;
		}
		pos = end + 1;
	}
	if (!has_anchor_key) {
		free_audit_env(a);
		return false;
	}
	a->env_crc = scrc;
	return true;
}

static int audit_boot_image(const uint8_t *img, uint32_t img_size,
			    const struct cli_opts *opt,
			    struct boot_audit *a)
{
	memset(a, 0, sizeof(*a));
	a->img_size = img_size;

	if (img_size == 0x300000U) {
		a->prof = &PROF_3M;
		if (strcmp(ZWRT_INST_BOARD, "g7716v6") == 0 ||
		    strcmp(ZWRT_INST_BOARD, "g7716v6_probe") == 0)
			a->prof = &PROF_3M_G7716V6;
	} else if (img_size == 0x200000U) {
		a->prof = &PROF_2M;
	} else {
		fprintf(stderr, "FAIL-CLOSED: Unsupported boot partition size 0x%x "
				"(expected 2 MiB or 3 MiB)\n", img_size);
		return -EINVAL;
	}

	/* 1. Auto-detect CRC32-verified Stage-2 U-Boot environment first
	 *    so 2 MiB + 512 KiB Env (SG350H) auto-aligns to PROF_2M_512K. */
	static const uint32_t cand_sizes[4] = { 0x80000U, 0x20000U, 0x10000U, 0x40000U };
	bool found_env = false;
	for (uint32_t off = a->prof->env_scan_min; off + 0x10000U <= img_size; off += ERASE_BLK_SIZE) {
		for (size_t i = 0; i < 4; i++) {
			uint32_t csz = cand_sizes[i];
			if (off + csz > img_size)
				continue;
			if (parse_env_blob(img + off, csz, a)) {
				a->env_off = off;
				a->env_size = csz;
				found_env = true;
				break;
			}
		}
		if (found_env)
			break;
	}

	if (a->prof == &PROF_2M && found_env &&
	    a->env_off == 0x180000U && a->env_size == 0x80000U) {
		if (is_early_512k_layout(img, img_size, a))
			a->prof = &PROF_2M_512K_EARLY;
		else
			a->prof = &PROF_2M_512K;
	} else if (a->prof == &PROF_3M && found_env &&
		   a->env_off == 0x280000U && a->env_size == 0x40000U) {
		a->prof = &PROF_3M_4K;
	}

	uint32_t min_env = a->prof->guard2 + ((a->prof == &PROF_3M) ? ERASE_BLK_SIZE :
					      (a->prof == &PROF_3M_4K) ? ERASE_BLK_SIZE_4K : 0U);
	if (!found_env || a->env_off < min_env) {
		fprintf(stderr, "FAIL-CLOSED: No valid CRC32-verified Stage-2 U-Boot env "
				"found at >= 0x%06x\n", min_env);
		free_audit_env(a);
		return -EINVAL;
	}

	/* 2. Parse Stage-1 header @ 0x10 */
	if (memcmp(img + 0x10, "133s", 4) == 0 || memcmp(img + 0x10, "132s", 4) == 0) {
		memcpy(a->s1_magic, img + 0x10, 4);
		a->s1_magic[4] = '\0';
		a->s1_len = rd_le32(img + 0x14);
	} else if (a->prof->part_size == 0x200000U &&
		   (rd_le32(img + 0x800) & 0xfc000000U) == 0x14000000U) {
		memcpy(a->s1_magic, "2mBL", 5);
		a->s1_len = 0x20000U;
	} else {
		fprintf(stderr, "FAIL-CLOSED: Unrecognized Stage-1 header @ 0x10 "
				"(%02x %02x %02x %02x)\n",
			img[0x10], img[0x11], img[0x12], img[0x13]);
		free_audit_env(a);
		return -EINVAL;
	}

	/* Cross-SoC mismatch guard (132s vs 133s) */
	if (strcmp(ZWRT_INST_SOC, "zx279133") == 0 && strcmp(a->s1_magic, "132s") == 0) {
		fprintf(stderr, "FAIL-CLOSED: SoC mismatch! Flash Stage-1 is '132s' (ZX279132) "
				"but installer payload is for ZX279133!\n");
		free_audit_env(a);
		return -EINVAL;
	}
	if (strcmp(ZWRT_INST_SOC, "zx279132") == 0 && strcmp(a->s1_magic, "133s") == 0) {
		fprintf(stderr, "FAIL-CLOSED: SoC mismatch! Flash Stage-1 is '133s' (ZX279133) "
				"but installer payload is for ZX279132!\n");
		free_audit_env(a);
		return -EINVAL;
	}

	/* 3. Parse Stage-2 header @ 0x20010 / 0x40010 (or plaintext 2m raw Stage-2) */
	a->s2_off = 0;
	if (memcmp(img + 0x20010, "133s", 4) == 0 || memcmp(img + 0x20010, "132s", 4) == 0)
		a->s2_off = 0x20000U;
	else if (memcmp(img + 0x40010, "133s", 4) == 0 || memcmp(img + 0x40010, "132s", 4) == 0)
		a->s2_off = 0x40000U;

	if (a->s2_off != 0) {
		memcpy(a->s2_magic, img + a->s2_off + 0x10, 4);
		a->s2_magic[4] = '\0';
		a->s2_len = rd_le32(img + a->s2_off + 0x14);
		a->s2_end = a->s2_off + 0x200U + a->s2_len;
	} else if (a->prof->part_size == 0x200000U) {
		a->s2_off = 0x20000U;
		memcpy(a->s2_magic, "raw2", 5);
		a->s2_end = 0x20000U;
		a->s2_len = 0;
	} else {
		fprintf(stderr, "FAIL-CLOSED: Could not locate Stage-2 '133s'/'132s' header "
				"@ 0x20010 or 0x40010\n");
		free_audit_env(a);
		return -EINVAL;
	}

	if (is_tail_slot_layout(img, img_size, a))
		a->prof = &PROF_2M_TAIL;

	uint32_t slot_a = a->prof->slot_a;
	uint32_t slot_b = a->prof->slot_b;
	uint32_t guard1 = a->prof->guard1;
	uint32_t guard2 = a->prof->guard2;

	a->last_factory_used = a->s2_off;
	for (uint32_t pos = slot_a; pos > a->s2_off; pos--) {
		if (img[pos - 1] != 0xffU) {
			a->last_factory_used = pos;
			break;
		}
	}
	if (strcmp(a->s2_magic, "raw2") == 0) {
		a->s2_end = a->last_factory_used;
		a->s2_len = (a->s2_end > a->s2_off) ? (a->s2_end - a->s2_off) : 0;
	}

	if (a->s2_end > slot_a || a->last_factory_used > slot_a) {
		fprintf(stderr, "FAIL-CLOSED: Factory Stage-2 extends to 0x%06x (> Slot A 0x%06x)\n",
			(a->s2_end > a->last_factory_used) ? a->s2_end : a->last_factory_used,
			slot_a);
		free_audit_env(a);
		return -EINVAL;
	}

	/* 4. Audit Stage-1 K*1024, Stage-2 bootzpon, and stock `go` command.
	 *    NOTE: 3m ZTE Stage-2 ('133s'/'132s') is LZMA/encrypted so plaintext
	 *    symbol scanning cannot prove `go` is absent — only auto-switch to
	 *    `bootm go wps` when Stage-2 is visibly plaintext (contains "bootm\0"
	 *    or "U-Boot ") and lacks `go` (e.g. SG350H). */
	uint32_t s1_scan_end = (img_size < 0x20000U) ? img_size : 0x20000U;
	a->s1_k1024 = mem_contains(img + 0x800, s1_scan_end - 0x800,
				   S1_K1024_INSNS, sizeof(S1_K1024_INSNS));
	a->has_bootzpon = mem_contains(img + a->s2_off, slot_a - a->s2_off,
				       "bootzpon\0", 9);
	if (a->has_bootzpon)
		audit_bootzpon_hook(img, img_size, a);
	bool s2_plaintext = mem_contains(img + a->s2_off, slot_a - a->s2_off,
					 "bootm\0", 6) ||
			    mem_contains(img + a->s2_off, slot_a - a->s2_off,
					 "U-Boot ", 7);
	a->has_go_cmd = !s2_plaintext ||
			mem_contains(img + a->s2_off, slot_a - a->s2_off,
				     "start application at address", 28) ||
			mem_contains(img + a->s2_off, slot_a - a->s2_off,
				     "\0go\0", 4);
	if (opt->force_bootm_go)
		a->use_bootm_go = true;
	else if (opt->force_go_cmd)
		a->use_bootm_go = false;
	else
		a->use_bootm_go = !a->has_go_cmd;

	/* 5. Detect existing G76P/ZWPT cfg pool */
	if (a->prof->cfg_pool_size > 0U &&
	    a->prof->cfg_pool_off + 4 <= img_size) {
		const uint8_t *cp = img + a->prof->cfg_pool_off;
		if (memcmp(cp, "G76P", 4) == 0 || memcmp(cp, "ZWPT", 4) == 0) {
			a->has_cfg_pool = true;
			memcpy(a->cfg_pool_magic, cp, 4);
			a->cfg_pool_magic[4] = '\0';
		}
	}

	/* 6. SOBS Foreign-Data Collision Guard on [slot_a .. env_off) */
	if (!is_all_ff(img + slot_a, a->env_off - slot_a)) {
		/* Check guard bands */
		uint32_t bands[2][2] = { { guard1, slot_b }, { guard2, a->env_off } };
		for (int i = 0; i < 2; i++) {
			uint32_t gs = bands[i][0], ge = bands[i][1];
			if (ge <= gs)
				continue;
			if (is_all_ff(img + gs, ge - gs))
				continue;
			if (a->prof == &PROF_2M_512K &&
			    gs == a->prof->cfg_pool_off && a->has_cfg_pool)
				continue;
			fprintf(stderr, "FAIL-CLOSED: Non-0xFF foreign data in guard band "
					"[0x%06x..0x%06x) — refusing to overwrite!\n", gs, ge);
			free_audit_env(a);
			return -EINVAL;
		}
		/* Check Slot A and Slot B */
		uint32_t slots[2] = { slot_a, slot_b };
		for (int i = 0; i < 2; i++) {
			const uint8_t *sc = img + slots[i];
			if (is_all_ff(sc, SLOT_SIZE))
				continue;
			if (!is_valid_slot_uimg(sc)) {
				fprintf(stderr, "FAIL-CLOSED: Unknown non-0xFF data @ 0x%06x "
						"(magic=0x%08x) — refusing to overwrite!\n",
					slots[i], rd_be32(sc + 0));
				free_audit_env(a);
				return -EINVAL;
			}
			a->has_existing_slots = true;
		}
	}

	return 0;
}

static bool is_chainload_key(const char *k, bool bz_mode)
{
	if (strcmp(k, "ub_ra") == 0 || strcmp(k, "ub_rb") == 0 ||
	    strcmp(k, "ub_ma") == 0 || strcmp(k, "ub_mb") == 0 ||
	    strcmp(k, "ub_v") == 0 || strcmp(k, "ub_l") == 0 ||
	    strcmp(k, "ub_go") == 0 || strcmp(k, "ub_a") == 0 ||
	    strcmp(k, "ub_b") == 0 || strcmp(k, "ub_am") == 0 ||
	    strcmp(k, "ub_bm") == 0 || strcmp(k, "ub_boot") == 0 ||
	    strcmp(k, "o") == 0)
		return true;
	if (bz_mode)
		return strcmp(k, "bootdelay") == 0 ||
		       strcmp(k, "ub_orig_bootdelay") == 0;
	return strcmp(k, "bootcmd") == 0;
}

static const char *find_env_val(const struct boot_audit *a, const char *key)
{
	for (size_t i = 0; i < a->env_count; i++) {
		if (strcmp(a->env[i].key, key) == 0)
			return a->env[i].val;
	}
	return NULL;
}

static void detect_boot_mtd_part_name(const struct boot_audit *a, char out[32])
{
	const char *mp = find_env_val(a, "mtdparts");
	if (mp) {
		const char *p = mp;
		while ((p = strstr(p, "@0x0(")) != NULL || (p = strstr(mp, "@0(")) != NULL) {
			const char *ns = strchr(p, '(');
			const char *ne = ns ? strchr(ns + 1, ')') : NULL;
			if (!ns || !ne)
				break;
			size_t nlen = (size_t)(ne - (ns + 1));
			if (nlen > 0 && nlen < 31) {
				char cand[32];
				memcpy(cand, ns + 1, nlen);
				cand[nlen] = '\0';
				if (!strstr(cand, "whole") && !strstr(cand, "WHOLE")) {
					snprintf(out, 32, "%s", cand);
					return;
				}
			}
			p = ne + 1;
			if (strstr(p, "@0x0(") == NULL)
				break;
		}
	}
	snprintf(out, 32, "%s",
		 (a->prof->part_size == 0x300000U) ? "u-boot" : "boot");
}

static int append_kv(uint8_t *payload, size_t max_len, size_t *pos,
		     const char *k, const char *v)
{
	size_t klen = strlen(k);
	size_t vlen = strlen(v);
	if (*pos + klen + 1 + vlen + 2 > max_len)
		return -ENOSPC;
	memcpy(payload + *pos, k, klen);
	*pos += klen;
	payload[(*pos)++] = '=';
	memcpy(payload + *pos, v, vlen);
	*pos += vlen;
	payload[(*pos)++] = '\0';
	return 0;
}

static int build_chainload_env(const struct boot_audit *a, const struct cli_opts *opt,
			       bool use_bz_hook, uint8_t *out_env)
{
	uint32_t env_sz = a->env_size;
	size_t max_payload = env_sz - 4;
	uint8_t *payload = out_env + 4;
	memset(out_env, 0, env_sz);

	const char *orig_bootcmd = find_env_val(a, "bootcmd");
	const char *saved_orig = find_env_val(a, "ub_orig_bootcmd");
	const char *orig_delay = find_env_val(a, "bootdelay");
	const char *saved_delay = find_env_val(a, "ub_orig_bootdelay");
	const char *mtdids = find_env_val(a, "mtdids");
	const char *verinfo = find_env_val(a, "versioninfo");
	const char *to_save_orig = NULL;
	if (saved_orig && saved_orig[0]) {
		to_save_orig = saved_orig;
	} else if (orig_bootcmd && strncmp(orig_bootcmd, "run ub_boot;", 12) != 0) {
		to_save_orig = orig_bootcmd;
	}

	const char *to_save_delay = NULL;
	if (saved_delay && saved_delay[0])
		to_save_delay = saved_delay;
	else if (orig_delay && orig_delay[0] && strcmp(orig_delay, "3") != 0)
		to_save_delay = orig_delay;

	bool prefer_mtd = (to_save_orig && strstr(to_save_orig, "mtd read") != NULL) ||
			  (mtdids && strstr(mtdids, "spi-nand") != NULL) ||
			  (verinfo && strstr(verinfo, "V3.") != NULL);

	/* Tail-slot 2m (HX5-9saLite) chainloads through `nand read`. */
	if (a->prof == &PROF_2M_TAIL)
		prefer_mtd = false;

	char mtd_part[32];
	detect_boot_mtd_part_name(a, mtd_part);

	size_t pos = 0;
	for (size_t i = 0; i < a->env_count; i++) {
		if (is_chainload_key(a->env[i].key, use_bz_hook) ||
		    strcmp(a->env[i].key, "ub_orig_bootcmd") == 0)
			continue;
		if (use_bz_hook && strcmp(a->env[i].key, "bootcmd") == 0 &&
		    strncmp(a->env[i].val, "run ub_boot;", 12) == 0 && to_save_orig) {
			if (append_kv(payload, max_payload, &pos, "bootcmd", to_save_orig) != 0)
				return -ENOSPC;
			continue;
		}
		if (append_kv(payload, max_payload, &pos, a->env[i].key, a->env[i].val) != 0)
			return -ENOSPC;
	}

	char ub_ra[64], ub_rb[64], ub_ma[80], ub_mb[80], ub_go[96], bootcmd_buf[384];
	snprintf(ub_ra, sizeof(ub_ra), "nand read 89200000 %x %x",
		 a->prof->slot_a, SLOT_SIZE);
	snprintf(ub_rb, sizeof(ub_rb), "nand read 89200000 %x %x",
		 a->prof->slot_b, SLOT_SIZE);
	snprintf(ub_ma, sizeof(ub_ma), "mtd read %s 0x89200000 0x%x 0x%x",
		 mtd_part, a->prof->slot_a, SLOT_SIZE);
	snprintf(ub_mb, sizeof(ub_mb), "mtd read %s 0x89200000 0x%x 0x%x",
		 mtd_part, a->prof->slot_b, SLOT_SIZE);

	if (use_bz_hook) {
		if (opt->force_bootm_go)
			snprintf(ub_go, sizeof(ub_go), "dcache flush; icache flush; bootm go wps");
		else
			snprintf(ub_go, sizeof(ub_go), "dcache flush; icache flush; go 81000000 wps");

		const char *bz_pairs[][2] = {
			{ "bootdelay", "3" },
			{ "ub_ra", ub_ra },
			{ "ub_rb", ub_rb },
			{ "ub_v", "bootm start 89200000" },
			{ "ub_l", "bootm loados" },
			{ "ub_go", ub_go },
			{ "ub_a", "run ub_ra ub_v ub_l ub_go" },
			{ "ub_b", "run ub_rb ub_v ub_l ub_go" },
			{ "o", "run ub_a; run ub_b" },
		};
		for (size_t i = 0; i < sizeof(bz_pairs) / sizeof(bz_pairs[0]); i++) {
			if (append_kv(payload, max_payload, &pos, bz_pairs[i][0], bz_pairs[i][1]) != 0)
				return -ENOSPC;
		}
		if (to_save_delay) {
			if (append_kv(payload, max_payload, &pos, "ub_orig_bootdelay", to_save_delay) != 0)
				return -ENOSPC;
		}
		payload[pos] = '\0';
		uint32_t crc = calc_crc32(payload, max_payload);
		wr_le32(out_env, crc);
		return 0;
	}

	if (opt->force_bootm_go || a->use_bootm_go) {
		snprintf(ub_go, sizeof(ub_go), "dcache flush; icache flush; bootm go wps");
	} else if (opt->force_go_cmd) {
		snprintf(ub_go, sizeof(ub_go), "dcache flush; icache flush; go 81000000 wps");
	} else if (prefer_mtd) {
		/* ZTE U-Boot V3.0.6+ (e.g. G7615AV5): try bootm go wps first, fallback to go */
		snprintf(ub_go, sizeof(ub_go),
			 "dcache flush; icache flush; bootm go wps; go 81000000 wps");
	} else {
		/* Legacy V2.0.x: try go 81000000 wps first, fallback to bootm go wps */
		snprintf(ub_go, sizeof(ub_go),
			 "dcache flush; icache flush; go 81000000 wps; bootm go wps");
	}

	if (to_save_orig && strlen(to_save_orig) < 220) {
		snprintf(bootcmd_buf, sizeof(bootcmd_buf), "run ub_boot;%s", to_save_orig);
	} else {
		snprintf(bootcmd_buf, sizeof(bootcmd_buf), "run ub_boot;run nandboot;zxboot");
	}

	const char *ub_boot_val;
	if (a->prof->slot_a == a->prof->slot_b)
		ub_boot_val = prefer_mtd ? "run ub_am" : "run ub_a";
	else
		ub_boot_val = prefer_mtd
			? "run ub_am; run ub_bm; run ub_a; run ub_b"
			: "run ub_a; run ub_b; run ub_am; run ub_bm";

	const char *pairs[][2] = {
		{ "ub_ra", ub_ra },
		{ "ub_rb", ub_rb },
		{ "ub_ma", ub_ma },
		{ "ub_mb", ub_mb },
		{ "ub_v", "bootm start 89200000" },
		{ "ub_l", "bootm loados" },
		{ "ub_go", ub_go },
		{ "ub_a", "run ub_ra ub_v ub_l ub_go" },
		{ "ub_b", "run ub_rb ub_v ub_l ub_go" },
		{ "ub_am", "run ub_ma ub_v ub_l ub_go" },
		{ "ub_bm", "run ub_mb ub_v ub_l ub_go" },
		{ "ub_boot", ub_boot_val },
		{ "bootcmd", bootcmd_buf },
	};
	for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
		if (append_kv(payload, max_payload, &pos, pairs[i][0], pairs[i][1]) != 0)
			return -ENOSPC;
	}
	if (to_save_orig) {
		if (append_kv(payload, max_payload, &pos, "ub_orig_bootcmd", to_save_orig) != 0)
			return -ENOSPC;
	}
	payload[pos] = '\0';
	uint32_t crc = calc_crc32(payload, max_payload);
	wr_le32(out_env, crc);
	return 0;
}

static int build_uninstall_env(const struct boot_audit *a, uint8_t *out_env)
{
	uint32_t env_sz = a->env_size;
	size_t max_payload = env_sz - 4;
	uint8_t *payload = out_env + 4;
	memset(out_env, 0, env_sz);

	const char *orig = find_env_val(a, "ub_orig_bootcmd");
	const char *cur = find_env_val(a, "bootcmd");
	const char *orig_delay = find_env_val(a, "ub_orig_bootdelay");
	bool had_prefixed_bootcmd = (orig && orig[0]) ||
				    (cur && strncmp(cur, "run ub_boot;", 12) == 0);
	const char *restored = "run nandboot;zxboot";
	if (orig && orig[0])
		restored = orig;
	else if (cur && strncmp(cur, "run ub_boot;", 12) == 0 && cur[12] != '\0')
		restored = cur + 12;
	else if (cur && cur[0])
		restored = cur;

	size_t pos = 0;
	for (size_t i = 0; i < a->env_count; i++) {
		if (is_chainload_key(a->env[i].key, false) ||
		    strcmp(a->env[i].key, "ub_orig_bootcmd") == 0 ||
		    strcmp(a->env[i].key, "ub_orig_bootdelay") == 0)
			continue;
		if (orig_delay && orig_delay[0] && strcmp(a->env[i].key, "bootdelay") == 0)
			continue;
		if (append_kv(payload, max_payload, &pos, a->env[i].key, a->env[i].val) != 0)
			return -ENOSPC;
	}
	if (orig_delay && orig_delay[0]) {
		if (append_kv(payload, max_payload, &pos, "bootdelay", orig_delay) != 0)
			return -ENOSPC;
	}
	if (had_prefixed_bootcmd || (cur && cur[0])) {
		if (append_kv(payload, max_payload, &pos, "bootcmd", restored) != 0)
			return -ENOSPC;
	}
	payload[pos] = '\0';
	uint32_t crc = calc_crc32(payload, max_payload);
	wr_le32(out_env, crc);
	return 0;
}

/* ---------- Target MTD Discovery, Board Check, & Safe Flashing ---------- */

static int check_runtime_board_compat(const struct cli_opts *opt)
{
#ifdef __linux__
	if (ZWRT_INST_COMPAT[0] == '\0')
		return 0;
	int fd = open("/proc/device-tree/compatible", O_RDONLY);
	if (fd < 0)
		return 0; /* Stock firmware may not expose DT compatible */
	char buf[256];
	ssize_t n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n <= 0)
		return 0;
	buf[n] = '\0';
	/* Compatible is NUL-separated string list */
	bool matched = false;
	const char *oem_generic = NULL;
	for (ssize_t i = 0; i < n;) {
		const char *s = buf + i;
		const char *p = ZWRT_INST_COMPAT;
		while (*p) {
			const char *sep = strchr(p, ';');
			size_t clen = sep ? (size_t)(sep - p) : strlen(p);
			if (clen > 0 && strlen(s) == clen && memcmp(s, p, clen) == 0) {
				matched = true;
				break;
			}
			if (!sep)
				break;
			p = sep + 1;
		}
		if (matched)
			break;
		if (strcmp(s, "zte,132s") == 0 || strcmp(s, "zte,133s") == 0 ||
		    strcmp(s, "zte,132") == 0 || strcmp(s, "zte,133") == 0)
			oem_generic = s;
		i += (ssize_t)strlen(s) + 1;
	}
	if (!matched) {
		fprintf(stderr,
			"%s: Running board DT compatible '%s' != installer target '%s'!\n",
			opt->force_board ? "WARNING" : "FAIL-CLOSED",
			buf, ZWRT_INST_COMPAT);
		if (oem_generic) {
			bool is_132 = (strcmp(oem_generic, "zte,132s") == 0 || strcmp(oem_generic, "zte,132") == 0);
			bool is_133 = (strcmp(oem_generic, "zte,133s") == 0 || strcmp(oem_generic, "zte,133") == 0);
			bool soc_match =
				(is_132 && strcmp(ZWRT_INST_SOC, "zx279132") == 0) ||
				(is_133 && strcmp(ZWRT_INST_SOC, "zx279133") == 0);
			if (!soc_match) {
				fprintf(stderr,
					"WARNING: Generic OEM SoC '%s' does NOT match installer target SoC '%s'!\n",
					oem_generic, ZWRT_INST_SOC);
			} else if (!opt->force_board) {
				fprintf(stderr,
					"Note: OEM stock Linux reports generic SoC compatible '%s'; "
					"verify your exact board model before passing --force-board.\n",
					oem_generic);
			}
		}
		if (!opt->force_board) {
			fprintf(stderr,
				"Refusing to continue (pass --force-board to override).\n");
			return -EINVAL;
		}
	}
#else
	(void)opt;
#endif
	return 0;
}

#ifdef __linux__
static bool is_boot_part_name(const char *name)
{
	return strcasecmp(name, "boot") == 0 ||
	       strcasecmp(name, "uboot") == 0 ||
	       strcasecmp(name, "u-boot") == 0 ||
	       strcasecmp(name, "bootloader") == 0 ||
	       strcasecmp(name, "boot0") == 0 ||
	       strcasecmp(name, "boot_a") == 0 ||
	       strcasecmp(name, "uboot1") == 0 ||
	       strcasecmp(name, "uboot_a") == 0;
}
#endif

static int discover_mtd_device(const struct cli_opts *opt, struct mtd_target *t)
{
	memset(t, 0, sizeof(*t));

	if (opt->sim_file) {
		struct stat st;
		if (stat(opt->sim_file, &st) != 0) {
			fprintf(stderr, "ERROR: Cannot stat --sim-file '%s': %s\n",
				opt->sim_file, strerror(errno));
			return -errno;
		}
		t->is_sim = true;
		snprintf(t->dev_path, sizeof(t->dev_path), "%s", opt->sim_file);
		snprintf(t->part_name, sizeof(t->part_name), "sim-file");
		t->size = (uint32_t)st.st_size;
		t->erasesize = ERASE_BLK_SIZE;
		t->writesize = 2048U;
		t->flags = MTD_WRITEABLE;
		t->writable = true;
		t->bad_blocks = 0;
		return 0;
	}

#ifdef __linux__
	if (opt->mtd_dev) {
		snprintf(t->dev_path, sizeof(t->dev_path), "%s", opt->mtd_dev);
		snprintf(t->part_name, sizeof(t->part_name), "manual");
	} else {
		FILE *fp = fopen("/proc/mtd", "r");
		if (!fp) {
			fprintf(stderr, "ERROR: Cannot open /proc/mtd: %s\n", strerror(errno));
			return -errno;
		}
		char line[256];
		bool found = false;
		while (fgets(line, sizeof(line), fp)) {
			char dev[32], name[64];
			unsigned int sz = 0, esz = 0;
			if (sscanf(line, "%31[^:]: %x %x \"%63[^\"]\"",
				   dev, &sz, &esz, name) == 4) {
				if (is_boot_part_name(name) &&
				    (sz == 0x200000U || sz == 0x300000U) &&
				    (esz == ERASE_BLK_SIZE || esz == ERASE_BLK_SIZE_4K)) {
					snprintf(t->dev_path, sizeof(t->dev_path), "/dev/%s", dev);
					snprintf(t->part_name, sizeof(t->part_name), "%s", name);
					found = true;
					break;
				}
			}
		}
		fclose(fp);
		if (!found) {
			fprintf(stderr, "FAIL-CLOSED: Could not auto-detect 1MiB/2MiB/3MiB boot MTD "
					"partition in /proc/mtd.\n"
					"Pass --mtd /dev/mtdX explicitly after checking `cat /proc/mtd`.\n");
			return -ENOENT;
		}
	}

	int fd = open(t->dev_path, O_RDONLY);
	if (fd < 0) {
		fprintf(stderr, "ERROR: Cannot open %s: %s\n", t->dev_path, strerror(errno));
		return -errno;
	}
	struct mtd_info_user mi;
	if (ioctl(fd, MEMGETINFO, &mi) != 0) {
		fprintf(stderr, "ERROR: MEMGETINFO failed on %s: %s\n",
			t->dev_path, strerror(errno));
		close(fd);
		return -errno;
	}
	t->size = mi.size;
	t->erasesize = mi.erasesize;
	t->writesize = mi.writesize;
	t->flags = mi.flags;
	t->writable = (mi.flags & MTD_WRITEABLE) != 0;

	if ((t->size != 0x200000U && t->size != 0x300000U) ||
	    (t->erasesize != ERASE_BLK_SIZE && t->erasesize != ERASE_BLK_SIZE_4K) ||
	    t->writesize == 0 || (t->erasesize % t->writesize) != 0) {
		fprintf(stderr, "FAIL-CLOSED: Unexpected MTD geometry on %s "
				"(size=0x%x erase=0x%x page=0x%x)\n",
			t->dev_path, t->size, t->erasesize, t->writesize);
		close(fd);
		return -EINVAL;
	}

	/* Scan every eraseblock for bad blocks */
	t->bad_blocks = 0;
	for (uint32_t off = 0; off < t->size; off += t->erasesize) {
		loff_t loff = (loff_t)off;
		int bb = ioctl(fd, MEMGETBADBLOCK, &loff);
		if (bb < 0) {
			fprintf(stderr, "ERROR: MEMGETBADBLOCK @ 0x%06x failed: %s\n",
				off, strerror(errno));
			close(fd);
			return -errno;
		}
		if (bb > 0) {
			fprintf(stderr, "FAIL-CLOSED: Bad NAND block detected @ 0x%06x on %s!\n",
				off, t->dev_path);
			t->bad_blocks++;
		}
	}
	close(fd);
	return 0;
#else
	fprintf(stderr, "ERROR: Non-Linux host requires --sim-file <boot_dump.bin>\n");
	return -EINVAL;
#endif
}

static bool is_block_in_write_fence(uint32_t blk_off, const struct write_fence *f)
{
	uint32_t eb = f->erasesize ? f->erasesize : ERASE_BLK_SIZE;

	if ((blk_off & (eb - 1U)) != 0)
		return false;
	/* Never allow writing into Block 0 (Stage-1 SPL / RSA header) */
	if (blk_off < eb)
		return false;
	/* Never allow writing into G76P / ZWPT cfg pool */
	if (f->cfg_size > 0 &&
	    blk_off >= f->cfg_off && blk_off < f->cfg_off + f->cfg_size)
		return false;
	/* Stage-2 bootzpon dispatch blocks only when explicitly proven & armed */
	if (blk_off < f->slot_a) {
		if (f->allow_bz_hook &&
		    (blk_off == f->bz_str_blk || blk_off == f->bz_ptr_blk))
			return true;
		return false;
	}
	/* Only allow Slot A, Slot B, or Env */
	if (blk_off >= f->slot_a && blk_off < f->slot_a + SLOT_SIZE)
		return true;
	if (blk_off >= f->slot_b && blk_off < f->slot_b + SLOT_SIZE)
		return true;
	if (blk_off >= f->env_off && blk_off < f->env_off + f->env_size)
		return true;
	return false;
}

static int program_region_checked(int fd, const struct mtd_target *t,
				  const struct write_fence *fence,
				  uint8_t *cur_img, const uint8_t *want_img,
				  uint32_t off, uint32_t len, const char *label)
{
	uint32_t eb = t->erasesize;

	if ((eb != ERASE_BLK_SIZE && eb != ERASE_BLK_SIZE_4K) ||
	    (off & (eb - 1U)) != 0 || (len & (eb - 1U)) != 0) {
		fprintf(stderr, "FAIL-CLOSED: Unaligned region %s [0x%06x..+0x%x) (eb=0x%x)\n",
			label, off, len, eb);
		return -EINVAL;
	}

	static uint8_t rb[MAX_ERASE_BLK_SIZE];
	uint32_t written_blks = 0, skipped_blks = 0;

	for (uint32_t blk = off; blk < off + len; blk += eb) {
		if (!is_block_in_write_fence(blk, fence)) {
			fprintf(stderr, "FAIL-CLOSED: Write-fence blocked erase/write "
					"@ 0x%06x (%s)!\n", blk, label);
			return -EPERM;
		}
		if (memcmp(cur_img + blk, want_img + blk, eb) == 0) {
			skipped_blks++;
			continue;
		}

		if (t->is_sim) {
			memcpy(cur_img + blk, want_img + blk, eb);
			written_blks++;
			continue;
		}

#ifdef __linux__
		struct erase_info_user ei;
		ei.start = blk;
		ei.length = eb;
		if (ioctl(fd, MEMERASE, &ei) != 0) {
			fprintf(stderr, "ERROR: MEMERASE failed @ 0x%06x (%s): %s\n",
				blk, label, strerror(errno));
			return -errno;
		}

		/* Skip programming all-0xFF pages (clean NAND blank state) */
		for (uint32_t p = 0; p < eb; p += t->writesize) {
			if (is_all_ff(want_img + blk + p, t->writesize))
				continue;
			if (lseek(fd, (off_t)(blk + p), SEEK_SET) != (off_t)(blk + p))
				return -errno;
			int wret = write_full_fd(fd, want_img + blk + p, t->writesize);
			if (wret != 0) {
				fprintf(stderr, "ERROR: NAND write failed @ 0x%06x (%s): %s\n",
					blk + p, label, strerror(-wret));
				return wret;
			}
		}
		if (fsync(fd) != 0 && errno != EINVAL)
			return -errno;

		/* Immediate block read-back verification */
		if (lseek(fd, (off_t)blk, SEEK_SET) != (off_t)blk)
			return -errno;
		int rret = read_full_fd(fd, rb, eb);
		if (rret != 0) {
			fprintf(stderr, "ERROR: Read-back failed @ 0x%06x (%s): %s\n",
				blk, label, strerror(-rret));
			return rret;
		}
		if (memcmp(rb, want_img + blk, eb) != 0) {
			fprintf(stderr, "ERROR: Read-back VERIFY MISMATCH @ 0x%06x (%s)!\n",
				blk, label);
			return -EIO;
		}
		memcpy(cur_img + blk, rb, eb);
		written_blks++;
#else
		(void)fd;
		(void)rb;
		return -ENOSYS;
#endif
	}

	printf("  [OK] %-8s 0x%06x..0x%06x (programmed %u blk, unchanged %u blk)\n",
	       label, off, off + len, written_blks, skipped_blks);
	return 0;
}

static void print_ro_guidance(const struct mtd_target *t, const char *argv0)
{
	fprintf(stderr, "\n[READ-ONLY MTD] %s ('%s') is locked read-only by the running kernel.\n",
		t->dev_path, t->part_name);
	fprintf(stderr, "Choose ONE of these safe ways to proceed:\n");
	fprintf(stderr, "  1) In ZWRT/OpenWrt (recommended one-command flash):\n");
	fprintf(stderr, "       insmod mtd-rw i_want_a_brick=1 && %s --flash\n", argv0);
	fprintf(stderr, "  2) In stock ZTE firmware (Telnet/SSH where boot/mtd1 is writable):\n");
	fprintf(stderr, "       %s --flash\n", argv0);
	fprintf(stderr, "  3) Export verified files locally on this router (zero PC/Python needed):\n");
	fprintf(stderr, "       %s --export-uimg /tmp/u-boot-zwrt.uimg        # for serial TFTP RAM test\n", argv0);
	fprintf(stderr, "       %s --export-stitched /tmp/boot-zwrt.bin       # ready-to-flash full image\n\n", argv0);
}

static void print_usage(const char *prog)
{
	printf("ZWRT Single-Binary U-Boot Installer (board=%s soc=%s)\n",
	       ZWRT_INST_BOARD, ZWRT_INST_SOC);
	printf("Embedded uImage: %u B (sha256=%.16s...)\n\n",
	       (unsigned int)g_embedded_uimg_len, ZWRT_INST_UIMG_SHA256);
	printf("Usage: %s [ACTION] [OPTIONS]\n\n", prog);
	printf("Actions (default: --check):\n");
	printf("  --check                  Read-only full audit of boot partition & payload\n");
	printf("  --flash                  Backup + atomic flash (Slot B -> Slot A -> Env) + verify\n");
	printf("  --rollback <backup.bin>  Restore Slot A/B & Env from backup (Stage-1/2 untouched)\n");
	printf("  --uninstall              Erase Slot A/B to 0xFF and restore original bootcmd\n");
	printf("  --export-stitched <out>  Read local boot MTD and write stitched image (works on RO MTD)\n");
	printf("  --export-uimg <out>      Extract embedded .uimg payload (for serial TFTP RAM test)\n\n");
	printf("Options:\n");
	printf("  --mtd <dev>              Override auto-detected MTD device (e.g. /dev/mtd0)\n");
	printf("  --ip <192.168.x.1>       Override WebUI recovery IP inside uImage\n");
	printf("  --backup <path>          Custom backup output path for --flash\n");
	printf("  --uimg <path>            Override embedded uImage with external .uimg file\n");
	printf("  --reboot                 Reboot automatically after 100%% verified --flash\n");
	printf("  --bootm-go / --go-cmd    Force chainload jump command (default: auto-detect)\n");
	printf("  --force-board            Bypass /proc/device-tree/compatible mismatch guard\n");
	printf("  --force-bootzpon         Confirm Stage-2 bootzpon hook on unseen Stage-1 (or env-only with --no-patch-bootzpon)\n");
	printf("  --no-patch-bootzpon      Disable automatic 22B Stage-2 bootzpon dispatch hook\n");
	printf("  --sim-file <dump.bin>    Offline simulation against a boot partition dump\n");
	printf("  --sim-out <out.bin>      Write simulated resulting image (with --sim-file)\n");
	printf("  -h, --help               Show this help\n");
}

static int parse_args(int argc, char **argv, struct cli_opts *opt)
{
	memset(opt, 0, sizeof(*opt));
	opt->action = ACT_CHECK;

	for (int i = 1; i < argc; i++) {
		const char *a = argv[i];
		if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
			print_usage(argv[0]);
			exit(0);
		} else if (strcmp(a, "--check") == 0 || strcmp(a, "check") == 0 ||
			   strcmp(a, "--dry-run") == 0) {
			opt->action = ACT_CHECK;
		} else if (strcmp(a, "--flash") == 0) {
			opt->action = ACT_FLASH;
		} else if (strcmp(a, "--uninstall") == 0) {
			opt->action = ACT_UNINSTALL;
		} else if (strcmp(a, "--rollback") == 0 && i + 1 < argc) {
			opt->action = ACT_ROLLBACK;
			opt->rollback_path = argv[++i];
		} else if (strcmp(a, "--export-stitched") == 0 && i + 1 < argc) {
			opt->action = ACT_EXPORT_STITCHED;
			opt->export_path = argv[++i];
		} else if (strcmp(a, "--export-uimg") == 0 && i + 1 < argc) {
			opt->action = ACT_EXPORT_UIMG;
			opt->export_path = argv[++i];
		} else if (strcmp(a, "--mtd") == 0 && i + 1 < argc) {
			opt->mtd_dev = argv[++i];
		} else if (strcmp(a, "--ip") == 0 && i + 1 < argc) {
			opt->ip_override = argv[++i];
		} else if (strcmp(a, "--backup") == 0 && i + 1 < argc) {
			opt->backup_path = argv[++i];
		} else if (strcmp(a, "--uimg") == 0 && i + 1 < argc) {
			opt->uimg_path = argv[++i];
		} else if (strcmp(a, "--sim-file") == 0 && i + 1 < argc) {
			opt->sim_file = argv[++i];
		} else if (strcmp(a, "--sim-out") == 0 && i + 1 < argc) {
			opt->sim_out = argv[++i];
		} else if (strcmp(a, "--reboot") == 0) {
			opt->do_reboot = true;
		} else if (strcmp(a, "--no-backup") == 0) {
			opt->no_backup = true;
		} else if (strcmp(a, "--force-board") == 0) {
			opt->force_board = true;
		} else if (strcmp(a, "--force-bootzpon") == 0) {
			opt->force_bootzpon = true;
		} else if (strcmp(a, "--no-patch-bootzpon") == 0) {
			opt->no_patch_bootzpon = true;
		} else if (strcmp(a, "--bootm-go") == 0) {
			opt->force_bootm_go = true;
		} else if (strcmp(a, "--go-cmd") == 0) {
			opt->force_go_cmd = true;
		} else {
			fprintf(stderr, "ERROR: Unknown or incomplete argument '%s'\n", a);
			return -EINVAL;
		}
	}
	if (opt->force_bootm_go && opt->force_go_cmd) {
		fprintf(stderr, "ERROR: --bootm-go and --go-cmd are mutually exclusive\n");
		return -EINVAL;
	}
	return 0;
}

int main(int argc, char **argv)
{
	struct cli_opts opt;
	if (parse_args(argc, argv, &opt) != 0)
		return 2;

	/* Load & validate uImage payload (embedded or --uimg override) */
	uint8_t *ext_uimg = NULL;
	size_t ext_uimg_len = 0;
	const uint8_t *uimg_raw = g_embedded_uimg;
	size_t uimg_raw_len = g_embedded_uimg_len;

	if (opt.uimg_path) {
		int r = load_file(opt.uimg_path, &ext_uimg, &ext_uimg_len, SLOT_SIZE);
		if (r != 0) {
			fprintf(stderr, "ERROR: Failed to load --uimg '%s': %s\n",
				opt.uimg_path, strerror(-r));
			return 1;
		}
		uimg_raw = ext_uimg;
		uimg_raw_len = ext_uimg_len;
	}

	uint8_t slot_uimg[SLOT_SIZE];
	struct uimg_meta umeta;
	if (prepare_slot_uimage(uimg_raw, uimg_raw_len, opt.ip_override,
				slot_uimg, &umeta) != 0) {
		free(ext_uimg);
		return 1;
	}

	/* Quick path: --export-uimg doesn't even need MTD access */
	if (opt.action == ACT_EXPORT_UIMG) {
		int r = write_and_verify_file(opt.export_path, slot_uimg, umeta.uimg_len);
		free(ext_uimg);
		if (r != 0) {
			fprintf(stderr, "ERROR: Failed to export uImage to '%s': %s\n",
				opt.export_path, strerror(-r));
			return 1;
		}
		char hex[65];
		sha256_hex(slot_uimg, umeta.uimg_len, hex);
		printf("[OK] Exported verified uImage: %s (%u B, ip=%u.%u.%u.%u, sha256=%.16s...)\n",
		       opt.export_path, umeta.uimg_len,
		       umeta.ip[0], umeta.ip[1], umeta.ip[2], umeta.ip[3], hex);
		return 0;
	}

	if (!opt.sim_file && check_runtime_board_compat(&opt) != 0) {
		free(ext_uimg);
		return 1;
	}

	struct mtd_target target;
	if (discover_mtd_device(&opt, &target) != 0) {
		free(ext_uimg);
		return 1;
	}

	/* Read complete current boot partition into memory */
	uint8_t *cur_img = malloc(target.size);
	uint8_t *want_img = malloc(target.size);
	if (!cur_img || !want_img) {
		fprintf(stderr, "ERROR: Out of memory\n");
		free(ext_uimg);
		free(cur_img);
		free(want_img);
		return 1;
	}

	int rfd = open(target.dev_path, O_RDONLY);
	if (rfd < 0) {
		fprintf(stderr, "ERROR: Failed to open %s for reading: %s\n",
			target.dev_path, strerror(errno));
		goto fail;
	}
	int rret = read_full_fd(rfd, cur_img, target.size);
	close(rfd);
	if (rret != 0) {
		fprintf(stderr, "ERROR: Failed to read %u B from %s: %s\n",
			target.size, target.dev_path, strerror(-rret));
		goto fail;
	}

	struct boot_audit audit;
	if (audit_boot_image(cur_img, target.size, &opt, &audit) != 0)
		goto fail;

	if (target.is_sim && audit.prof == &PROF_3M_4K) {
		target.erasesize = ERASE_BLK_SIZE_4K;
		target.writesize = 4096U;
	}
	if (!target.is_sim &&
	    ((target.erasesize == ERASE_BLK_SIZE_4K) != (audit.prof == &PROF_3M_4K))) {
		fprintf(stderr, "FAIL-CLOSED: Eraseblock 0x%x does not match layout '%s'!\n",
			target.erasesize, audit.prof->name);
		free_audit_env(&audit);
		goto fail;
	}

	char cur_sha[65];
	sha256_hex(cur_img, target.size, cur_sha);

	printf("=== ZWRT Single-Binary U-Boot Installer (%s / %s) ===\n",
	       ZWRT_INST_BOARD, ZWRT_INST_SOC);
	printf("Target MTD : %s (name='%s', size=%u KiB, erase=%u KiB, page=%u B, rw=%s, bad_blks=%d)\n",
	       target.dev_path, target.part_name,
	       target.size / 1024U, target.erasesize / 1024U, target.writesize,
	       target.writable ? "YES" : "NO(read-only)", target.bad_blocks);
	printf("Layout     : %s (Slot A=0x%06x, Slot B=0x%06x, Env=0x%06x[%u KiB], CfgPool=0x%06x[%u KiB])\n",
	       audit.prof->name, audit.prof->slot_a, audit.prof->slot_b,
	       audit.env_off, audit.env_size / 1024U,
	       audit.prof->cfg_pool_off, audit.prof->cfg_pool_size / 1024U);
	printf("Stock Boot : S1='%s'(%u B, k1024=%d), S2='%s'@0x%06x..0x%06x (headroom=%u KiB), "
	       "go_cmd=%d, bootzpon=%d\n",
	       audit.s1_magic, audit.s1_len, audit.s1_k1024 ? 1 : 0,
	       audit.s2_magic, audit.s2_off, audit.last_factory_used,
	       (audit.prof->slot_a - audit.last_factory_used) / 1024U,
	       audit.has_go_cmd ? 1 : 0, audit.has_bootzpon ? 1 : 0);
	printf("Stock Env  : CRC32=0x%08x (%zu vars), jump='%s', slots=%s, cfg_pool=%s\n",
	       audit.env_crc, audit.env_count,
	       audit.use_bootm_go ? "bootm go wps" : "go 81000000 wps",
	       audit.has_existing_slots ? "existing-zwrt" : "virgin-0xff",
	       audit.has_cfg_pool ? audit.cfg_pool_magic
				  : (audit.prof->cfg_pool_size == 0U ? "disabled" : "empty-0xff"));
	printf("Payload    : '%s' (%u B, headroom=%u B, ip=%u.%u.%u.%u, hcrc=0x%08x dcrc=0x%08x)\n",
	       umeta.name, umeta.uimg_len, SLOT_SIZE - umeta.uimg_len,
	       umeta.ip[0], umeta.ip[1], umeta.ip[2], umeta.ip[3],
	       umeta.hcrc, umeta.dcrc);
	bool is_probe = (strstr(ZWRT_INST_BOARD, "_probe") != NULL ||
			 strstr(ZWRT_INST_BOARD, "-probe") != NULL ||
			 strstr(umeta.name, "PROBE-RO") != NULL);
	if (is_probe && opt.action != ACT_UNINSTALL && opt.action != ACT_ROLLBACK) {
		printf("NOTICE     : PROBE-RO read-only diagnostic image (Flash writes locked in WebUI,\n"
		       "             always boots into Failsafe). For normal use, flash the non-'_probe' installer.\n");
	}
	printf("Cur SHA256 : %s\n", cur_sha);

	if (audit.has_bootzpon) {
		if (audit.bz.supported) {
			printf("Bootzpon   : VERIFIED 22B dispatch hook (%s) | S1=%s (k1024@0x%05x, BTL#=%s, s2_hdr=%s)\n",
			       audit.bz.already_patched ? "already-patched" : "stock-ready",
			       audit.bz.s1_verified ? audit.bz.s1_desc : "unseen-auto-audited",
			       audit.bz.s1_k1024_off,
			       audit.bz.s1_btl_unlocked ? "UNLOCKED" : "locked/unknown",
			       audit.bz.s2_enc_prefix_ok ? "K=0x80-MATCH" : "DIFFERENT");
			printf("             str@0x%06x(blk 0x%06x), cmd@0x%06x+rela@0x%06x(blk 0x%06x), "
			       "VA 0x%llx->0x%llx (Blk0 & sig-tail<0x40800 untouched)\n",
			       audit.bz.str_off, audit.bz.str_blk,
			       audit.bz.cmd_tbl_off, audit.bz.rela_off, audit.bz.ptr_blk,
			       (unsigned long long)audit.bz.orig_va,
			       (unsigned long long)audit.bz.new_va);
		} else {
			printf("WARNING    : Stock Stage-2 contains 'bootzpon' and hook proof failed (%s)!\n",
			       audit.bz.reject_reason);
		}
	}

	if (target.bad_blocks > 0) {
		fprintf(stderr, "FAIL-CLOSED: %d bad block(s) in boot partition — refusing.\n",
			target.bad_blocks);
		free_audit_env(&audit);
		goto fail;
	}

	/* Build target image according to requested action */
	memcpy(want_img, cur_img, target.size);
	bool use_bz_hook = false;

	if (opt.action == ACT_CHECK) {
		printf("\n[CHECK PASS] Audit succeeded cleanly (read-only mode, 0 bytes written).\n");
		if (!target.writable)
			print_ro_guidance(&target, argv[0]);
		else if (is_probe)
			printf("WARNING: This is a PROBE-RO diagnostic installer (locks WebUI Flash writes and always enters Failsafe).\n"
			       "Only run `%s --flash` if you intentionally want PROBE-RO; for daily use, use the non-'_probe' installer.\n",
			       argv[0]);
		else if (audit.has_bootzpon && audit.bz.supported &&
			 (audit.bz.s1_verified || audit.bz.s2_enc_prefix_ok))
			printf("Ready to install (auto 22B bootzpon hook + env o/ub_a/ub_b/bootdelay=3): "
			       "run `%s --flash --reboot`.\n", argv[0]);
		else
			printf("Ready to install: run `%s --flash`.\n", argv[0]);
		free_audit_env(&audit);
		free(ext_uimg);
		free(cur_img);
		free(want_img);
		return 0;
	}

	if (opt.action == ACT_FLASH || opt.action == ACT_EXPORT_STITCHED) {
		if (audit.has_bootzpon) {
			if (opt.no_patch_bootzpon) {
				if (!opt.force_bootzpon) {
					fprintf(stderr, "FAIL-CLOSED: --no-patch-bootzpon on a 'bootzpon' Stage-2 "
							"requires --force-bootzpon.\n");
					free_audit_env(&audit);
					goto fail;
				}
			} else if (audit.bz.supported) {
				if (!audit.bz.s1_verified && !audit.bz.s2_enc_prefix_ok && !opt.force_bootzpon) {
					fprintf(stderr, "FAIL-CLOSED: Unseen Stage-1 (%.16s...) and unseen S2 enc header; "
							"back up MTD first then pass --force-bootzpon to confirm.\n",
						audit.bz.s1_sha256);
					free_audit_env(&audit);
					goto fail;
				}
				use_bz_hook = true;
			} else if (!opt.force_bootzpon) {
				fprintf(stderr, "FAIL-CLOSED: Stock Stage-2 has 'bootzpon' and hook proof failed (%s).\n",
					audit.bz.reject_reason);
				free_audit_env(&audit);
				goto fail;
			}
		}
		memcpy(want_img + audit.prof->slot_a, slot_uimg, SLOT_SIZE);
		memcpy(want_img + audit.prof->slot_b, slot_uimg, SLOT_SIZE);
		if (use_bz_hook)
			apply_bootzpon_hook(want_img, &audit.bz);
		if (build_chainload_env(&audit, &opt, use_bz_hook, want_img + audit.env_off) != 0) {
			fprintf(stderr, "ERROR: U-Boot environment overflow!\n");
			free_audit_env(&audit);
			goto fail;
		}
	} else if (opt.action == ACT_UNINSTALL) {
		memset(want_img + audit.prof->slot_a, 0xff, SLOT_SIZE);
		memset(want_img + audit.prof->slot_b, 0xff, SLOT_SIZE);
		if (audit.has_bootzpon && audit.bz.supported && audit.bz.already_patched) {
			use_bz_hook = true;
			revert_bootzpon_hook(want_img, &audit.bz);
		}
		if (build_uninstall_env(&audit, want_img + audit.env_off) != 0) {
			fprintf(stderr, "ERROR: Failed to build restored U-Boot environment!\n");
			free_audit_env(&audit);
			goto fail;
		}
	} else if (opt.action == ACT_ROLLBACK) {
		uint8_t *bk = NULL;
		size_t bk_len = 0;
		int br = load_file(opt.rollback_path, &bk, &bk_len, target.size + 1);
		if (br != 0 || bk_len != target.size) {
			fprintf(stderr, "FAIL-CLOSED: Invalid rollback backup '%s' "
					"(got %zu B, want %u B)\n",
				opt.rollback_path, bk_len, target.size);
			free(bk);
			free_audit_env(&audit);
			goto fail;
		}
		if (memcmp(bk, cur_img, audit.prof->slot_a) != 0) {
			if (audit.has_bootzpon && audit.bz.supported &&
			    diff_only_in_bz_hook(bk, cur_img, audit.prof->slot_a, &audit.bz)) {
				use_bz_hook = true;
				memcpy(want_img + audit.bz.str_blk, bk + audit.bz.str_blk, target.erasesize);
				memcpy(want_img + audit.bz.ptr_blk, bk + audit.bz.ptr_blk, target.erasesize);
			} else {
				fprintf(stderr, "FAIL-CLOSED: Rollback backup Stage-1/Stage-2 differs from "
						"flash [0..0x%06x) outside verified hook sites — refusing!\n",
					audit.prof->slot_a);
				free(bk);
				free_audit_env(&audit);
				goto fail;
			}
		}
		/* Restore Slot A, Slot B, Env (and Stage-2 hook blocks if matched above) */
		memcpy(want_img + audit.prof->slot_a, bk + audit.prof->slot_a, SLOT_SIZE);
		memcpy(want_img + audit.prof->slot_b, bk + audit.prof->slot_b, SLOT_SIZE);
		memcpy(want_img + audit.env_off, bk + audit.env_off, audit.env_size);
		free(bk);
	}

	/* Hard immutable-zone proof before self-audit or touching flash */
	if (memcmp(cur_img, want_img, target.erasesize) != 0) {
		fprintf(stderr, "INTERNAL BUG: Block 0 [0..0x%x) modified — aborting!\n",
			target.erasesize);
		free_audit_env(&audit);
		goto fail;
	}
	if (use_bz_hook && audit.bz.str_blk < BZ_SIG_TAIL_END &&
	    memcmp(cur_img + audit.bz.str_blk, want_img + audit.bz.str_blk,
		   BZ_SIG_TAIL_END - audit.bz.str_blk) != 0) {
		fprintf(stderr, "INTERNAL BUG: Stage-1 signature tail [0x%x..0x%x) modified — aborting!\n",
			audit.bz.str_blk, BZ_SIG_TAIL_END);
		free_audit_env(&audit);
		goto fail;
	}

	/* Self-audit the constructed target image before writing a single byte */
	struct boot_audit verify_audit;
	if (audit_boot_image(want_img, target.size, &opt, &verify_audit) != 0) {
		fprintf(stderr, "FAIL-CLOSED: Constructed target image failed self-audit!\n");
		free_audit_env(&audit);
		goto fail;
	}
	if (use_bz_hook) {
		bool expect_patched = (opt.action == ACT_FLASH || opt.action == ACT_EXPORT_STITCHED);
		if (!verify_audit.bz.supported ||
		    (expect_patched && !verify_audit.bz.already_patched) ||
		    (opt.action == ACT_UNINSTALL && verify_audit.bz.already_patched)) {
			fprintf(stderr, "FAIL-CLOSED: Post-construction bootzpon hook invariant failed!\n");
			free_audit_env(&verify_audit);
			free_audit_env(&audit);
			goto fail;
		}
	}
	free_audit_env(&verify_audit);

	char want_sha[65];
	sha256_hex(want_img, target.size, want_sha);

	if (opt.action == ACT_EXPORT_STITCHED) {
		int r = write_and_verify_file(opt.export_path, want_img, target.size);
		free_audit_env(&audit);
		if (r != 0) {
			fprintf(stderr, "ERROR: Failed to write stitched image '%s': %s\n",
				opt.export_path, strerror(-r));
			goto fail;
		}
		printf("\n[OK] Exported verified %u KiB stitched image: %s\n",
		       target.size / 1024U, opt.export_path);
		printf("New SHA256 : %s\n", want_sha);
		free(ext_uimg);
		free(cur_img);
		free(want_img);
		return 0;
	}

	/* Write actions require writable MTD (or --sim-file) */
	if (!target.writable) {
		print_ro_guidance(&target, argv[0]);
		free_audit_env(&audit);
		goto fail;
	}

	/* Mandatory verified backup before flashing (real MTD only, unless --no-backup) */
	char auto_bk_path[PATH_MAX];
	if (!target.is_sim && opt.action == ACT_FLASH && !opt.no_backup) {
		const char *bk_dst = opt.backup_path;
		if (!bk_dst) {
			snprintf(auto_bk_path, sizeof(auto_bk_path),
				 "/tmp/zwrt-boot-backup-%s-%ld.bin",
				 ZWRT_INST_BOARD, (long)time(NULL));
			bk_dst = auto_bk_path;
		}
		printf("\n[1/4] Writing & verifying full boot backup -> %s ...\n", bk_dst);
		int br = write_and_verify_file(bk_dst, cur_img, target.size);
		if (br != 0) {
			fprintf(stderr, "FAIL-CLOSED: Backup write/verify failed (%s) — "
					"aborted before touching NAND!\n", strerror(-br));
			free_audit_env(&audit);
			goto fail;
		}
		printf("  [OK] Backup verified (%u KiB, sha256=%.16s...)\n",
		       target.size / 1024U, cur_sha);
	}

	uint32_t eb = target.erasesize;
	uint32_t env_prog_len = (audit.env_size + eb - 1U) & ~(eb - 1U);
	struct write_fence fence = {
		.erasesize = eb,
		.slot_a = audit.prof->slot_a,
		.slot_b = audit.prof->slot_b,
		.env_off = audit.env_off,
		.env_size = env_prog_len,
		.cfg_off = audit.prof->cfg_pool_off,
		.cfg_size = audit.prof->cfg_pool_size,
		.allow_bz_hook = use_bz_hook,
		.bz_str_blk = use_bz_hook ? audit.bz.str_blk : 0U,
		.bz_ptr_blk = use_bz_hook ? audit.bz.ptr_blk : 0U,
	};

	int wfd = -1;
	if (!target.is_sim) {
		wfd = open(target.dev_path, O_RDWR | O_SYNC);
		if (wfd < 0) {
			fprintf(stderr, "ERROR: Failed to open %s O_RDWR: %s\n",
				target.dev_path, strerror(errno));
			free_audit_env(&audit);
			goto fail;
		}
	}

	bool slot_alias = (audit.prof->slot_a == audit.prof->slot_b);
	const char *prog_order;

	if (opt.action == ACT_UNINSTALL || opt.action == ACT_ROLLBACK) {
		if (use_bz_hook)
			prog_order = slot_alias ? "S2 Ptr -> S2 Str -> Env -> Slot Tail"
						: "S2 Ptr -> S2 Str -> Env -> Slot B -> Slot A";
		else
			prog_order = slot_alias ? "Env -> Slot Tail" : "Env -> Slot B -> Slot A";
	} else {
		if (use_bz_hook)
			prog_order = slot_alias ? "Slot Tail -> Env -> S2 Str -> S2 Ptr"
						: "Slot B -> Slot A -> Env -> S2 Str -> S2 Ptr";
		else
			prog_order = slot_alias ? "Slot Tail -> Env" : "Slot B -> Slot A -> Env";
	}
	printf("\n[2/4] Programming in power-fail-safe order (%s)...\n", prog_order);
	set_flash_signal_shield(true);
	int pr = 0;
	if (opt.action == ACT_UNINSTALL || opt.action == ACT_ROLLBACK) {
		/* Restore Stage-2 hook blocks & Env first so stock bootzpon/bootcmd is active
		 * before clearing/reverting Slot A & Slot B. */
		if (use_bz_hook)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.bz.ptr_blk, eb, "S2-Ptr");
		if (pr == 0 && use_bz_hook)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.bz.str_blk, eb, "S2-Str");
		if (pr == 0)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.env_off, env_prog_len, "Env");
		if (pr == 0 && slot_alias)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.prof->slot_a, SLOT_SIZE, "Slot Tail");
		if (pr == 0 && !slot_alias)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.prof->slot_b, SLOT_SIZE, "Slot B");
		if (pr == 0 && !slot_alias)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.prof->slot_a, SLOT_SIZE, "Slot A");
	} else {
		/* For install/upgrade: Slot B -> Slot A -> Env [-> S2 Str -> S2 Ptr]
		 * so power loss before S2 hook leaves stock boot untouched, and once
		 * S2-Str flips, `run o;bootzpon` immediately boots Slot A/B.
		 * Tail-slot profiles alias A and B to one erase-aligned region. */
		if (slot_alias)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.prof->slot_a, SLOT_SIZE, "Slot Tail");
		else
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.prof->slot_b, SLOT_SIZE, "Slot B");
		if (pr == 0 && !slot_alias)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.prof->slot_a, SLOT_SIZE, "Slot A");
		if (pr == 0)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.env_off, env_prog_len, "Env");
		if (pr == 0 && use_bz_hook)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.bz.str_blk, eb, "S2-Str");
		if (pr == 0 && use_bz_hook)
			pr = program_region_checked(wfd, &target, &fence, cur_img, want_img,
						    audit.bz.ptr_blk, eb, "S2-Ptr");
	}
	set_flash_signal_shield(false);
	if (wfd >= 0)
		close(wfd);
	if (pr != 0) {
		fprintf(stderr, "ERROR: Programming aborted with err=%d\n", pr);
		free_audit_env(&audit);
		goto fail;
	}

	printf("\n[3/4] Full-partition read-back verification...\n");
	if (target.is_sim) {
		if (memcmp(cur_img, want_img, target.size) != 0) {
			fprintf(stderr, "ERROR: Simulation memory verify mismatch!\n");
			free_audit_env(&audit);
			goto fail;
		}
		if (opt.sim_out) {
			int sr = write_and_verify_file(opt.sim_out, cur_img, target.size);
			if (sr != 0) {
				fprintf(stderr, "ERROR: Failed to write --sim-out '%s': %s\n",
					opt.sim_out, strerror(-sr));
				free_audit_env(&audit);
				goto fail;
			}
			printf("  [OK] Wrote simulated output -> %s\n", opt.sim_out);
		}
	} else {
		uint8_t *final_rb = malloc(target.size);
		if (!final_rb) {
			free_audit_env(&audit);
			goto fail;
		}
		int vfd = open(target.dev_path, O_RDONLY);
		int vr = (vfd >= 0) ? read_full_fd(vfd, final_rb, target.size) : -errno;
		if (vfd >= 0)
			close(vfd);
		bool ok = (vr == 0 && memcmp(final_rb, want_img, target.size) == 0);
		free(final_rb);
		if (!ok) {
			fprintf(stderr, "CRITICAL: Final full-partition read-back MISMATCH!\n");
			free_audit_env(&audit);
			goto fail;
		}
	}
	printf("  [OK] 100%% byte-for-byte verified (%u KiB, sha256=%s)\n",
	       target.size / 1024U, want_sha);

	printf("\n[4/4] DONE! ");
	if (opt.action == ACT_FLASH) {
		if (use_bz_hook) {
			printf("ZWRT U-Boot + 22B bootzpon hook + env (ub_a/ub_b/o/bootdelay=3) installed!\n");
			printf("      Next reboot boots directly into ZWRT U-Boot (WebUI: http://%u.%u.%u.%u).\n",
			       umeta.ip[0], umeta.ip[1], umeta.ip[2], umeta.ip[3]);
		} else {
			printf("ZWRT U-Boot installed safely (recovery WebUI: http://%u.%u.%u.%u).\n",
			       umeta.ip[0], umeta.ip[1], umeta.ip[2], umeta.ip[3]);
		}
	} else if (opt.action == ACT_UNINSTALL) {
		printf("ZWRT U-Boot uninstalled and original %s restored.\n",
		       use_bz_hook ? "Stage-2 bootzpon + env" : "bootcmd");
	} else if (opt.action == ACT_ROLLBACK) {
		printf("Rollback completed cleanly.\n");
	}

	free_audit_env(&audit);
	free(ext_uimg);
	free(cur_img);
	free(want_img);

	if (opt.do_reboot && !target.is_sim) {
#ifdef __linux__
		printf("Syncing filesystems and rebooting...\n");
		sync();
		sleep(1);
		reboot(RB_AUTOBOOT);
#endif
	}
	return 0;

fail:
	free(ext_uimg);
	free(cur_img);
	free(want_img);
	return 1;
}
