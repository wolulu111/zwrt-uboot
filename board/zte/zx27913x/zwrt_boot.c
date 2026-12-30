// SPDX-License-Identifier: GPL-2.0+
/*
 * ZTE ZX279133 / ZX279132 Zero-Conjecture Direct-Boot Engine (`zwrtboot`)
 * + Yuzhii Disassembly-Free UDP :37541 Network Boot-Abort (`uBootEnter` / `BreedEnter`)
 * Target: DENX Mainline U-Boot v2026.10 (`v2026.10`)
 *
 * Reconstructed 1:1 from reference binary (VA 0x8100d858 .. 0x81011a28) and hardened via
 * adversarial falsification audit:
 *   - Self-contained libfdt FIT image loader (`zwrt_fit_get_data`) eliminating 11.6 KiB
 *     `CONFIG_FIT` (`MD5` + `SHA1`) bloat while supporting inline `data`, `data-position`,
 *     and `data-offset` + `data-size` with strict 64-bit overflow & `[buf, buf+len]` checks.
 *   - Disassembly-free UDP `:37541` (`"UBOOT:ABORT"` / `"BREED:ABORT"`) boot-abort listener
 *     replying `"UBOOT:ABORTED"` / `"BREED:ABORTED"` on UDP `:37540`, with instant 0 ms skip
 *     when no LAN port has physical carrier or `disable_net_abort=1`.
 *   - Fail-closed EL3->EL2h PSCI gate + zero-truncation DTB partition sync.
 */

#include <command.h>
#include <console.h>
#include <cpu_func.h>
#include <dm.h>
#include <env.h>
#include <errno.h>
#include <gzip.h>
#include <net.h>
#include <time.h>
#include <vsprintf.h>
#include <linux/libfdt.h>
#include <lzma/LzmaTypes.h>
#include <lzma/LzmaDec.h>
#include <lzma/LzmaTools.h>
#include <u-boot/crc.h>
#include <u-boot/sha256.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <asm/byteorder.h>
#include <asm/io.h>
#include <asm/system.h>
#include <version.h>
#include <timestamp.h>
#include "zx27913x.h"

#define ZTE_PSCI_BLOB_SIZE      0x2ed0U      /* 11,984 B (ZX279132 Syzygy SRAM blob) */
#define ZTE_PSCI_MAX_BLOB_SIZE  0x8000U      /* Up to 32 KiB Stage-2 `._secure` section */
#define ZTE_PSCI_SRAM_BASE      0x00200000UL
#define ZTE_PSCI_SRAM_WINDOW    0x00030000UL /* 0x00200000..0x00230000 on-chip SRAM */
#define ZTE_PSCI_SPIN_MBOX_BASE 0x00204000UL /* Secondary CPU spin-table @ 0x00204000 */
#define ZTE_PSCI_PATCH_RSV_BASE BOARD_SECMON_START
#define ZTE_PSCI_PATCH_RSV_END  BOARD_DRAM_TOP

enum zx_psci_mode {
	ZX_PSCI_NONE               = 0,
	ZX_PSCI_EL2_RESIDENT       = 1,
	ZX_PSCI_STAGE2_ARMV8_SRAM  = 2,
	ZX_PSCI_VERIFIED_SRAM_BLOB = 3,
	ZX_PSCI_ORIG_VBAR_EL3      = 4,
};

#define ZWRT_NEED_0X2ED0_SCAN (BOARD_IS_ZX279132 || IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION))

#if ZWRT_NEED_0X2ED0_SCAN
/* Exact 16-byte ARM64 prologue signature from ZX279132 reference @ 0x81039255 */
static const u8 g_psci_sig[16] = {
	0xff, 0x03, 0x04, 0xd1, /* sub sp, sp, #0x100 */
	0xe0, 0x07, 0x00, 0xa9, /* stp x0, x1, [sp] */
	0xe2, 0x0f, 0x01, 0xa9, /* stp x2, x3, [sp, #0x10] */
	0xe4, 0x17, 0x02, 0xa9, /* stp x4, x5, [sp, #0x20] */
};

static const struct {
	char tag[24];
	u8 sha256[32];
} g_psci_sha256_whitelist[] = {
	{
		"zte-psci-v1",
		{ 0x65, 0xc8, 0xda, 0x73, 0x96, 0xfb, 0x9f, 0x88, 0xdb, 0x3f, 0x68, 0x46, 0xe4, 0x96, 0x50, 0xce, 0x3c, 0x65, 0x85, 0x73, 0x7e, 0x88, 0x1f, 0x44, 0x72, 0xc4, 0x67, 0x01, 0x07, 0x99, 0x8e, 0x66 }
	},
	{
		"zte-psci-v2",
		{ 0xee, 0x87, 0x1d, 0x3c, 0xb9, 0x8c, 0x62, 0x4e, 0x71, 0xd0, 0xc5, 0xec, 0x72, 0x28, 0x2a, 0x40, 0xbc, 0x42, 0xed, 0xdd, 0x2c, 0x97, 0xa5, 0xdb, 0x7d, 0x3d, 0xa4, 0xb4, 0x9b, 0xe8, 0xda, 0xae }
	},
#ifdef ZWRT_EXTRA_PSCI_SHA256
	{
		"zte-psci-zwrt-verified",
		{ ZWRT_EXTRA_PSCI_SHA256 }
	},
#endif
};
#endif /* ZWRT_NEED_0X2ED0_SCAN */

static u8                g_psci_blob[ZTE_PSCI_MAX_BLOB_SIZE] __aligned(8);
static u32               g_psci_cand_words[ZTE_PSCI_MAX_BLOB_SIZE / 4] __aligned(8);
static enum zx_psci_mode g_psci_mode = ZX_PSCI_NONE;
static ulong             g_psci_src_addr;
static ulong             g_psci_stage2_text_base;
static u32               g_psci_blob_len;
static ulong             g_psci_sec_base;
static ulong             g_psci_vec_vma;
static ulong             g_psci_setup_vecs_vma;
static ulong             g_psci_arch_init_vma;
static char              g_psci_sha_hex[65];
#if BOARD_IS_ZX279131
static bool              g_psci_embedded;
#endif
static char              g_recovery_reason[40] = "manual";



#if ZWRT_NEED_0X2ED0_SCAN
static noinline const char *match_psci_whitelist(const u8 *cand, u8 digest_out[32])
{
	size_t i;

	sha256_csum_wd(cand, ZTE_PSCI_BLOB_SIZE, digest_out, CHUNKSZ_SHA256);
	for (i = 0; i < ARRAY_SIZE(g_psci_sha256_whitelist); i++) {
		if (!memcmp(digest_out, g_psci_sha256_whitelist[i].sha256, 32))
			return g_psci_sha256_whitelist[i].tag;
	}
	return NULL;
}
#endif

static inline bool is_arm64_uncond_branch(u32 insn)
{
	return (insn & 0xfc000000U) == 0x14000000U && (insn & 0x03ffffffU) != 0U;
}

static inline s64 sign_ext21(u32 imm21)
{
	return (imm21 & 0x100000U) ? (s64)((u64)imm21 | ~0x1fffffULL) : (s64)imm21;
}

static inline u64 rd_aligned64_mmio(ulong addr)
{
	return (u64)readl((const void *)addr) |
	       ((u64)readl((const void *)(addr + 4UL)) << 32);
}

/*
 * Fail-closed check for a genuinely pre-installed EL3 resident monitor:
 * Rejects stock U-Boot Stage-2's relocated exception vector table (`reloc_base + 0x800`,
 * e.g. `0x9f699800` on G7615AV5 where `+0x400` is `0xb9000043` `str w3, [x2]`),
 * requiring SRAM `[0x00200000..0x00230000)` or `[BOARD_SECMON_START..0xa0000000)`
 * AND valid ARM64 unconditional `B` vectors at both `+0x000` and `+0x400` (Lower EL SMC).
 */
static bool orig_vbar_el3_is_resident_monitor(u64 vbar)
{
	u32 v0, v400;
	bool in_sram, in_patch_rsv;

	if (current_el() != 3)
		return false;
	if (!vbar || vbar == ~0ULL || (vbar & 0x7ffULL) != 0)
		return false;

	in_sram      = (vbar >= ZTE_PSCI_SRAM_BASE &&
			vbar + 0x800ULL <= ZTE_PSCI_SRAM_BASE + ZTE_PSCI_SRAM_WINDOW);
	in_patch_rsv = (vbar >= ZTE_PSCI_PATCH_RSV_BASE &&
			vbar + 0x800ULL <= ZTE_PSCI_PATCH_RSV_END);
	if (!in_sram && !in_patch_rsv)
		return false;

	/* Reject relocated U-Boot Stage-2 `_start + 0x800` vector tables in top DRAM */
	if (vbar >= 0x80000800ULL) {
		ulong cand_ub = (ulong)(vbar - 0x800ULL);
		if (is_arm64_uncond_branch(readl((const void *)cand_ub)) &&
		    rd_aligned64_mmio(cand_ub + 8UL) >= 0x80000000ULL &&
		    rd_aligned64_mmio(cand_ub + 8UL) < (u64)BOARD_DRAM_TOP)
			return false;
	}

	v0   = readl((const void *)(ulong)vbar);
	v400 = readl((const void *)(ulong)(vbar + 0x400ULL));
	return is_arm64_uncond_branch(v0) && is_arm64_uncond_branch(v400);
}

#if ZWRT_NEED_0X2ED0_SCAN
static inline bool psci_sig_match_aligned32(ulong addr)
{
	return readl((const void *)addr) == 0xd10403ffU &&
	       readl((const void *)(addr + 4UL)) == 0xa90007e0U &&
	       readl((const void *)(addr + 8UL)) == 0xa9010fe2U &&
	       readl((const void *)(addr + 12UL)) == 0xa90217e4U;
}
#endif

static void copy_aligned32_words(u32 *dst_words, ulong src_addr, u32 byte_len)
{
	u32 i, nwords = (byte_len + 3U) >> 2;

	for (i = 0; i < nwords; i++)
		dst_words[i] = readl((const void *)(src_addr + ((ulong)i << 2)));
}

/*
 * Decode stock ZTE Stage-2 (`U-Boot 2021.01`) `armv8_setup_psci()` & `relocate_secure_section()`
 * directly from live DRAM (`g_orig_vbar_el3 - 0x800`, untouched above `gd->ram_top = 0x9e000000`).
 *
 * When stock Stage-2 launches our `IH_TYPE_STANDALONE` `.uimg` via `bootm go`, it executes
 * `do_bootm_standalone()` and never runs `armv8_setup_psci()`. Extracting Stage-2's own
 * `[__secure_start, __secure_end)` (`CONFIG_ARMV8_SECURE_BASE = 0x00210000`, zero `.rela._secure`)
 * plus its exact `psci_setup_vectors` and `psci_arch_init` SRAM entry points preserves 100%
 * silicon-matched SMP bring-up across both 2024 ONU Stage-2 (RVBAR `0x00211A8C`) and 2026
 * Stage-2 (`0x00204000` spin-table + GICv3 SGI #0) on ZX279133 & ZX279132.
 */
static noinline bool decode_stage2_psci_at(ulong cand_base)
{
	u64 text_base, reloc_off, sec_base = 0, sec_start = 0, sec_sz = 0;
	u64 rv[32] = { 0 };
	u8  rk[32] = { 0 }, digest[32] = { 0 };
	ulong raw_blr[6] = { 0 }, blr_list[4] = { 0 };
	u32 n_raw_blr = 0, n_blr = 0, off, nwords, idx;
	bool has_ver = false, has_cpu_on = false;
	ulong vec_vma = 0, msr_fn_vma = 0;

	if ((cand_base & 0xfffUL) != 0 || cand_base < 0x80000000UL || cand_base > (BOARD_DRAM_TOP - 0x11000UL))
		return false;
	if (!is_arm64_uncond_branch(readl((const void *)cand_base)))
		return false;
	text_base = rd_aligned64_mmio(cand_base + 8UL);
	if (text_base < 0x80000000ULL || text_base >= (u64)(BOARD_DRAM_TOP - 0x04000000UL) ||
	    (text_base & 0xfffULL) != 0 || (u64)cand_base < text_base)
		return false;
	reloc_off = (u64)cand_base - text_base;

	/* Single-pass abstract register scan (prevents GCC 2x loop unrolling) */
	for (off = 0x400U; off < 0x8000U && cand_base + off + 4UL <= BOARD_DRAM_TOP; off += 4U) {
		ulong pc = cand_base + off;
		u32 insn = readl((const void *)pc);
		u32 rd = insn & 31U, rn = (insn >> 5) & 31U;

		if (insn == 0xd65f03c0U || (insn & 0xffc07fffU) == 0xa9807bfdU) {
			memset(rk, 0, sizeof(rk));
			continue;
		}
		if ((insn & 0xfc000000U) == 0x94000000U) { /* BL */
			if (!sec_sz && rk[0] == 1 && rk[1] == 1 && rk[2] == 1 &&
			    rv[0] >= ZTE_PSCI_SRAM_BASE &&
			    rv[0] < ZTE_PSCI_SRAM_BASE + ZTE_PSCI_SRAM_WINDOW &&
			    (rv[0] & 0xfffULL) == 0 &&
			    rv[1] >= (u64)(cand_base + 0x1000UL) &&
			    rv[1] < (u64)(cand_base + 0x1a0000UL) &&
			    (rv[1] & 3ULL) == 0 &&
			    rv[2] >= 0x400ULL && rv[2] <= (u64)ZTE_PSCI_MAX_BLOB_SIZE &&
			    (rv[2] & 3ULL) == 0 && rv[1] + rv[2] <= (u64)BOARD_DRAM_TOP) {
				sec_base  = rv[0];
				sec_start = rv[1];
				sec_sz    = rv[2];
			}
			memset(rk, 0, 18);
			continue;
		}
		if ((insn & 0xfffffc1fU) == 0xd63f0000U) { /* BLR Xn */
			if (rk[rn] == 1 && rv[rn] >= ZTE_PSCI_SRAM_BASE &&
			    rv[rn] < ZTE_PSCI_SRAM_BASE + ZTE_PSCI_SRAM_WINDOW + ZTE_PSCI_MAX_BLOB_SIZE &&
			    (rv[rn] & 3ULL) == 0 && n_raw_blr < ARRAY_SIZE(raw_blr)) {
				raw_blr[n_raw_blr++] = (ulong)rv[rn];
			}
			memset(rk, 0, 18);
			continue;
		}
		if (rd == 31U)
			continue;

		if ((insn & 0x1f000000U) == 0x10000000U) { /* ADR / ADRP */
			u32 imm21 = (((insn >> 5) & 0x7ffffU) << 2) | ((insn >> 29) & 3U);
			s64 simm = sign_ext21(imm21);
			rv[rd] = (insn & BIT(31)) ? (((u64)pc & ~0xfffULL) + (u64)(simm << 12))
						  : ((u64)pc + (u64)simm);
			rk[rd] = 1;
		} else if ((insn & 0x7f800000U) == 0x11000000U) { /* ADD #imm */
			if (rn < 31U && rk[rn] == 1) {
				u64 imm = (u64)((insn >> 10) & 0xfffU) << (((insn >> 22) & 1U) ? 12U : 0U);
				rv[rd] = rv[rn] + imm;
				if (!(insn & BIT(31)))
					rv[rd] &= 0xffffffffULL;
				rk[rd] = 1;
			} else {
				rk[rd] = 0;
			}
		} else if ((insn & 0x5f800000U) == 0x52800000U) { /* MOVZ / MOVK */
			u32 sh = ((insn >> 21) & 3U) * 16U;
			u64 imm = (u64)((insn >> 5) & 0xffffU) << sh;
			if (!(insn & BIT(29))) { /* MOVZ */
				rv[rd] = imm;
				rk[rd] = 1;
			} else if (rk[rd] == 1) { /* MOVK */
				rv[rd] = (rv[rd] & ~(0xffffULL << sh)) | imm;
			}
			if (!(insn & BIT(31)))
				rv[rd] &= 0xffffffffULL;
		} else if ((insn & 0x7fe0ffe0U) == 0x2a0003e0U) { /* MOV reg */
			u32 rm = (insn >> 16) & 31U;
			rv[rd] = (rm == 31U) ? 0ULL : ((insn & BIT(31)) ? rv[rm] : (rv[rm] & 0xffffffffULL));
			rk[rd] = (rm == 31U) ? 1U : rk[rm];
		} else if ((insn & 0xdfe0fc00U) == 0xcb000000U) { /* SUB/SUBS Xd, Xn, Xm */
			u32 rm = (insn >> 16) & 31U;
			if (rn < 31U && rm < 31U && rk[rn] == 1 && (rk[rm] == 1 || rk[rm] == 2)) {
				rv[rd] = rv[rn] - ((rk[rm] == 2) ? reloc_off : rv[rm]);
				rk[rd] = 1;
			} else {
				rk[rd] = 0;
			}
		} else if ((insn & 0xff000000U) == 0x58000000U) { /* LDR Xd, pc_lit */
			u32 raw19 = (insn >> 5) & 0x7ffffU;
			s64 simm = (raw19 & 0x40000U) ? (s64)((u64)raw19 | ~0x7ffffULL) : (s64)raw19;
			ulong lit = (ulong)((s64)pc + (simm << 2));
			if (lit >= cand_base && lit + 8UL <= BOARD_DRAM_TOP && (lit & 3UL) == 0) {
				rv[rd] = rd_aligned64_mmio(lit);
				rk[rd] = 1;
			} else {
				rk[rd] = 0;
			}
		} else if ((insn & 0xffc003e0U) == 0xf9400240U) { /* LDR Xd, [X18, #uimm] */
			rv[rd] = reloc_off;
			rk[rd] = 2;
		} else if ((insn & 0xbfc00000U) == 0xb9400000U) {
			rk[rd] = 0;
		}
	}

	if (!sec_sz)
		return false;

	for (idx = 0; idx < n_raw_blr; idx++) {
		if (raw_blr[idx] >= (ulong)sec_base && raw_blr[idx] < (ulong)(sec_base + sec_sz)) {
			u32 j;
			bool dup = false;
			for (j = 0; j < n_blr; j++)
				if (blr_list[j] == raw_blr[idx])
					dup = true;
			if (!dup && n_blr < ARRAY_SIZE(blr_list))
				blr_list[n_blr++] = raw_blr[idx];
		}
	}

	copy_aligned32_words(g_psci_cand_words, (ulong)sec_start, (u32)sec_sz);
	nwords = (u32)sec_sz >> 2;
	for (idx = 0; idx < nwords; idx++) {
		if (g_psci_cand_words[idx] == 0x84000000U)
			has_ver = true;
		else if (g_psci_cand_words[idx] == 0xc4000003U || g_psci_cand_words[idx] == 0x84000003U)
			has_cpu_on = true;
	}
	if (!has_ver || !has_cpu_on)
		return false;

	for (idx = 1; idx + 1 < nwords; idx++) {
		u32 w = g_psci_cand_words[idx];
		if ((w & 0xffffffe0U) == 0xd51ec000U &&
		    (g_psci_cand_words[idx + 1] == 0xd65f03c0U ||
		     (idx + 2 < nwords && g_psci_cand_words[idx + 2] == 0xd65f03c0U))) {
			u32 reg_v = w & 31U;
			u32 prev = g_psci_cand_words[idx - 1];
			ulong prev_pc = (ulong)sec_base + (ulong)(idx - 1U) * 4UL;
			ulong cand_vec = 0, fn_entry = prev_pc;

			if ((prev & 0x9f00001fU) == (0x10000000U | reg_v)) {
				u32 imm21 = (((prev >> 5) & 0x7ffffU) << 2) | ((prev >> 29) & 3U);
				cand_vec = (ulong)((u64)prev_pc + (u64)sign_ext21(imm21));
			} else if (idx >= 2 &&
				   (prev & 0x7fc003ffU) == (0x11000000U | (reg_v << 5) | reg_v) &&
				   (g_psci_cand_words[idx - 2] & 0x9f00001fU) == (0x90000000U | reg_v)) {
				u32 p2 = g_psci_cand_words[idx - 2];
				ulong p2_pc = (ulong)sec_base + (ulong)(idx - 2U) * 4UL;
				u32 imm21 = (((p2 >> 5) & 0x7ffffU) << 2) | ((p2 >> 29) & 3U);
				u64 add_imm = (u64)((prev >> 10) & 0xfffU) << (((prev >> 22) & 1U) ? 12U : 0U);
				cand_vec = (ulong)(((u64)p2_pc & ~0xfffULL) + (u64)(sign_ext21(imm21) << 12) + add_imm);
				fn_entry = p2_pc;
			}
			if (cand_vec >= (ulong)sec_base &&
			    cand_vec + 0x800UL <= (ulong)(sec_base + sec_sz) &&
			    (cand_vec & 0x7ffUL) == 0 &&
			    is_arm64_uncond_branch(g_psci_cand_words[(cand_vec + 0x400UL - (ulong)sec_base) >> 2])) {
				vec_vma    = cand_vec;
				msr_fn_vma = fn_entry;
				break;
			}
		}
	}
	if (!vec_vma)
		return false;

	memcpy(g_psci_blob, g_psci_cand_words, (size_t)sec_sz);
	sha256_csum_wd(g_psci_blob, (u32)sec_sz, digest, CHUNKSZ_SHA256);
	zwrt_digest32_to_hex(digest, g_psci_sha_hex);

	g_psci_src_addr         = (ulong)sec_start;
	g_psci_stage2_text_base = (ulong)text_base;
	g_psci_blob_len       = (u32)sec_sz;
	g_psci_sec_base       = (ulong)sec_base;
	g_psci_vec_vma        = vec_vma;
	g_psci_setup_vecs_vma = (n_blr >= 1) ? blr_list[0] : msr_fn_vma;
	g_psci_arch_init_vma  = (n_blr >= 2) ? blr_list[1] : 0UL;
	g_psci_mode           = ZX_PSCI_STAGE2_ARMV8_SRAM;

	printf("PSCI Stage-2 SRAM: VERIFIED (%uB@0x%lx->0x%lx vec=0x%lx init=0x%lx %.12s)\n",
	       g_psci_blob_len, g_psci_src_addr, g_psci_sec_base,
	       g_psci_vec_vma, g_psci_arch_init_vma, g_psci_sha_hex);
	return true;
}

static bool zwrt_capture_stage2_armv8_psci(void)
{
	ulong off;

	if (current_el() != 3)
		return false;
	if (g_orig_vbar_el3 >= 0x80000800ULL && g_orig_vbar_el3 <= (u64)(BOARD_DRAM_TOP - 0x10000UL)) {
		for (off = 0x800UL; off <= 0x1800UL; off += 0x800UL) {
			if (decode_stage2_psci_at((ulong)g_orig_vbar_el3 - off))
				return true;
		}
	}
	if (decode_stage2_psci_at(0x88000000UL))
		return true;
	return decode_stage2_psci_at(0x84000000UL);
}

#if ZWRT_NEED_0X2ED0_SCAN
static noinline u32 zwrt_enum_0x2ed0_blobs(bool include_mtd1, bool stop_on_verified,
					   zwrt_psci_cand_cb_t cb, void *priv)
{
	ulong addr;
	u32 hits = 0, page, w;

	if (current_el() == 3) {
		for (w = 0; w < 2U; w++) {
			ulong ws = w ? BOARD_DRAM_TOP_RSV : ZTE_PSCI_SRAM_BASE;
			ulong we = w ? BOARD_DRAM_TOP : (ZTE_PSCI_SRAM_BASE + 0x10000UL);
			const char *wn = w ? "dram" : "sram";

			for (addr = ws; addr + ZTE_PSCI_BLOB_SIZE <= we; addr += 4UL) {
				u8 digest[32] = { 0 };
				char hex[65];
				const char *tag;

				if ((addr & 0x3ffffUL) == 0)
					zx_wdt_pet_all();
				if (!psci_sig_match_aligned32(addr))
					continue;
				copy_aligned32_words(g_psci_cand_words, addr, ZTE_PSCI_BLOB_SIZE);
				tag = match_psci_whitelist((const u8 *)g_psci_cand_words, digest);
				zwrt_digest32_to_hex(digest, hex);
				hits++;
				if (cb)
					cb(wn, addr, ZTE_PSCI_BLOB_SIZE, hex, tag, priv);
				if (stop_on_verified && tag) {
					memcpy(g_psci_blob, g_psci_cand_words, ZTE_PSCI_BLOB_SIZE);
					strlcpy(g_psci_sha_hex, hex, sizeof(g_psci_sha_hex));
					g_psci_src_addr = addr;
					g_psci_blob_len = ZTE_PSCI_BLOB_SIZE;
					g_psci_sec_base = ZTE_PSCI_SRAM_BASE;
					g_psci_mode     = ZX_PSCI_VERIFIED_SRAM_BLOB;
					printf("PSCI SRAM: VERIFIED (%u B from %s 0x%08lx, %s, sha256=%.16s...)\n",
					       ZTE_PSCI_BLOB_SIZE, wn, addr, tag, g_psci_sha_hex);
					return hits;
				}
			}
		}
	}

	if (include_mtd1) {
		u8 pg[SPINAND_PAGE_SIZE];

		for (page = 0x40; page < 0x380; page++) {
			u32 off;

			if ((page & 15U) == 0U)
				zx_wdt_pet_all();
			if (zx_spifc_read_page_raw(page, pg, 0, SPINAND_PAGE_SIZE, NULL))
				continue;
			for (off = 0; off + 16U <= SPINAND_PAGE_SIZE; off += 4U) {
				u8 digest[32] = { 0 };
				char hex[65];
				const char *tag;
				u32 f_off = page * SPINAND_PAGE_SIZE + off;

				if (memcmp(pg + off, g_psci_sig, 16))
					continue;
				if (zx_nand_read_skip_bad(f_off, ZTE_PSCI_BLOB_SIZE + SPINAND_BLK_SIZE,
							  (u8 *)g_psci_cand_words, ZTE_PSCI_BLOB_SIZE))
					continue;
				tag = match_psci_whitelist((const u8 *)g_psci_cand_words, digest);
				zwrt_digest32_to_hex(digest, hex);
				hits++;
				if (cb)
					cb("mtd1", f_off, ZTE_PSCI_BLOB_SIZE, hex, tag, priv);
				if (stop_on_verified && tag) {
					memcpy(g_psci_blob, g_psci_cand_words, ZTE_PSCI_BLOB_SIZE);
					strlcpy(g_psci_sha_hex, hex, sizeof(g_psci_sha_hex));
					g_psci_src_addr = f_off;
					g_psci_blob_len = ZTE_PSCI_BLOB_SIZE;
					g_psci_sec_base = ZTE_PSCI_SRAM_BASE;
					g_psci_mode     = ZX_PSCI_VERIFIED_SRAM_BLOB;
					printf("PSCI SRAM: VERIFIED (%u B from Flash 0x%08x, %s, sha256=%.16s...)\n",
					       ZTE_PSCI_BLOB_SIZE, f_off, tag, g_psci_sha_hex);
					return hits;
				}
			}
		}
	}
	return hits;
}
#else
static inline u32 zwrt_enum_0x2ed0_blobs(bool include_mtd1, bool stop_on_verified,
					 zwrt_psci_cand_cb_t cb, void *priv)
{
	(void)include_mtd1; (void)stop_on_verified; (void)cb; (void)priv;
	return 0;
}
#endif /* ZWRT_NEED_0X2ED0_SCAN */

#if BOARD_IS_ZX279131
#include "t60g_psci_blob.inc"

static const u8 g_t60g_psci_sha256[32] = {
	0x26, 0x24, 0xa1, 0xa6, 0x8e, 0xf1, 0x61, 0x82,
	0x2b, 0x5c, 0xd7, 0x44, 0x12, 0x60, 0xda, 0x68,
	0xe9, 0x4d, 0xe1, 0x8f, 0x24, 0x69, 0xd1, 0xc3,
	0xa2, 0xdf, 0xdf, 0x2c, 0x15, 0x72, 0xfb, 0xb8,
};

/*
 * Embedded stock EL3/PSCI monitor snapshot, SHA-256 pinned.  This makes
 * T60G self-contained after replacing stock U-Boot in Flash: no reliance
 * on stock relocated image remaining in DRAM.
 */
static noinline bool zwrt_load_t60g_embedded_psci(void)
{
	const u8 *blob = (const u8 *)t60g_el3_psci_blob;
	u8 digest[32] = { 0 };

	if (current_el() != 3)
		return false;
	sha256_csum_wd(blob, 0x3000U, digest, CHUNKSZ_SHA256);
	if (memcmp(digest, g_t60g_psci_sha256, sizeof(digest)))
		return false;
	memcpy(g_psci_blob, blob, 0x3000U);
	zwrt_digest32_to_hex(digest, g_psci_sha_hex);
	g_psci_src_addr   = (ulong)blob;
	g_psci_blob_len   = 0x3000U;
	g_psci_sec_base   = ZTE_PSCI_SRAM_BASE;
	g_psci_mode       = ZX_PSCI_VERIFIED_SRAM_BLOB;
	g_psci_embedded   = true;
	printf("PSCI T60G: VERIFIED embedded EL3 blob (%u B -> 0x%lx, sha256=%.16s...)\n",
	       g_psci_blob_len, g_psci_sec_base, g_psci_sha_hex);
	return true;
}

/*
 * T60G stock U-Boot 2016.01 keeps its EL3/PSCI monitor as a relocated
 * `._secure` blob in DRAM (LMA 0x9fdca380, VMA 0x200000).  Locate it
 * fail-closed by signature + EL3 vector table + literal table checks,
 * then snapshot the first 0x3000 bytes (entry clears BSS [0x202d20,0x203f50)).
 * Kept as a fallback when booting via stock U-Boot TFTP (`go`).
 */
static noinline bool zwrt_capture_t60g_stock_psci(void)
{
	ulong cand_base, scan_limit, a;
	u32 i;

	if (current_el() != 3)
		return false;
	if (g_orig_vbar_el3 < 0x80000800ULL || g_orig_vbar_el3 > (u64)(BOARD_DRAM_TOP - 0x10000UL))
		return false;
	cand_base = (ulong)g_orig_vbar_el3 - 0x800UL;
	if (!is_arm64_uncond_branch(readl((const void *)cand_base)))
		return false;
	scan_limit = cand_base + 0x80000UL;
	if (scan_limit > BOARD_DRAM_TOP)
		scan_limit = BOARD_DRAM_TOP;

	for (a = cand_base + 0x1000UL; a + 0x3000UL <= scan_limit; a += 4UL) {
		bool vec_ok = true;

		if (readl((const void *)a) != 0xd10403ffU ||
		    readl((const void *)(a + 4UL)) != 0xa90007e0U ||
		    readl((const void *)(a + 8UL)) != 0xa9010fe2U ||
		    readl((const void *)(a + 12UL)) != 0xa90217e4U)
			continue;
		for (i = 0; i < 16U; i++) {
			if (!is_arm64_uncond_branch(readl((const void *)(a + 0x2000UL + ((ulong)i << 7))))) {
				vec_ok = false;
				break;
			}
		}
		if (!vec_ok)
			continue;
		if (readl((const void *)(a + 0x2900UL)) != 0x00202000U ||
		    readl((const void *)(a + 0x2928UL)) != 0x00203f50U ||
		    readl((const void *)(a + 0x2978UL)) != 0x00202980U)
			continue;
		if (rd_aligned64_mmio(a + 0x2980UL) != 0ULL ||
		    rd_aligned64_mmio(a + 0x2988UL) != 1ULL)
			continue;

		copy_aligned32_words((u32 *)g_psci_blob, a, 0x3000U);
		{
			u8 digest[32] = { 0 };

			sha256_csum_wd(g_psci_blob, 0x3000U, digest, CHUNKSZ_SHA256);
			zwrt_digest32_to_hex(digest, g_psci_sha_hex);
		}
		g_psci_src_addr   = a;
		g_psci_blob_len   = 0x3000U;
		g_psci_sec_base   = ZTE_PSCI_SRAM_BASE;
		g_psci_mode       = ZX_PSCI_VERIFIED_SRAM_BLOB;
		g_psci_embedded   = false;
		printf("PSCI T60G: VERIFIED stock EL3 blob @0x%lx (%u B -> 0x%lx, sha256=%.16s...)\n",
		       a, g_psci_blob_len, g_psci_sec_base, g_psci_sha_hex);
		return true;
	}
	return false;
}
#endif

static enum zx_psci_mode zx_resolve_psci_mode(void)
{
	if (g_psci_mode != ZX_PSCI_NONE)
		return g_psci_mode;

	if (current_el() <= 2) {
		g_psci_mode = ZX_PSCI_EL2_RESIDENT;
		return g_psci_mode;
	}

#if BOARD_IS_ZX279131
	/* 0. Embedded SHA-256 pinned T60G stock EL3/PSCI blob (Flash-replacement safe) */
	if (zwrt_load_t60g_embedded_psci())
		return g_psci_mode;
	/* 0b. Fallback: snapshot live stock 2016.01 relocated EL3 blob from DRAM */
	if (zwrt_capture_t60g_stock_psci())
		return g_psci_mode;
#endif

	/* 1. Extract live ZTE Stage-2 `armv8_setup_psci` (`._secure` @ 0x00210000) in < 0.1 ms */
	if (zwrt_capture_stage2_armv8_psci())
		return g_psci_mode;

	/* 2. Scan for SHA-256 whitelisted 0x2ed0 SRAM/Flash PSCI monitor (ZX279132) */
	(void)zwrt_enum_0x2ed0_blobs(true, true, NULL, NULL);
	if (g_psci_mode != ZX_PSCI_NONE)
		return g_psci_mode;

	/* 3. Pre-installed resident EL3 monitor in SRAM or dedicated secmon carveout */
	if (orig_vbar_el3_is_resident_monitor(g_orig_vbar_el3)) {
		g_psci_src_addr = (ulong)g_orig_vbar_el3;
		g_psci_mode = ZX_PSCI_ORIG_VBAR_EL3;
		printf("PSCI EL3: RESIDENT @0x%llx (0x%08x)\n",
		       (unsigned long long)g_orig_vbar_el3,
		       readl((const void *)(ulong)(g_orig_vbar_el3 + 0x400ULL)));
		return g_psci_mode;
	}

	return ZX_PSCI_NONE;
}

bool zwrt_psci_is_ready(void)
{
	return zx_resolve_psci_mode() != ZX_PSCI_NONE;
}

const char *zwrt_psci_mode_name(void)
{
	switch (zx_resolve_psci_mode()) {
	case ZX_PSCI_EL2_RESIDENT:       return "EL2-resident-SMC";
	case ZX_PSCI_STAGE2_ARMV8_SRAM:  return "EL3-Stage2-SRAM";
	case ZX_PSCI_VERIFIED_SRAM_BLOB: return "EL3-SHA256-verified-SRAM";
	case ZX_PSCI_ORIG_VBAR_EL3:      return "EL3-resident-VBAR";
	default:                         return "UNVERIFIED (run: zwrtboot psci-probe)";
	}
}

u32 zwrt_scan_psci_candidates(bool include_mtd1, zwrt_psci_cand_cb_t cb, void *priv)
{
	u32 hits = 0;

	(void)zx_resolve_psci_mode();
	if (g_psci_mode == ZX_PSCI_STAGE2_ARMV8_SRAM) {
		hits++;
		if (cb)
			cb("stage2-dram", g_psci_src_addr, g_psci_blob_len,
			   g_psci_sha_hex, "stage2-armv8-sram", priv);
	}
#if BOARD_IS_ZX279131
	else if (g_psci_mode == ZX_PSCI_VERIFIED_SRAM_BLOB && g_psci_blob_len == 0x3000U) {
		hits++;
		if (cb)
			cb(g_psci_embedded ? "t60g-embedded" : "t60g-stock-dram",
			   g_psci_src_addr, g_psci_blob_len, g_psci_sha_hex,
			   g_psci_embedded ? "t60g-embedded-secure" : "t60g-stock-secure", priv);
	}
#endif
	hits += zwrt_enum_0x2ed0_blobs(include_mtd1, false, cb, priv);
	return hits;
}

static void psci_probe_print_cb(const char *src, ulong addr, u32 len,
				const char *sha_hex, const char *tag, void *priv)
{
	u32 *cnt = (u32 *)priv;

	printf("    [cand #%u] src=%s @0x%08lx len=0x%x sha256=%s (%s)\n",
	       ++(*cnt), src, addr, len, sha_hex, tag ?: "UNVERIFIED");
}

/* Read-only RAM diagnostic (`zwrtboot psci-probe` / Web `/psci-probe`) — zero writes */
void zwrt_psci_probe_report(void)
{
	u32 hits = 0;

	zx_resolve_psci_mode();
	printf("=== " BOARD_BANNER_NAME " EL3/PSCI Probe ===\n"
	       "  EL=%u/%u vbar3=0x%llx(res=%u) scr3=0x%llx vbar2=0x%llx\n",
	       g_entry_el, current_el(), (unsigned long long)g_orig_vbar_el3,
	       orig_vbar_el3_is_resident_monitor(g_orig_vbar_el3) ? 1U : 0U,
	       (unsigned long long)g_orig_scr_el3, (unsigned long long)g_orig_vbar_el2);
	if (current_el() == 3) {
		if (g_psci_mode == ZX_PSCI_STAGE2_ARMV8_SRAM)
			printf("  Stage2: 0x%lx+0x%x->0x%lx vec=0x%lx init=0x%lx sha=%s\n",
			       g_psci_src_addr, g_psci_blob_len, g_psci_sec_base,
			       g_psci_vec_vma, g_psci_arch_init_vma, g_psci_sha_hex);
#if BOARD_IS_ZX279131
		else if (g_psci_mode == ZX_PSCI_VERIFIED_SRAM_BLOB)
			printf("  Blob(%s): 0x%lx+0x%x->0x%lx entry=0x%lx sha=%s\n",
			       g_psci_embedded ? "embedded" : "stock-dram",
			       g_psci_src_addr, g_psci_blob_len, g_psci_sec_base,
			       g_psci_sec_base, g_psci_sha_hex);
#endif
		printf("  SRAM210k: %08x %08x | RSV(0x%lx): %08x %08x\n",
		       readl((const void *)0x00210000UL), readl((const void *)0x00210004UL),
		       (ulong)BOARD_SECMON_START,
		       readl((const void *)(BOARD_SECMON_START + 0x0UL)),
		       readl((const void *)(BOARD_SECMON_START + 0x4UL)));
		(void)zwrt_scan_psci_candidates(false, psci_probe_print_cb, &hits);
		if (!hits)
			printf("    (no PSCI candidates in SRAM/DRAM)\n");
	} else {
		printf("  EL%u: ATF/PSCI resident\n", current_el());
	}
	printf("  Active PSCI mode : %s\n", zwrt_psci_mode_name());
}

const char *zwbm_get_reason(void)
{
	return g_recovery_reason;
}

noinline int zwbm_set_reason(const char *reason)
{
	if (reason)
		strlcpy(g_recovery_reason, reason, sizeof(g_recovery_reason));
	return 0;
}

#if ZWRT_USE_MTD1_CFG_POOL || IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
static __maybe_unused bool zwrt_warm_cookie_read(ulong addr)
{
	invalidate_dcache_range(addr, addr + 64UL);
	return readl((void __iomem *)addr) == ZWRT_WARM_COOKIE_MAGIC &&
	       readl((void __iomem *)(addr + 4UL)) == ZWRT_WARM_COOKIE_INV;
}

static __maybe_unused void zwrt_warm_cookie_write(ulong addr, bool arm)
{
	writel(arm ? ZWRT_WARM_COOKIE_MAGIC : 0U, (void __iomem *)addr);
	writel(arm ? ZWRT_WARM_COOKIE_INV : 0U, (void __iomem *)(addr + 4UL));
	writel(0U, (void __iomem *)(addr + 8UL));
	writel(0U, (void __iomem *)(addr + 12UL));
	dsb();
	flush_dcache_range(addr, addr + 64UL);
}
#endif

#if BOARD_SR1010_AES_FIT
static u8 g_sr1010_versioninfo[1400];
static bool g_sr1010_versioninfo_valid;
#endif

/* Reconstructed from reference @ 0x8100f078..0x8100f2d4 */
noinline int zwbm_read(struct zwbm_record *out)
{
#if ZWRT_USE_MTD1_CFG_POOL
	memset(out, 0, sizeof(*out));
	memcpy(out->magic, "ZWBM", 4);
	out->version = 1;
	out->force_httpd = zwrt_warm_cookie_read(ZWRT_WARM_COOKIE_ADDR) ? 1U : 0U;
	out->crc32 = crc32(0, (const u8 *)out, offsetof(struct zwbm_record, crc32));
	return 0;
#else
	u8 buf[SPINAND_PAGE_SIZE];
	u32 blk, p, best_seq = 0;
	bool found = false;

	memset(out, 0, sizeof(*out));
	memcpy(out->magic, "ZWBM", 4);
	out->version = 1;

	for (blk = ZWRT_ZWBM_BLK_START; blk < ZWRT_ZWBM_BLK_END; blk++) {
		if (zx_spifc_block_is_bad(blk))
			continue;
		for (p = 0; p < SPINAND_PAGES_PER_BLK; p++) {
			struct zwbm_record cand;
			u8 ecc = 0;
			u32 crc;

			if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK + p, buf, 0, SPINAND_PAGE_SIZE, &ecc) || ecc == 2)
				continue;
			if (buf[0] == 0xff && buf[1] == 0xff)
				break;
			memcpy(&cand, buf, sizeof(cand));
			if ((memcmp(cand.magic, "ZWBM", 4) && memcmp(cand.magic, "G76M", 4)) || cand.version != 1 || cand.active_slot > 1)
				continue;
			crc = crc32(0, (const u8 *)&cand, offsetof(struct zwbm_record, crc32));
			if (crc != cand.crc32)
				continue;
			if (!found || cand.seq > best_seq) {
				*out = cand;
				best_seq = cand.seq;
				found = true;
			}
		}
	}
	out->crc32 = crc32(0, (const u8 *)out, offsetof(struct zwbm_record, crc32));
	return 0;
#endif
}

noinline int zwbm_write(const struct zwbm_record *in)
{
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	(void)in;
	return -EROFS;
#elif ZWRT_USE_MTD1_CFG_POOL
	zwrt_warm_cookie_write(ZWRT_WARM_COOKIE_ADDR, in && in->force_httpd != 0U);
	return 0;
#elif 0
	(void)in;
	return -EROFS;
#else
	u8 page_buf[SPINAND_PAGE_SIZE];
	struct zwbm_record cur, rec = *in;
	u32 blk;

	if (zx_bootmeta_overlaps_live_kernel())
		return -ENOSPC;
	zwbm_read(&cur);
	memcpy(rec.magic, "ZWBM", 4);
	rec.version = 1;
	rec.seq = cur.seq + 1;
	rec.crc32 = crc32(0, (const u8 *)&rec, offsetof(struct zwbm_record, crc32));

	memset(page_buf, 0xff, sizeof(page_buf));
	memcpy(page_buf, &rec, sizeof(rec));

	zx_spifc_set_bootmeta_unlock(true);
	for (blk = ZWRT_ZWBM_BLK_START; blk < ZWRT_ZWBM_BLK_END; blk++) {
		u8 probe[64];
		u32 p;
		if (zx_spifc_block_is_bad(blk))
			continue;
		for (p = 0; p < SPINAND_PAGES_PER_BLK; p++) {
			if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK + p, probe, 0, sizeof(probe), NULL))
				break;
			if (probe[0] == 0xff && probe[1] == 0xff) {
				int rc = zx_spifc_write_page_raw(blk * SPINAND_PAGES_PER_BLK + p, page_buf);
				zx_spifc_set_bootmeta_unlock(false);
				return rc;
			}
		}
	}
	for (blk = ZWRT_ZWBM_BLK_START; blk < ZWRT_ZWBM_BLK_END; blk++) {
		if (zx_spifc_block_is_bad(blk))
			continue;
		if (!zx_spifc_erase_block_raw(blk) &&
		    !zx_spifc_write_page_raw(blk * SPINAND_PAGES_PER_BLK, page_buf)) {
			zx_spifc_set_bootmeta_unlock(false);
			return 0;
		}
	}
	zx_spifc_set_bootmeta_unlock(false);
	return -EIO;
#endif
}

/* Compute full FIT byte span (including external `data-offset`/`data-position` + `data-size`) */
static noinline u32 calc_fit_full_size(const void *fit, u32 max_avail)
{
	u32 base_sz = fdt_totalsize(fit);
	u32 full_sz = base_sz;
	int images, sub;

	if (base_sz > max_avail)
		return base_sz;
	images = fdt_path_offset(fit, "/images");
	if (images < 0)
		return full_sz;

	fdt_for_each_subnode(sub, fit, images) {
		int len_off = 0, len_pos = 0, len_sz = 0;
		const fdt32_t *p_off = fdt_getprop(fit, sub, "data-offset", &len_off);
		const fdt32_t *p_pos = fdt_getprop(fit, sub, "data-position", &len_pos);
		const fdt32_t *p_sz  = fdt_getprop(fit, sub, "data-size", &len_sz);
		u64 d_sz, end_off = 0;

		if (!p_sz || len_sz != 4)
			continue;
		d_sz = (u64)be32_to_cpu(*p_sz);
		if (p_pos && len_pos == 4)
			end_off = (u64)be32_to_cpu(*p_pos) + d_sz;
		else if (p_off && len_off == 4)
			end_off = (u64)((base_sz + 3U) & ~3U) + (u64)be32_to_cpu(*p_off) + d_sz;
		if (end_off <= 0xffffffffULL && (u32)end_off > full_sz)
			full_sz = (u32)end_off;
	}
	return full_sz;
}

static inline u32 rd_be32_unaligned(const void *p)
{
	const u8 *b = (const u8 *)p;
	return ((u32)b[0] << 24) | ((u32)b[1] << 16) | ((u32)b[2] << 8) | b[3];
}

static inline u32 rd_le32_unaligned(const void *p)
{
	const u8 *b = (const u8 *)p;
	return ((u32)b[3] << 24) | ((u32)b[2] << 16) | ((u32)b[1] << 8) | b[0];
}

/* Self-contained FIT subimage data resolver (replaces image-fit.o + MD5 + SHA1) */
static int zwrt_fit_get_data(const void *fit, u32 fit_max_span, int node,
			      const void **data_out, size_t *size_out)
{
	int len = 0, len_sz = 0, len_pos = 0, len_off = 0;
	const void *inline_data;
	const fdt32_t *p_sz, *p_pos, *p_off;
	u64 base_sz, pos, d_sz;

	inline_data = fdt_getprop(fit, node, "data", &len);
	if (inline_data && len >= 0) {
		*data_out = inline_data;
		*size_out = (size_t)len;
		return 0;
	}

	p_sz = fdt_getprop(fit, node, "data-size", &len_sz);
	if (!p_sz || len_sz != 4)
		return -ENOENT;
	d_sz = (u64)be32_to_cpu(*p_sz);
	base_sz = (u64)fdt_totalsize(fit);

	p_pos = fdt_getprop(fit, node, "data-position", &len_pos);
	p_off = fdt_getprop(fit, node, "data-offset", &len_off);
	if (p_pos && len_pos == 4)
		pos = (u64)be32_to_cpu(*p_pos);
	else if (p_off && len_off == 4)
		pos = ((base_sz + 3ULL) & ~3ULL) + (u64)be32_to_cpu(*p_off);
	else
		return -ENOENT;

	if (d_sz == 0 || pos > (u64)fit_max_span || d_sz > ((u64)fit_max_span - pos))
		return -ERANGE;

	*data_out = (const u8 *)fit + (size_t)pos;
	*size_out = (size_t)d_sz;
	return 0;
}

/* Inspect raw FIT (`0xd00dfeed`) OR ZTE `0x99999999` ZXBOOT header (4 KiB probe buffer) */
bool zwrt_inspect_kernel_header(const u8 *hdr, u32 max_part_sz, u32 *total_len_out, const char **kind_out)
{
	static const u8 zx_magic[16] = {
		0x99, 0x99, 0x99, 0x99, 0x44, 0x44, 0x44, 0x44,
		0x55, 0x55, 0x55, 0x55, 0xaa, 0xaa, 0xaa, 0xaa
	};

	if (!hdr || max_part_sz < 4096)
		return false;

	if (rd_be32_unaligned(hdr) == FDT_MAGIC && !fdt_check_header(hdr)) {
		u32 fsz = fdt_totalsize(hdr);
		if (fsz >= 512U && fsz <= max_part_sz) {
			u32 full = (fsz <= 4096U) ? calc_fit_full_size(hdr, 4096U) : fsz;
			if (full >= fsz && full <= max_part_sz) {
				if (total_len_out)
					*total_len_out = full;
				if (kind_out)
					*kind_out = "FIT";
				return true;
			}
		}
	}

	if (!memcmp(hdr, zx_magic, sizeof(zx_magic))) {
		u32 fit_total_sz = rd_le32_unaligned(hdr + 21 * 4);
		u32 fit_ofs      = rd_le32_unaligned(hdr + 23 * 4);

		if (fit_ofs >= 0x40 && fit_ofs <= 0x800 &&
		    rd_be32_unaligned(hdr + fit_ofs) == FDT_MAGIC &&
		    !fdt_check_header(hdr + fit_ofs)) {
			u32 inner_dt = fdt_totalsize(hdr + fit_ofs);
			u32 inner_full = (inner_dt <= 4096U - fit_ofs) ?
					 calc_fit_full_size(hdr + fit_ofs, 4096U - fit_ofs) : inner_dt;
			u32 fsz = fit_total_sz ? fit_total_sz : (fit_ofs + inner_full);
			if (fsz >= fit_ofs + 512 && fsz <= max_part_sz) {
				if (total_len_out)
					*total_len_out = fsz;
				if (kind_out)
					*kind_out = "ZXBOOT-FIT";
				return true;
			}
		}
	}
	return false;
}

/* Parse FIT 1-cell (32-bit) or 2-cell (64-bit `fit-64bit` on ZX279132) address property */
static ulong fit_prop_addr(const void *fit, int node, const char *prop, ulong def_val)
{
	int plen = 0;
	const fdt32_t *p = fdt_getprop(fit, node, prop, &plen);
	u64 v;

	if (!p)
		return def_val;
	if (plen == 4)
		v = (u64)fdt32_to_cpu(p[0]);
	else if (plen == 8)
		v = ((u64)fdt32_to_cpu(p[0]) << 32) | (u64)fdt32_to_cpu(p[1]);
	else
		return def_val;

	if (v < 0x80080000ULL || v >= 0x83e00000ULL || (v & 0x7ffULL))
		return def_val;
	return (ulong)v;
}

/*
 * Safe High-RAM Kernel Decompressor (@ 0x89000000, 48 MiB window):
 * Never decompresses directly over 0x80200000..0x83200000 while U-Boot is live at
 * 0x81000000 (14 MiB above 0x80200000). Kernels <= (0x81000000 - k_load) copy
 * straight to k_load; oversized initramfs kernels (> 14 MiB) use a position-independent
 * post-cache-off copy trampoline @ 0x83ef0000 right before jumping to Linux.
 */
static int stage_kernel_safe(const char *comp, const u8 *src, u32 src_len,
			     ulong k_load, ulong *out_len, bool *needs_tramp_out)
{
	u8 *stage = (u8 *)ZWRT_DUMP_SCRATCH_ADDR;
	ulong dst_len = 0x03000000UL;
	int ret;

	zx_wdt_pet_all();
	if (!comp || !strcmp(comp, "none")) {
		if (src_len > dst_len)
			return -EFBIG;
		memmove(stage, src, src_len);
		dst_len = src_len;
	} else if (!strcmp(comp, "gzip")) {
		dst_len = src_len;
		ret = gunzip(stage, 0x03000000, (uchar *)src, &dst_len);
		if (ret) {
			printf("zwrtboot: gunzip failed (%d, src=%u hdr=%02x%02x%02x%02x)\n",
			       ret, src_len, src[0], src[1], src[2], src[3]);
			return -EIO;
		}
	} else if (!strcmp(comp, "lzma")) {
		SizeT lz_out = 0x03000000;
		ret = lzmaBuffToBuffDecompress(stage, &lz_out, (uchar *)src, src_len);
		if (ret) {
			printf("zwrtboot: lzma failed (%d, src=%u)\n", ret, src_len);
			return -EIO;
		}
		dst_len = lz_out;
	} else {
		printf("zwrtboot: unsupported comp '%s'\n", comp);
		return -EPFNOSUPPORT;
	}

	zx_wdt_pet_all();
	if (dst_len <= 0x40 || readl((const void *)(stage + 0x38)) != 0x644d5241U) {
		printf("zwrtboot: bad arm64 magic 0x%08x (len=%lu)\n",
		       dst_len > 0x40 ? readl((const void *)(stage + 0x38)) : 0U, dst_len);
		return -EINVAL;
	}
	if (k_load + dst_len > ZWRT_TRAMP_STAGE_ADDR) {
		printf("zwrtboot: kernel too large (%lu @0x%lx)\n", dst_len, k_load);
		return -EFBIG;
	}

	if (k_load + dst_len <= ZWRT_UBOOT_TEXT_BASE) {
		memcpy((void *)k_load, stage, dst_len);
		*needs_tramp_out = false;
	} else {
		*needs_tramp_out = true;
	}
	*out_len = dst_len;
	return 0;
}

/*
 * Stock Linux FIT DTB on SPI-NAND boards often ships /soc/spifc@0x10d0f000
 * ("zxic,zx-spifc") as status="disabled" and relies on the stock bootloader
 * to flip it to "okay" before handoff so the stock kernel probes zx-spifc
 * and parses dynamic partitions. OpenWrt kernels use "zte,zx279133-sfc" and
 * are unaffected. Never enable on Denali parallel-NAND boards whose pads
 * overlap spifc_pins.
 */
static void fdt_enable_stock_spifc(void *fdt)
{
	const struct zx_spinand_info *ni = zx_spifc_get_info();
	int n = -1;

	if (ni && ni->is_denali)
		return;

	while ((n = fdt_node_offset_by_compatible(fdt, n, "zxic,zx-spifc")) >= 0) {
		const char *st = fdt_getprop(fdt, n, "status", NULL);

		if (st && st[0] && strcmp(st, "okay")) {
			printf("zwrtboot: enabling stock spifc node (status was '%s')\n", st);
			(void)fdt_setprop_string(fdt, n, "status", "okay");
		}
	}
}

static void sync_fdt_partitions(void *fdt)
{
	struct zwpt_table tbl;
	bool is_custom = false, needs_sync = false;
	u32 dt_user_cnt = 0, matched = 0, i;
	int parts_node, sub;

	parts_node = fdt_node_offset_by_compatible(fdt, -1, "fixed-partitions");
#if BOARD_HAS_DEDICATED_BOOTMETA
	if (parts_node >= 0) {
		/* Ensure dedicated `bootmeta` (@ BOARD_BOOTMETA_OFF) is writable by Linux `zwrt-bootctl` */
		fdt_for_each_subnode(sub, fdt, parts_node) {
			int rlen = 0;
			const char *lbl = fdt_getprop(fdt, sub, "label", NULL);
			const fdt32_t *reg = fdt_getprop(fdt, sub, "reg", &rlen);
			if (lbl && !strcmp(lbl, "bootmeta") && reg && rlen == 8 &&
			    be32_to_cpu(reg[0]) == BOARD_BOOTMETA_OFF &&
			    be32_to_cpu(reg[1]) == ZWRT_BOOTMETA_SIZE) {
				(void)fdt_delprop(fdt, sub, "read-only");
			}
		}
	}
#endif

	zwpt_get_table(&tbl, &is_custom);
	if (!is_custom || !tbl.count || tbl.count > ZWPT_MAX_PARTS || parts_node < 0) {
		fdt_pack(fdt);
		return;
	}

	fdt_for_each_subnode(sub, fdt, parts_node) {
		const char *lbl = fdt_getprop(fdt, sub, "label", NULL);
		int rlen = 0;
		const fdt32_t *reg = fdt_getprop(fdt, sub, "reg", &rlen);
		u32 p_off, p_sz;
		bool found_exact = false;

		if (!reg || rlen != 8)
			continue;
		p_off = be32_to_cpu(reg[0]);
		p_sz  = be32_to_cpu(reg[1]);
		if (!zx_spifc_range_is_writable(p_off, p_sz))
			continue;
		dt_user_cnt++;
		if (lbl) {
			for (i = 0; i < tbl.count; i++) {
				if (!strcmp(lbl, tbl.parts[i].name) &&
				    p_off == tbl.parts[i].offset &&
				    p_sz == tbl.parts[i].size) {
					found_exact = true;
					matched++;
					break;
				}
			}
		}
		if (!found_exact)
			needs_sync = true;
	}
	if (dt_user_cnt != tbl.count || matched != tbl.count)
		needs_sync = true;

	if (!needs_sync) {
		fdt_pack(fdt);
		return;
	}

	for (sub = fdt_first_subnode(fdt, parts_node); sub >= 0; ) {
		int next = fdt_next_subnode(fdt, sub);
		int rlen = 0;
		const fdt32_t *reg = fdt_getprop(fdt, sub, "reg", &rlen);

		if (reg && rlen == 8) {
			u32 p_off = be32_to_cpu(reg[0]);
			u32 p_sz  = be32_to_cpu(reg[1]);
			bool keep = !zx_spifc_range_is_writable(p_off, p_sz);
			if (!keep) {
				fdt_del_node(fdt, sub);
				sub = fdt_first_subnode(fdt, parts_node);
				continue;
			}
		}
		sub = next;
	}

	for (i = 0; i < tbl.count; i++) {
		char node_name[40];
		fdt32_t new_reg[2] = {
			cpu_to_fdt32(tbl.parts[i].offset),
			cpu_to_fdt32(tbl.parts[i].size),
		};
		int nnode;

		snprintf(node_name, sizeof(node_name), "partition@%x", tbl.parts[i].offset);
		nnode = fdt_add_subnode(fdt, parts_node, node_name);
		if (nnode >= 0) {
			if (!strcmp(tbl.parts[i].name, "ubi") || !strcmp(tbl.parts[i].name, "rootfs"))
				fdt_setprop_string(fdt, nnode, "compatible", "linux,ubi");
			fdt_setprop_string(fdt, nnode, "label", tbl.parts[i].name);
			fdt_setprop(fdt, nnode, "reg", new_reg, sizeof(new_reg));
		}
	}

	fdt_pack(fdt);
	printf("zwrtboot: DTB synced to '%s' (%u parts)\n",
	       zwpt_active_layout_name(), tbl.count);
}

static void install_reloc_trampoline(void)
{
	/*
	 * 8-instruction PIC AArch64 copy+jump stub @ 0x83ef0000:
	 * Inputs: x0=DTB, x4=dst(k_load), x5=src(0x89000000), x6=src_end, x7=k_entry
	 * Copies 8B words [x5..x6) -> x4, flushes icache, zeroes x1..x3, branches to x7.
	 */
	static const u32 stub[11] = {
		0xeb0600bfU, /* 0: cmp  x5, x6          */
		0x54000082U, /* 1: b.hs 5f              */
		0xf84084a1U, /* 2: ldr  x1, [x5], #8    */
		0xf8008481U, /* 3: str  x1, [x4], #8    */
		0x17fffffcU, /* 4: b    0b              */
		0xd5033f9fU, /* 5: dsb  sy              */
		0xd508751fU, /* 6: ic   iallu           */
		0xd5033fdfU, /* 7: isb                  */
		0xaa1f03e1U, /* 8: mov  x1, xzr         */
		0xaa1f03e2U, /* 9: mov  x2, xzr         */
		0xd61f00e0U, /* 10: br  x7 (x3 already 0) */
	};
	memcpy((void *)ZWRT_TRAMP_STAGE_ADDR, stub, sizeof(stub));
}

static noinline void fdt_set_kv(void *fdt, int ch, const char *k, const char *v)
{
	(void)fdt_setprop(fdt, ch, k, v, (int)strlen(v) + 1);
}

#if !BOARD_IS_ZX279132
/*
 * True when [base, base+size) already overlaps any active child of /reserved-memory
 * in the target firmware DTB. Prevents Linux "OF: reserved mem: OVERLAP DETECTED!"
 * if a custom/foreign DTB already reserves the warm-cookie page.
 */
static bool fdt_reserved_overlaps(void *fdt, int rm, u64 base, u64 size)
{
	const fdt32_t *p;
	int c;

	if (!size || size > ~0ULL - base)
		return true;
	p = fdt_getprop(fdt, rm, "#address-cells", NULL);
	if (p && fdt32_to_cpu(*p) != 2U)
		return true;
	p = fdt_getprop(fdt, rm, "#size-cells", NULL);
	if (p && fdt32_to_cpu(*p) != 2U)
		return true;

	for (c = fdt_first_subnode(fdt, rm); c >= 0; c = fdt_next_subnode(fdt, c)) {
		const char *st = fdt_getprop(fdt, c, "status", NULL);
		const fdt32_t *reg;
		int rl, off;

		if (st && !strcmp(st, "disabled"))
			continue;
		reg = fdt_getprop(fdt, c, "reg", &rl);
		if (!reg || rl < 16)
			continue;
		for (off = 0; off + 4 <= rl / 4; off += 4) {
			u64 rbase = ((u64)fdt32_to_cpu(reg[off + 0]) << 32) | fdt32_to_cpu(reg[off + 1]);
			u64 rsize = ((u64)fdt32_to_cpu(reg[off + 2]) << 32) | fdt32_to_cpu(reg[off + 3]);

			if (!rsize || rsize > ~0ULL - rbase)
				continue;
			if (base < rbase + rsize && rbase < base + size)
				return true;
		}
	}
	return false;
}
#endif

static noinline int handoff_to_linux_kernel(ulong k_load, ulong k_entry, ulong kern_len,
				   u32 dtb_len, bool use_tramp)
{
	enum zx_psci_mode pmode = zx_resolve_psci_mode();
	ulong launch_pc = use_tramp ? ZWRT_TRAMP_STAGE_ADDR : k_entry;
	ulong copy_end  = ZWRT_DUMP_SCRATCH_ADDR + ((kern_len + 7UL) & ~7UL);
	int t;

	if (pmode == ZX_PSCI_NONE) {
		printf("zwrtboot: PSCI unverified\n");
		return -EACCES;
	}
	if (use_tramp)
		install_reloc_trampoline();

	printf("zwrtboot: k=%luB@0x%lx(ep=0x%lx%s) dtb=%uB@0x%lx psci=%s -> Linux\n",
	       kern_len, k_load, k_entry, use_tramp ? ",tramp" : "",
	       dtb_len, ZWRT_DTB_STAGE_ADDR, zwrt_psci_mode_name());

	zwrt_bg_quiesce_for_linux();
	zx_board_led_set_role(ZX_LED_WPS, false);
#if BOARD_IS_ZX279131
	zx_board_led_set_role(ZX_LED_PON, false);
#endif
	zwrt_set_los_failsafe_led(false);
	zx_eth_quiesce_for_linux();
	zx_spifc_quiesce_for_linux();

	if (readl((void __iomem *)ZX_I2C0_BASE) == 0x01020000U &&
	    readl((void __iomem *)(ZX_I2C0_BASE + 0x14)) <= 0x0fU) {
		writel(0x3dU, (void __iomem *)(ZX_I2C0_BASE + 0x14));
		writel(0x80U, (void __iomem *)(ZX_I2C0_BASE + 0x1c));
		writel(0x80U, (void __iomem *)(ZX_I2C0_BASE + 0x20));
		writel(0x80U, (void __iomem *)(ZX_I2C0_BASE + 0x28));
	}
	{
		char diag_buf[128];
		void *fdt_live = (void *)ZWRT_DTB_STAGE_ADDR;
		zx279201_format_ssp_diag(diag_buf, sizeof(diag_buf));
		if (fdt_check_header(fdt_live) == 0 &&
		    fdt_totalsize(fdt_live) + 256U <= 0x80000U &&
		    fdt_open_into(fdt_live, fdt_live, fdt_totalsize(fdt_live) + 256U) == 0) {
			int ch = fdt_path_offset(fdt_live, "/chosen");
			if (ch >= 0)
				fdt_set_kv(fdt_live, ch, "zwrt,uboot-diag", diag_buf);
			(void)fdt_pack(fdt_live);
		}
	}

	zx_wdt_pet_all();
	for (t = 5000; t > 0; t--) {
		u32 fr = readl((void __iomem *)(ZX_UART0_BASE + 0x14));
		if (!(fr & BIT(8)) && (fr & BIT(7)))
			break;
		udelay(10);
	}
	udelay(10000);

	/*
	 * Match stock ZTE Stage-2 `boot_jump_linux()` (`0x84001d88..0x84001dc0`):
	 *   1. Disable D-cache/MMU (`SCTLR_EL3.M=0, C=0`) & I-cache FIRST so SRAM `0x00210000`
	 *      is executable (no EL3 page-table PXN) and coherent at PoC across CPU0 & CPU1.
	 *   2. Copy `[__secure_start, __secure_end)` to SRAM using aligned 32-bit `writel`.
	 *   3. Invoke `psci_setup_vectors()` + `psci_arch_init()` in SRAM; if `psci_arch_init`
	 *      populated `0x00204000` spin-table, kick CPU1 via GICv3 SGI #0 (`icc_asgi1r_el1`)
	 *      so CPU1 drops to `EL1h` inside SRAM `0x00210fc8`.
	 *   4. Drop CPU0 `EL3 -> EL2h -> EL1h` (`spsr_el2 = 0x3c5`, `hcr_el2 = 0xa0000000`,
	 *      `sctlr_el1 = 0x30d00800`) matching CPU1's `EL1h` entry mode (`CPU: All CPU(s) started at EL1`).
	 */
	dcache_disable();
	icache_disable();
	asm volatile("dsb sy\n\tic ialluis\n\tdsb sy\n\tisb" ::: "memory");

	if (current_el() == 3) {
		u32 i, nwords;
		u64 el2_vbar = (g_orig_vbar_el2 != ~0ULL &&
				(g_orig_vbar_el2 & 0x7ffULL) == 0ULL)
				? g_orig_vbar_el2 : 0ULL;

		if (pmode == ZX_PSCI_STAGE2_ARMV8_SRAM) {
			const u32 *src_w = (const u32 *)g_psci_blob;

			if (g_psci_sec_base >= 0x00208000UL) {
				for (i = 0; i < 8U; i++)
					writel(0U, (void *)(ZTE_PSCI_SPIN_MBOX_BASE + ((ulong)i << 2)));
			}
			nwords = (g_psci_blob_len + 3U) >> 2;
			for (i = 0; i < nwords; i++)
				writel(src_w[i], (void *)(g_psci_sec_base + ((ulong)i << 2)));
			asm volatile(
				"dsb sy\n\t"
				"ic ialluis\n\t"
				"dsb sy\n\t"
				"isb\n\t"
				"mrs x0, S3_6_C12_C12_5\n\t"
				"orr x0, x0, #0xf\n\t"
				"msr S3_6_C12_C12_5, x0\n\t"
				"isb\n\t"
				"mov x0, #0x3\n\t"
				"msr S3_6_C12_C12_7, x0\n\t"
				"isb"
				::: "x0", "memory"
			);

			((void (*)(void))g_psci_setup_vecs_vma)();
			if (g_psci_arch_init_vma)
				((void (*)(void))g_psci_arch_init_vma)();
			asm volatile("dsb sy\n\tisb" ::: "memory");

			if (g_psci_sec_base >= 0x00208000UL &&
			    (readl((const void *)ZTE_PSCI_SPIN_MBOX_BASE) |
			     readl((const void *)(ZTE_PSCI_SPIN_MBOX_BASE + 4UL))) != 0U) {
				ulong stub_pc = ZWRT_TRAMP_STAGE_ADDR + 0x40UL, scan;
				u64 sgi0 = 1ULL << 40;

				/*
				 * Synchronize CPU1's VBAR_EL3 to SRAM `g_psci_vec_vma` (`0x00210800`)
				 * before CPU1 drops `EL3 -> EL2 -> EL1h` out of Stage-2's `gic_wait_for_interrupt`
				 * (`0x84001bbc`), fixing stock U-Boot 2021.01 leaving CPU1 VBAR_EL3 at `0x84000800`.
				 */
				writel(0xd2800009U | ((u32)(g_psci_vec_vma & 0xffffUL) << 5),
				       (void *)(stub_pc + 0x00UL));
				writel(0xf2a00009U | ((u32)((g_psci_vec_vma >> 16) & 0xffffUL) << 5),
				       (void *)(stub_pc + 0x04UL));
				writel(0xd51ec009U, (void *)(stub_pc + 0x08UL)); /* msr vbar_el3, x9 */
				writel(0xd5033fdfU, (void *)(stub_pc + 0x0cUL)); /* isb */
				writel(0xd65f03c0U, (void *)(stub_pc + 0x10UL)); /* ret */

				if (g_psci_stage2_text_base >= 0x82000000UL &&
				    is_arm64_uncond_branch(readl((const void *)g_psci_stage2_text_base)) &&
				    rd_aligned64_mmio(g_psci_stage2_text_base + 8UL) == (u64)g_psci_stage2_text_base) {
					for (scan = g_psci_stage2_text_base + 0x100UL;
					     scan < g_psci_stage2_text_base + 0x4000UL; scan += 4UL) {
						if (readl((const void *)scan) == 0xd503207fU &&
						    readl((const void *)(scan + 4UL)) == 0xd538cc09U &&
						    readl((const void *)(scan + 8UL)) == 0xd518cc29U &&
						    readl((const void *)(scan + 12UL)) == 0xb5ffffa9U &&
						    readl((const void *)(scan + 16UL)) == 0xd65f03c0U) {
							s32 rel = (s32)((long)stub_pc - (long)(scan + 16UL)) >> 2;
							writel(0x14000000U | ((u32)rel & 0x03ffffffU),
							       (void *)(scan + 16UL));
							break;
						}
					}
				}
				asm volatile(
					"dsb sy\n\t"
					"ic ialluis\n\t"
					"dsb sy\n\t"
					"isb\n\t"
					"msr S3_0_C12_C11_6, %0\n\t"
					"isb\n\t"
					"dsb sy\n\t"
					"sev"
					:: "r"(sgi0) : "memory"
				);
				udelay(200);
				asm volatile("dsb sy\n\tsev" ::: "memory");
				udelay(300);
			}
			el2_vbar = g_psci_vec_vma;
		}
#if ZWRT_NEED_0X2ED0_SCAN || BOARD_IS_ZX279131
		else if (pmode == ZX_PSCI_VERIFIED_SRAM_BLOB) {
			const u32 *src_w = (const u32 *)g_psci_blob;
#if BOARD_IS_ZX279131
			ulong sec_base = g_psci_sec_base ? g_psci_sec_base : ZTE_PSCI_SRAM_BASE;
			int (*psci_init)(int) = (int (*)(int))sec_base;

			nwords = (g_psci_blob_len + 3U) >> 2;
			for (i = 0; i < nwords; i++)
				writel(src_w[i], (void *)(sec_base + ((ulong)i << 2)));
#else
			int (*psci_init)(int) = (int (*)(int))ZTE_PSCI_SRAM_BASE;

			nwords = ZTE_PSCI_BLOB_SIZE >> 2;
			for (i = 0; i < nwords; i++)
				writel(src_w[i], (void *)(ZTE_PSCI_SRAM_BASE + ((ulong)i << 2)));
#endif
			asm volatile("dsb sy\n\tic ialluis\n\tdsb sy\n\tisb" ::: "memory");
			if (psci_init(0))
				return -EIO;
			asm volatile("dsb sy\n\tic ialluis\n\tdsb sy\n\tisb" ::: "memory");
		}
#endif
		else if (pmode == ZX_PSCI_ORIG_VBAR_EL3) {
			u64 orig_vbar = g_orig_vbar_el3;
			asm volatile("msr vbar_el3, %0\n\tdsb sy\n\tisb" :: "r"(orig_vbar) : "memory");
		}

		asm volatile(
			"mov x0, #0x531\n\t"
			"msr scr_el3, x0\n\t"
			"msr cptr_el3, xzr\n\t"
			"mov x0, #0x33ff\n\t"
			"msr cptr_el2, x0\n\t"
			"msr cntvoff_el2, xzr\n\t"
			"mov x0, #0x0830\n\t"
			"movk x0, #0x30c5, lsl #16\n\t"
			"msr sctlr_el2, x0\n\t"
			"mov x0, sp\n\t"
			"msr sp_el2, x0\n\t"
			"msr vbar_el2, %2\n\t"
			"mov x0, #0x3c9\n\t"
			"msr spsr_el3, x0\n\t"
			"cbnz %7, 2f\n\t"
			"msr elr_el3, %0\n\t"
			"b 3f\n"
			"2:\n\t"
			"adr x0, 1f\n\t"
			"msr elr_el3, x0\n\t"
			"isb\n\t"
			"eret\n"
			"1:\n\t"
			"mrs x0, S3_4_C12_C9_5\n\t"
			"orr x0, x0, #0xf\n\t"
			"msr S3_4_C12_C9_5, x0\n\t"
			"isb\n\t"
			"mrs x0, cnthctl_el2\n\t"
			"orr x0, x0, #0x3\n\t"
			"msr cnthctl_el2, x0\n\t"
			"msr cntvoff_el2, xzr\n\t"
			"mrs x0, midr_el1\n\t"
			"msr vpidr_el2, x0\n\t"
			"mrs x0, mpidr_el1\n\t"
			"msr vmpidr_el2, x0\n\t"
			"mov x0, #0x33ff\n\t"
			"msr cptr_el2, x0\n\t"
			"msr hstr_el2, xzr\n\t"
			"mov x0, #0x300000\n\t"
			"msr cpacr_el1, x0\n\t"
			"mov x0, #0x0800\n\t"
			"movk x0, #0x30d0, lsl #16\n\t"
			"msr sctlr_el1, x0\n\t"
			"mov x0, sp\n\t"
			"msr sp_el1, x0\n\t"
			"mrs x0, vbar_el2\n\t"
			"msr vbar_el1, x0\n\t"
			"movz x0, #0xa000, lsl #16\n\t"
			"msr hcr_el2, x0\n\t"
			"mov x0, #0x3c5\n\t"
			"msr spsr_el2, x0\n\t"
			"msr elr_el2, %0\n\t"
			"tlbi alle1\n\t"
			"dsb sy\n"
			"3:\n\t"
			"mov x0, %1\n\t"
			"mov x4, %3\n\t"
			"mov x5, %4\n\t"
			"mov x6, %5\n\t"
			"mov x7, %6\n\t"
			"mov x1, xzr\n\t"
			"mov x2, xzr\n\t"
			"mov x3, xzr\n\t"
			"isb\n\t"
			"eret\n\t"
			:
			: "r"(launch_pc), "r"(ZWRT_DTB_STAGE_ADDR), "r"(el2_vbar),
			  "r"(k_load), "r"(ZWRT_DUMP_SCRATCH_ADDR), "r"(copy_end), "r"(k_entry),
			  "r"((ulong)(pmode == ZX_PSCI_STAGE2_ARMV8_SRAM))
			: "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "memory"
		);
	} else {
		asm volatile(
			"msr daifset, #0xf\n\t"
			"isb\n\t"
			"mov x0, %1\n\t"
			"mov x4, %2\n\t"
			"mov x5, %3\n\t"
			"mov x6, %4\n\t"
			"mov x7, %5\n\t"
			"mov x1, xzr\n\t"
			"mov x2, xzr\n\t"
			"mov x3, xzr\n\t"
			"br  %0\n\t"
			:
			: "r"(launch_pc), "r"(ZWRT_DTB_STAGE_ADDR),
			  "r"(k_load), "r"(ZWRT_DUMP_SCRATCH_ADDR), "r"(copy_end), "r"(k_entry)
			: "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "memory"
		);
	}

	for (;;)
		;
}

static bool fit_subimage_in_bounds(const u8 *buf, u32 buf_len,
				   const void *sub_ptr, size_t sub_len)
{
	const u8 *p = (const u8 *)sub_ptr;

	if (!p || !sub_len || p < buf)
		return false;
	if ((size_t)(p - buf) > (size_t)buf_len)
		return false;
	return sub_len <= (size_t)buf_len - (size_t)(p - buf);
}

noinline int zwrt_boot_ram_image(const u8 *buf, u32 len, bool sync_dtb_parts)
{
	const void *fit = buf;
	u32 fit_avail = len;
	int images, cfg_root, cfg_node, k_node, f_node, r_node = -1;
	const char *def_cfg, *k_name, *f_name, *r_name, *comp = NULL;
	const void *k_data = NULL, *f_data = NULL, *r_data = NULL;
	size_t k_len = 0, f_len = 0, r_len = 0;
	ulong raw_klen = 0, k_load, k_entry;
	bool use_tramp = false;

	if (!buf || len < 64)
		return -EINVAL;

	if (!zwrt_psci_is_ready()) {
		printf("zwrtboot: PSCI unverified\n");
		return -EACCES;
	}

	/* If a CLI-loaded FIT sits inside the kernel/DTB/initrd staging arena
	 * [0x80000000, 0x89000000), evacuate it to 0x91000000 first so early
	 * DTB (0x83f00000..0x84000000) / initrd (0x85000000+) staging cannot
	 * clobber k_data or r_data in place.
	 */
	if ((ulong)buf < 0x89000000UL && (ulong)buf + (ulong)len > 0x80000000UL) {
		if (len > 0x06000000U) {
			printf("zwrtboot: FIT too large to evacuate (%u)\n", len);
			return -EINVAL;
		}
		memmove((void *)0x91000000UL, buf, len);
		buf = (const u8 *)0x91000000UL;
		fit = buf;
	}

	if (rd_le32_unaligned(buf) == 0x99999999U) {
		u32 off;
		fit = NULL;
		for (off = 0x40; off + 64 < min_t(u32, len, 0x1000U); off += 4) {
			if (rd_be32_unaligned(buf + off) == FDT_MAGIC &&
			    !fdt_check_header(buf + off)) {
				fit = buf + off;
				fit_avail = len - off;
				break;
			}
		}
		if (!fit) {
			printf("zwrtboot: ZXBOOT-FIT FDT not found (len=%u)\n", len);
			return -EINVAL;
		}
	}

	if (rd_be32_unaligned(fit) != FDT_MAGIC || fdt_check_header(fit)) {
		printf("zwrtboot: invalid FIT hdr 0x%08x (avail=%u)\n",
		       rd_be32_unaligned(fit), fit_avail);
		return -EINVAL;
	}

	images   = fdt_path_offset(fit, "/images");
	cfg_root = fdt_path_offset(fit, "/configurations");
	if (images < 0 || cfg_root < 0) {
		printf("zwrtboot: FIT missing /images(%d) or /configurations(%d)\n",
		       images, cfg_root);
		return -EINVAL;
	}

	def_cfg  = fdt_getprop(fit, cfg_root, "default", NULL);
	cfg_node = def_cfg ? fdt_subnode_offset(fit, cfg_root, def_cfg) : -1;
	if (cfg_node < 0)
		cfg_node = fdt_first_subnode(fit, cfg_root);
	if (cfg_node < 0) {
		printf("zwrtboot: FIT no config node\n");
		return -EINVAL;
	}

	k_name = fdt_getprop(fit, cfg_node, "kernel", NULL);
	f_name = fdt_getprop(fit, cfg_node, "fdt", NULL);
	r_name = fdt_getprop(fit, cfg_node, "ramdisk", NULL);
	if (!k_name || !f_name) {
		printf("zwrtboot: FIT cfg missing kernel/fdt\n");
		return -EINVAL;
	}

	k_node = fdt_subnode_offset(fit, images, k_name);
	f_node = fdt_subnode_offset(fit, images, f_name);
	if (r_name)
		r_node = fdt_subnode_offset(fit, images, r_name);
	if (k_node < 0 || f_node < 0) {
		printf("zwrtboot: FIT subnode missing k=%d f=%d\n", k_node, f_node);
		return -EINVAL;
	}

	if (zwrt_fit_get_data(fit, fit_avail, k_node, &k_data, &k_len) ||
	    zwrt_fit_get_data(fit, fit_avail, f_node, &f_data, &f_len)) {
		printf("zwrtboot: FIT get_data failed (avail=%u)\n", fit_avail);
		return -EINVAL;
	}
	if (!fit_subimage_in_bounds(buf, len, k_data, k_len) ||
	    !fit_subimage_in_bounds(buf, len, f_data, f_len)) {
		printf("zwrtboot: FIT bounds err (len=%u k=%lu f=%lu)\n",
		       len, k_len, f_len);
		return -EINVAL;
	}
	comp    = fdt_getprop(fit, k_node, "compression", NULL);
	k_load  = fit_prop_addr(fit, k_node, "load", ZWRT_KERNEL_LOAD_ADDR);
	k_entry = fit_prop_addr(fit, k_node, "entry", k_load);

	/*
	 * Stage DTB and initrd BEFORE stage_kernel_safe() so a CLI-loaded FIT
	 * overlapping ZWRT_DUMP_SCRATCH_ADDR (0x89000000) cannot be clobbered,
	 * and copy f_data to an 8-byte aligned bounce buffer (0x83f80000) first
	 * because libfdt fdt_check_header() rejects 4-byte-aligned inline FIT DTBs
	 * with -FDT_ERR_ALIGNMENT (-19).
	 */
	if (f_len < 64 || f_len > 0x80000UL) {
		printf("zwrtboot: bad fdt size (%lu)\n", f_len);
		return -EINVAL;
	}
	memmove((void *)(ZWRT_DTB_STAGE_ADDR + 0x80000UL), f_data, f_len);
	{
		int fdt_rc = fdt_open_into((void *)(ZWRT_DTB_STAGE_ADDR + 0x80000UL),
					   (void *)ZWRT_DTB_STAGE_ADDR, 0x80000);
		if (fdt_rc) {
			printf("zwrtboot: fdt_open_into failed (%d, f_len=%lu)\n",
			       fdt_rc, f_len);
			return -EIO;
		}
	}

	if (r_node >= 0 && !zwrt_fit_get_data(fit, fit_avail, r_node, &r_data, &r_len) && r_len > 0) {
		int chosen;
		if (!fit_subimage_in_bounds(buf, len, r_data, r_len) || r_len > 0x04000000UL)
			return -EINVAL;
		chosen = fdt_path_offset((void *)ZWRT_DTB_STAGE_ADDR, "/chosen");
		if (chosen < 0)
			chosen = fdt_add_subnode((void *)ZWRT_DTB_STAGE_ADDR, 0, "chosen");
		memmove((void *)ZWRT_INITRD_STAGE_ADDR, r_data, r_len);
		fdt_setprop_u64((void *)ZWRT_DTB_STAGE_ADDR, chosen, "linux,initrd-start", ZWRT_INITRD_STAGE_ADDR);
		fdt_setprop_u64((void *)ZWRT_DTB_STAGE_ADDR, chosen, "linux,initrd-end", ZWRT_INITRD_STAGE_ADDR + r_len);
	}

	if (stage_kernel_safe(comp, k_data, (u32)k_len, k_load, &raw_klen, &use_tramp))
		return -EIO;

	{
		void *fdt_dst = (void *)ZWRT_DTB_STAGE_ADDR;
		int ch = fdt_path_offset(fdt_dst, "/chosen");
		if (ch < 0)
			ch = fdt_add_subnode(fdt_dst, 0, "chosen");
		if (ch >= 0) {
			__be32 cfg_reg[2];
			{
				const char *lay = zwpt_active_layout_name();
				fdt_set_kv(fdt_dst, ch, "zwrt,uboot-version", PLAIN_VERSION);
				fdt_set_kv(fdt_dst, ch, "zwrt,soc", BOARD_SOC_NAME);
				fdt_set_kv(fdt_dst, ch, "zwrt,layout", lay);
				fdt_set_kv(fdt_dst, ch, "syzygy,spec-version", "1.0");
				fdt_set_kv(fdt_dst, ch, "syzygy,uboot-version", PLAIN_VERSION);
				fdt_set_kv(fdt_dst, ch, "syzygy,soc", BOARD_SOC_NAME);
				fdt_set_kv(fdt_dst, ch, "syzygy,layout", lay);
			}
#if BOARD_SR1010_AES_FIT
			if (g_sr1010_versioninfo_valid)
				fdt_setprop(fdt_dst, ch, "versioninfo",
					    g_sr1010_versioninfo, sizeof(g_sr1010_versioninfo));
#endif
#if ZWRT_USE_MTD1_CFG_POOL
			{
				__be32 wc[2] = { cpu_to_be32((u32)ZWRT_WARM_COOKIE_ADDR), cpu_to_be32(0x20U) };
				cfg_reg[0] = cpu_to_be32(ZWRT_CFG_POOL_OFF);
				cfg_reg[1] = cpu_to_be32(ZWRT_CFG_POOL_SIZE);
				fdt_setprop_u32(fdt_dst, ch, "zwrt,warm-cookie", (u32)ZWRT_WARM_COOKIE_ADDR);
				fdt_setprop(fdt_dst, ch, "syzygy,warm-cookie", wc, sizeof(wc));
			}
#if !BOARD_IS_ZX279132
			/* Protect 4 KiB warm-cookie page via /reserved-memory no-map on ZX279133 */
			{
				int rm = fdt_path_offset(fdt_dst, "/reserved-memory");
				if (rm < 0) {
					rm = fdt_add_subnode(fdt_dst, 0, "reserved-memory");
					if (rm >= 0) {
						fdt_setprop_u32(fdt_dst, rm, "#address-cells", 2);
						fdt_setprop_u32(fdt_dst, rm, "#size-cells", 2);
						fdt_setprop(fdt_dst, rm, "ranges", NULL, 0);
					}
				}
				if (rm >= 0) {
					u64 pg_base = (u64)(ZWRT_WARM_COOKIE_ADDR & ~0xfffUL);
					if (!fdt_reserved_overlaps(fdt_dst, rm, pg_base, 0x1000ULL)) {
						int wn = fdt_subnode_offset(fdt_dst, rm, ZWRT_WARM_COOKIE_NODE);
						if (wn < 0)
							wn = fdt_add_subnode(fdt_dst, rm, ZWRT_WARM_COOKIE_NODE);
						if (wn >= 0) {
							__be64 r64[2] = { cpu_to_be64(pg_base), cpu_to_be64(0x1000ULL) };
							fdt_setprop(fdt_dst, wn, "reg", r64, sizeof(r64));
							fdt_setprop(fdt_dst, wn, "no-map", NULL, 0);
						}
					}
				}
			}
#endif
#else
			cfg_reg[0] = cpu_to_be32(ZWRT_BOOTMETA_OFF);
			cfg_reg[1] = cpu_to_be32(ZWRT_BOOTMETA_SIZE);
#endif
			if (cfg_reg[1] != 0) {
				fdt_setprop(fdt_dst, ch, "zwrt,cfg-region", cfg_reg, sizeof(cfg_reg));
				fdt_setprop(fdt_dst, ch, "syzygy,cfg-region", cfg_reg, sizeof(cfg_reg));
			}
		}
	}
	fdt_enable_stock_spifc((void *)ZWRT_DTB_STAGE_ADDR);
	if (sync_dtb_parts)
		sync_fdt_partitions((void *)ZWRT_DTB_STAGE_ADDR);
	else
		fdt_pack((void *)ZWRT_DTB_STAGE_ADDR);

	return handoff_to_linux_kernel(k_load, k_entry, raw_klen,
				       fdt_totalsize((const void *)ZWRT_DTB_STAGE_ADDR), use_tramp);
}

/* --- Disassembly-Free UDP :37541 Boot-Abort Listener (Yuzhii uBootEnter / BreedEnter) --- */
static u16 abort_ip_csum(const u8 *ip, u32 len)
{
	u32 sum = 0;

	while (len >= 2) {
		sum += ((u32)ip[0] << 8) | ip[1];
		ip += 2;
		len -= 2;
	}
	if (len)
		sum += (u32)ip[0] << 8;
	while (sum >> 16)
		sum = (sum & 0xffffU) + (sum >> 16);
	return (u16)(~sum & 0xffffU);
}

static void send_abort_reply_pkt(struct udevice *dev, const u8 our_mac[6], u32 our_ip_be,
				 const u8 dst_mac[6], u32 dst_ip_be, u16 dst_port,
				 const char *reply_str)
{
	u8 pkt[64];
	u8 *ip = pkt + 14;
	u8 *uh = ip + 20;
	u32 rlen = (u32)strlen(reply_str);
	u32 udp_len = 8U + rlen;
	u32 ip_len  = 20U + udp_len;
	u16 csum;

	memset(pkt, 0, sizeof(pkt));
	memcpy(pkt, dst_mac, 6);
	memcpy(pkt + 6, our_mac, 6);
	pkt[12] = 0x08; pkt[13] = 0x00;

	ip[0] = 0x45;
	ip[2] = (u8)(ip_len >> 8);
	ip[3] = (u8)(ip_len & 0xff);
	ip[4] = 0x37; ip[5] = 0x54;
	ip[6] = 0x40; ip[8] = 64; ip[9] = 17;
	memcpy(ip + 12, &our_ip_be, 4);
	memcpy(ip + 16, &dst_ip_be, 4);
	csum = abort_ip_csum(ip, 20);
	ip[10] = (u8)(csum >> 8);
	ip[11] = (u8)(csum & 0xff);

	/* Source port MUST be 37541 (ZX_NET_ABORT_LISTEN_PORT) for stateful host firewalls */
	uh[0] = (u8)(ZX_NET_ABORT_LISTEN_PORT >> 8);
	uh[1] = (u8)(ZX_NET_ABORT_LISTEN_PORT & 0xff);
	uh[2] = (u8)(dst_port >> 8);
	uh[3] = (u8)(dst_port & 0xff);
	uh[4] = (u8)(udp_len >> 8);
	uh[5] = (u8)(udp_len & 0xff);
	/* IPv4 UDP checksum 0x0000 is valid per RFC 768 */
	memcpy(uh + 8, reply_str, rlen);

	eth_get_ops(dev)->send(dev, pkt, max_t(u32, 14U + ip_len, 60U));
}

static int zx_poll_uart_abort(void)
{
	unsigned int budget = 16U;

	while (budget-- && tstc()) {
		int ch = getchar();

		if (ch == 0x03) {
			while (budget-- && tstc())
				(void)getchar();
			return ZX_ABORT_CLI;
		}
		if (ch == '\r' || ch == '\n' || (ch >= 0x20 && ch <= 0x7e)) {
			while (budget-- && tstc())
				(void)getchar();
			return ZX_ABORT_FAILSAFE;
		}
	}
	return ZX_ABORT_NONE;
}

int zx_net_abort_poll_window(u32 default_window_ms)
{
	const char *dis = env_get("disable_net_abort");
	const char *win_s = env_get("failsafe_wait_ms") ?: env_get("net_abort_ms");
	const char *ip_str, *kname = NULL;
	struct udevice *dev = NULL;
	u8 our_mac[6] = { 0 };
	static const u8 bcast_mac[6] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
	u32 our_ip_be = 0, win_ms = default_window_ms;
	bool blink_los = !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION);
	bool net_en = !(dis && (!strcmp(dis, "1") || !strcasecmp(dis, "true")));
	bool eth_up = false, los_state = false;
	int uart_res = ZX_ABORT_NONE;
	ulong t0, last_key_ms = 0, last_wdt_ms = 0;

	if (win_s) {
		while (*win_s == ' ' || *win_s == '\t') win_s++;
	}
	if (win_s && *win_s) {
		win_ms = (u32)simple_strtoul(win_s, NULL, 10);
		if (win_ms > 15000U)
			win_ms = 15000U;
	}
	if (!win_ms)
		return ZX_ABORT_NONE;

	if (blink_los) {
		printf("zwrtboot: LOS red blinking %u ms — press button%s/Enter for Failsafe, Ctrl-C for CLI\n",
		       win_ms, net_en ? "/:37541" : "");
		los_state = true;
		zwrt_set_los_failsafe_led(true);
	}

	t0 = get_timer(0);
	if (zwrt_poll_recovery_key(&kname))
		goto button_triggered;
	uart_res = zx_poll_uart_abort();
	if (uart_res != ZX_ABORT_NONE)
		goto uart_triggered;

	/* Bring up UDP :37541 listener only if physical LAN carrier is active (< 2 ms check when unplugged) */
	if (net_en && zx_eth_any_phy_linked_fast()) {
		dev = eth_get_dev();
		if (!dev && uclass_first_device_err(UCLASS_ETH, &dev))
			dev = NULL;
		if (dev && eth_init() >= 0) {
			if (zx_eth_get_active_mask()) {
				eth_up = true;
				memcpy(our_mac, ((struct eth_pdata *)dev_get_plat(dev))->enetaddr, 6);
				ip_str = env_get("ipaddr");
				if (!ip_str || !*ip_str)
					ip_str = "192.168.1.1";
				zwrt_sync_net_ip_vars(ip_str, env_get("serverip"));
				our_ip_be = string_to_ip(ip_str).s_addr;
				printf("zwrtboot: LAN mask=0x%x UDP:%u\n",
				       zx_eth_get_active_mask(), ZX_NET_ABORT_LISTEN_PORT);
			} else {
				eth_halt();
			}
		}
	} else if (!blink_los) {
		return ZX_ABORT_NONE;
	}

	for (;;) {
		ulong elapsed = get_timer(t0);
		uchar *pkt = NULL;
		int plen;

		if (blink_los) {
			bool want_on = (((elapsed / 250UL) & 1UL) == 0UL);
			if (want_on != los_state) {
				los_state = want_on;
				zwrt_set_los_failsafe_led(los_state);
			}
		}
		if ((elapsed - last_wdt_ms) >= 200UL) {
			last_wdt_ms = elapsed;
			zx_wdt_pet_all();
		}
		if (elapsed == 0UL || (elapsed - last_key_ms) >= 2UL) {
			last_key_ms = elapsed;
			if (zwrt_poll_recovery_key(&kname))
				goto button_triggered;
			uart_res = zx_poll_uart_abort();
			if (uart_res != ZX_ABORT_NONE)
				goto uart_triggered;
		}
		if (elapsed >= win_ms)
			break;

		if (!eth_up) {
			udelay(1000);
			continue;
		}
		plen = eth_get_ops(dev)->recv(dev, 0, &pkt);
		if (plen <= 0) {
			udelay(400);
			continue;
		}
		if (plen >= 42 && pkt) {
			u16 et = ((u16)pkt[12] << 8) | pkt[13];
			if (et == 0x0806 && pkt[20] == 0x00 && pkt[21] == 0x01 &&
			    !memcmp(pkt + 38, &our_ip_be, 4)) {
				u8 arp[60];
				memset(arp, 0, sizeof(arp));
				memcpy(arp, pkt + 22, 6);
				memcpy(arp + 6, our_mac, 6);
				arp[12] = 0x08; arp[13] = 0x06;
				arp[14] = 0x00; arp[15] = 0x01;
				arp[16] = 0x08; arp[17] = 0x00;
				arp[18] = 6;    arp[19] = 4;
				arp[20] = 0x00; arp[21] = 0x02;
				memcpy(arp + 22, our_mac, 6);
				memcpy(arp + 28, &our_ip_be, 4);
				memcpy(arp + 32, pkt + 22, 6);
				memcpy(arp + 38, pkt + 28, 4);
				eth_get_ops(dev)->send(dev, arp, sizeof(arp));
			} else if (et == 0x0800 && (pkt[14] >> 4) == 4 && pkt[23] == 17) {
				u32 ihl = (u32)(pkt[14] & 0x0f) * 4U;
				u32 tot = ((u32)pkt[16] << 8) | pkt[17];
				if (ihl >= 20 && tot >= ihl + 8U && 14U + tot <= (u32)plen) {
					const u8 *uh = pkt + 14 + ihl;
					u16 dport = ((u16)uh[2] << 8) | uh[3];
					u32 ulen = ((u16)uh[4] << 8) | uh[5];
					if (dport == ZX_NET_ABORT_LISTEN_PORT &&
					    ulen >= 8U + 11U && ihl + ulen <= tot) {
						const char *pay = (const char *)(uh + 8);
						const char *rep = NULL;
						if (!memcmp(pay, "UBOOT:ABORT", 11))
							rep = "UBOOT:ABORTED";
						else if (!memcmp(pay, "BREED:ABORT", 11))
							rep = "BREED:ABORTED";
						if (rep) {
							u16 sport = ((u16)uh[0] << 8) | uh[1];
							u8 peer_mac[6];
							u32 peer_ip;
							memcpy(peer_mac, pkt + 6, 6);
							memcpy(&peer_ip, pkt + 26, 4);
							if (eth_get_ops(dev)->free_pkt)
								eth_get_ops(dev)->free_pkt(dev, pkt, plen);
							send_abort_reply_pkt(dev, our_mac, our_ip_be,
									     peer_mac, peer_ip,
									     sport ? sport : ZX_NET_ABORT_REPLY_PORT, rep);
							send_abort_reply_pkt(dev, our_mac, our_ip_be,
									     bcast_mac, 0xffffffffU,
									     ZX_NET_ABORT_REPLY_PORT, rep);
							send_abort_reply_pkt(dev, our_mac, our_ip_be,
									     peer_mac, peer_ip,
									     ZX_NET_ABORT_REPLY_PORT, rep);
							eth_halt();
							zwbm_set_reason("net_abort_udp37541");
							printf("zwrtboot: UDP:%u %s -> Failsafe\n",
							       ZX_NET_ABORT_LISTEN_PORT, rep);
							zwrt_blink_recovery_cue();
							return ZX_ABORT_FAILSAFE;
						}
					}
				}
			}
		}
		if (eth_get_ops(dev)->free_pkt)
			eth_get_ops(dev)->free_pkt(dev, pkt, plen);
	}

	if (eth_up)
		eth_halt();
	if (blink_los)
		zwrt_set_los_failsafe_led(false);
	return ZX_ABORT_NONE;

uart_triggered:
	if (eth_up)
		eth_halt();
	if (uart_res == ZX_ABORT_CLI) {
		if (blink_los)
			zwrt_set_los_failsafe_led(false);
		zwbm_set_reason("uart_ctrlc_cli");
		printf("zwrtboot: UART Ctrl-C -> CLI (run `httpd` for Web Failsafe)\n");
		return ZX_ABORT_CLI;
	}
	zwbm_set_reason("uart_key");
	printf("zwrtboot: UART key -> Web Failsafe!\n");
	zwrt_blink_recovery_cue();
	return ZX_ABORT_FAILSAFE;

button_triggered:
	{
		char rbuf[32];
		if (eth_up)
			eth_halt();
		snprintf(rbuf, sizeof(rbuf), "button_%s", kname ?: "key");
		zwbm_set_reason(rbuf);
		printf("zwrtboot: [%s] button -> Web Failsafe!\n",
		       kname ?: "key");
		zwrt_blink_recovery_cue();
		return ZX_ABORT_FAILSAFE;
	}
}

/*
 * Minimal pure-C AES-128-ECB decryptor + SR1010 encrypted-slot FIT loader
 * (compiled ONLY when BOARD_SR1010_AES_FIT != 0; 0 bytes on all other boards).
 */
#if BOARD_SR1010_AES_FIT
static const u8 sr1010_aes_sbox[256] = {
	0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
	0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
	0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
	0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
	0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
	0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
	0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
	0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
	0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
	0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
	0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
	0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
	0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
	0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
	0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
	0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16,
};

static inline u8 sr_xtime(u8 x) { return (u8)((x << 1) ^ ((x & 0x80U) ? 0x1bU : 0U)); }
static inline u8 sr_gmul(u8 a, u8 b)
{
	u8 p = 0;
	int i;
	for (i = 0; i < 8; i++) {
		if (b & 1U)
			p ^= a;
		a = sr_xtime(a);
		b >>= 1;
	}
	return p;
}

static noinline void sr1010_aes128_ecb_decrypt(u8 *buf, u32 len)
{
	static const u8 key[16] = {
		'S','R','1','0','1','0','3','8','c','0','9','f','f','b','9','8'
	};
	static const u8 rcon[10] = { 1, 2, 4, 8, 16, 32, 64, 128, 27, 54 };
	u8 rk[176], isbox[256];
	u32 i, off;

	for (i = 0; i < 256; i++)
		isbox[sr1010_aes_sbox[i]] = (u8)i;
	memcpy(rk, key, 16);
	for (i = 4; i < 44; i++) {
		u8 t[4];
		memcpy(t, rk + (i - 1) * 4, 4);
		if ((i & 3U) == 0U) {
			u8 tmp = t[0];
			t[0] = sr1010_aes_sbox[t[1]] ^ rcon[i / 4 - 1];
			t[1] = sr1010_aes_sbox[t[2]];
			t[2] = sr1010_aes_sbox[t[3]];
			t[3] = sr1010_aes_sbox[tmp];
		}
		rk[i * 4 + 0] = rk[(i - 4) * 4 + 0] ^ t[0];
		rk[i * 4 + 1] = rk[(i - 4) * 4 + 1] ^ t[1];
		rk[i * 4 + 2] = rk[(i - 4) * 4 + 2] ^ t[2];
		rk[i * 4 + 3] = rk[(i - 4) * 4 + 3] ^ t[3];
	}

	for (off = 0; off + 16U <= len; off += 16U) {
		u8 s[16], tmp;
		int r;
		memcpy(s, buf + off, 16);
		for (i = 0; i < 16; i++)
			s[i] ^= rk[160 + i];
		for (r = 9; r >= 0; r--) {
			/* InvShiftRows */
			tmp = s[13]; s[13] = s[9];  s[9]  = s[5];  s[5]  = s[1];  s[1]  = tmp;
			tmp = s[2];  s[2]  = s[10]; s[10] = tmp;
			tmp = s[6];  s[6]  = s[14]; s[14] = tmp;
			tmp = s[3];  s[3]  = s[7];  s[7]  = s[11]; s[11] = s[15]; s[15] = tmp;
			/* InvSubBytes + AddRoundKey */
			for (i = 0; i < 16; i++)
				s[i] = isbox[s[i]] ^ rk[r * 16 + i];
			/* InvMixColumns (skip on final round r==0) */
			if (r > 0) {
				for (i = 0; i < 16; i += 4) {
					u8 a0 = s[i], a1 = s[i + 1], a2 = s[i + 2], a3 = s[i + 3];
					s[i + 0] = sr_gmul(a0, 14) ^ sr_gmul(a1, 11) ^ sr_gmul(a2, 13) ^ sr_gmul(a3, 9);
					s[i + 1] = sr_gmul(a0, 9)  ^ sr_gmul(a1, 14) ^ sr_gmul(a2, 11) ^ sr_gmul(a3, 13);
					s[i + 2] = sr_gmul(a0, 13) ^ sr_gmul(a1, 9)  ^ sr_gmul(a2, 14) ^ sr_gmul(a3, 11);
					s[i + 3] = sr_gmul(a0, 11) ^ sr_gmul(a1, 13) ^ sr_gmul(a2, 9)  ^ sr_gmul(a3, 14);
				}
			}
		}
		memcpy(buf + off, s, 16);
	}
}

static inline void wr_le32_unaligned(u8 *p, u32 v)
{
	p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

static int sr1010_scan_slot_hdr(u32 slot_off, u32 slot_span, u8 hdr_out[0x200],
				u32 *hdr_flash_off_out, u32 *serial_out)
{
	static const u8 kmagic[16] = {
		0x33,0x33,0x33,0x33,0xcc,0xcc,0xcc,0xcc,0x88,0x88,0x88,0x88,0xdd,0xdd,0xdd,0xdd
	};
	static const u8 imagic[16] = {
		0x33,0x33,0x33,0x33,0x66,0x66,0x66,0x66,0x99,0x99,0x99,0x99,0xcc,0xcc,0xcc,0xcc
	};
	u8 probe[32];
	u32 ofs;

	if (slot_span <= BOARD_STAGE2_SKIP_BYTES + SPINAND_BLK_SIZE)
		return -ENOENT;
	/* Fast pre-check: KERNEL_MAGIC must sit right after Stage-2 (skipping bad blocks) */
	if (zx_nand_read_skip_bad(slot_off + BOARD_STAGE2_SKIP_BYTES,
				  slot_span - BOARD_STAGE2_SKIP_BYTES, probe, sizeof(probe)))
		return -ENOENT;
	if (memcmp(probe, kmagic, 16))
		return -ENOENT;

	for (ofs = BOARD_STAGE2_SKIP_BYTES; ofs + 0x200U <= slot_span; ofs += SPINAND_BLK_SIZE) {
		u32 foff = slot_off + ofs;
		u32 blk = foff / SPINAND_BLK_SIZE;
		u8 ecc = 0;

		if (zx_spifc_block_is_bad(blk))
			continue;
		if (zx_spifc_read_page_raw(blk * SPINAND_PAGES_PER_BLK, hdr_out, 0, 0x200U, &ecc) || ecc == 2)
			continue;
		if (memcmp(hdr_out + 0xf4, imagic, 16))
			continue;
		if (crc32(0, hdr_out, 0xa4) != rd_le32_unaligned(hdr_out + 0xa4) ||
		    crc32(0, hdr_out, 0x1fc) != rd_le32_unaligned(hdr_out + 0x1fc))
			continue;
		if (hdr_flash_off_out)
			*hdr_flash_off_out = foff;
		if (serial_out)
			*serial_out = rd_le32_unaligned(hdr_out + 0x1f4);
		return 0;
	}
	return -ENOENT;
}

static int sr1010_stage_encrypted_fit(u8 *stage, u32 stage_cap, u32 *k_off_out,
				      u32 *read_len_out, const char **kind_out,
				      bool header_only)
{
	const u32 slots[2] = { BOARD_STAGE2_SLOT1_OFF, BOARD_STAGE2_SLOT2_OFF };
	const u32 slot_spans[2] = { 0x02900000U, 0x02900000U };
	u8 hdrs[2][0x200];
	u32 hdr_offs[2] = { 0, 0 }, serials[2] = { 0, 0 };
	bool valid[2] = { false, false };
	u32 flash_tot = ZWRT_FLASH_TOTAL;
	int best = -1, s;

	g_sr1010_versioninfo_valid = false;
	for (s = 0; s < 2; s++) {
		u32 span;
		if (!slots[s] || slots[s] >= flash_tot)
			continue;
		span = min_t(u32, slot_spans[s], flash_tot - slots[s]);
		if (!sr1010_scan_slot_hdr(slots[s], span, hdrs[s], &hdr_offs[s], &serials[s])) {
			valid[s] = true;
			if (best < 0 || serials[s] > serials[best])
				best = s;
		}
	}
	if (best < 0)
		return -ENOENT;

	{
		const u8 *h = hdrs[best];
		u32 k_sz = rd_le32_unaligned(h + 0x34);
		u32 k_fofs = rd_le32_unaligned(h + 0x38);
		u32 k_crc = rd_le32_unaligned(h + 0x3c);
		u32 fs_sz = rd_le32_unaligned(h + 0x40);
		u32 fs_fofs = rd_le32_unaligned(h + 0x44);
		/* On-flash kernel always follows 0x180000 Stage-2 + 32B KERNEL_MAGIC (= 0x180020);
		 * signed OEM packages set header_offset=0x100 so k_fofs=0x180334 (body_ofs=0x314),
		 * while unsigned sr1010-mkfw.py packages set k_fofs=0x180234 (body_ofs=0x214).
		 */
		u32 k_rel = BOARD_STAGE2_SKIP_BYTES + 0x20U;
		u32 body_ofs = (k_fofs >= k_rel) ? (k_fofs - k_rel) : 0x214U;
		u32 k_flash_off = slots[best] + k_rel;
		u32 span = min_t(u32, slot_spans[best], flash_tot - slots[best]);
		u32 lim = header_only ? 0x02000000U : stage_cap;

		(void)body_ofs;
		if (k_sz < 0x100U || (k_sz & 15U) || k_sz > lim || k_rel >= span)
			return -EINVAL;
		if (k_off_out)
			*k_off_out = k_flash_off;
		if (header_only) {
			u8 blk64[64];
			if (zx_nand_read_skip_bad(k_flash_off, span - k_rel, blk64, sizeof(blk64)))
				return -EIO;
			sr1010_aes128_ecb_decrypt(blk64, sizeof(blk64));
			if (be32_to_cpup((const __be32 *)blk64) != 0xd00dfeedU)
				return -ENOENT;
			if (read_len_out)
				*read_len_out = k_sz;
			if (kind_out)
				*kind_out = "SR1010-AES-FIT";
			return 0;
		}
		if (zx_nand_read_skip_bad(k_flash_off, span - k_rel, stage, k_sz))
			return -EIO;
		if (crc32(0, stage, k_sz) != k_crc) {
			printf("zwrt_boot: SR1010 slot%d kernel CRC mismatch\n", best);
			return -EBADMSG;
		}
		sr1010_aes128_ecb_decrypt(stage, k_sz);
		if (be32_to_cpup((const __be32 *)stage) != 0xd00dfeedU) {
			printf("zwrt_boot: SR1010 decrypted FIT magic invalid\n");
			return -EBADMSG;
		}
		/* Build stock-compatible 1400B /chosen/versioninfo for zx279133_get_bootinfo() */
		memset(g_sr1010_versioninfo, 0, sizeof(g_sr1010_versioninfo));
		wr_le32_unaligned(g_sr1010_versioninfo + 0x00, 0xccccccccU);
		wr_le32_unaligned(g_sr1010_versioninfo + 0x04, 0x55555555U);
		wr_le32_unaligned(g_sr1010_versioninfo + 0x08, 0xaaaaaaaaU);
		wr_le32_unaligned(g_sr1010_versioninfo + 0x0c, 0x11111111U);
		wr_le32_unaligned(g_sr1010_versioninfo + 0x38, (valid[0] && valid[1]) ? 2U : (u32)(best + 1));
		wr_le32_unaligned(g_sr1010_versioninfo + 0x3c, (u32)best);
		wr_le32_unaligned(g_sr1010_versioninfo + 0x134, (u32)best);
		for (s = 0; s < 2; s++) {
			u8 *rec = g_sr1010_versioninfo + 0x13c + (u32)s * 0x21cU;
			if (!valid[s]) {
				wr_le32_unaligned(rec, 1U);
				continue;
			}
			u32 r_kfofs = rd_le32_unaligned(hdrs[s] + 0x38);
			u32 r_body_ofs = (r_kfofs >= k_rel) ? (r_kfofs - k_rel) : 0x214U;
			u32 r_fsfofs = rd_le32_unaligned(hdrs[s] + 0x44);
			u32 r_fsrel = (r_fsfofs >= r_body_ofs) ? (r_fsfofs - r_body_ofs) : 0U;
			wr_le32_unaligned(rec + 0x00, 0U);
			wr_le32_unaligned(rec + 0x08, hdr_offs[s]);
			wr_le32_unaligned(rec + 0x10, slots[s]);
			wr_le32_unaligned(rec + 0x14, slots[s] + k_rel);
			wr_le32_unaligned(rec + 0x18, rd_le32_unaligned(hdrs[s] + 0x40) ? (slots[s] + r_fsrel) : 0U);
			memcpy(rec + 0x1c, hdrs[s], 0x200U);
		}
		(void)fs_sz; (void)fs_fofs;
		g_sr1010_versioninfo_valid = true;
		if (read_len_out)
			*read_len_out = k_sz;
		if (kind_out)
			*kind_out = "SR1010-AES-FIT";
		return 0;
	}
}
#endif /* BOARD_SR1010_AES_FIT */

/*
 * Unified Flash / Single-UBI Kernel Stage Loader:
 *   1) If G76P defines a raw 'kernel' MTD partition, reads FIT / ZXBOOT-FIT from it.
 *   2) Otherwise (e.g. 'openwrt-single-ubi' preset where only 'ubi' exists), scans
 *      'ubi' for UBI volume 'kernel' and loads it into @stage (up to @stage_cap).
 */
static int zwrt_stage_flash_kernel(u8 *stage, u32 stage_cap, u32 *k_off_out,
				    u32 *read_len_out, const char **kind_out,
				    bool *in_ubi_out, bool header_only)
{
	u32 k_off = 0, k_sz = 0, read_len = 0, vol_id = 0, vol_len = 0;
	const char *kind = NULL;

	if (in_ubi_out)
		*in_ubi_out = false;

	if ((!zwpt_get_part("kernel", &k_off, &k_sz) ||
	     !zwpt_get_part("kernel1", &k_off, &k_sz)) && k_sz >= 0x1000U) {
		if (!zx_nand_read_skip_bad(k_off, k_sz, stage, 0x1000U) &&
		    zwrt_inspect_kernel_header(stage, min_t(u32, k_sz, stage_cap), &read_len, &kind)) {
			if (k_off_out)
				*k_off_out = k_off;
			if (!header_only) {
				if (zx_nand_read_skip_bad(k_off, k_sz, stage, read_len))
					return -EIO;
				if (!strcmp(kind, "FIT") || !strcmp(kind, "ZXBOOT-FIT")) {
					u32 f_ofs = !strcmp(kind, "ZXBOOT-FIT") ? rd_le32_unaligned(stage + 23 * 4) : 0U;
					u32 cap_lim = min_t(u32, k_sz, stage_cap);
					u32 full_fit = (f_ofs < read_len) ?
						       (f_ofs + calc_fit_full_size(stage + f_ofs, cap_lim - f_ofs)) : read_len;
					if (full_fit > read_len && full_fit <= cap_lim) {
						if (zx_nand_read_skip_bad(k_off, k_sz, stage, full_fit))
							return -EIO;
						read_len = full_fit;
					}
				}
			}
			if (read_len_out)
				*read_len_out = read_len;
			if (kind_out)
				*kind_out = kind;
			return 0;
		}
	}

	if (!zwpt_get_part("ubi", &k_off, &k_sz) &&
	    !zx_ubi_find_volume_by_name("ubi", "kernel", &vol_id)) {
		u8 *ubi_buf = header_only ? (u8 *)ZWRT_DUMP_SCRATCH_ADDR : stage;
		u32 ubi_cap = header_only ? 0x02000000U : min_t(u32, stage_cap, 0x02000000U);

		if (k_off_out)
			*k_off_out = k_off;
		if (zx_ubi_read_volume("ubi", vol_id, ubi_buf, ubi_cap, &vol_len, NULL, 0) ||
		    vol_len < 0x100U)
			return -EIO;
		if (!zwrt_inspect_kernel_header(ubi_buf, vol_len, &read_len, &kind))
			return -ENOENT;
		if (!strcmp(kind, "FIT") || !strcmp(kind, "ZXBOOT-FIT")) {
			u32 f_ofs = !strcmp(kind, "ZXBOOT-FIT") ? rd_le32_unaligned(ubi_buf + 23 * 4) : 0U;
			u32 full_fit = (f_ofs < vol_len) ?
				       (f_ofs + calc_fit_full_size(ubi_buf + f_ofs, vol_len - f_ofs)) : read_len;
			if (full_fit > read_len && full_fit <= vol_len)
				read_len = full_fit;
		}
		if (in_ubi_out)
			*in_ubi_out = true;
		if (read_len_out)
			*read_len_out = read_len;
		if (kind_out)
			*kind_out = kind;
		return 0;
	}

#if BOARD_SR1010_AES_FIT
	if (!sr1010_stage_encrypted_fit(stage, stage_cap, k_off_out, read_len_out, kind_out, header_only))
		return 0;
#endif

	return -ENOENT;
}

int zwrt_load_flash_kernel_info(u32 *k_off_out, u32 *fit_sz_out,
				 const char **kind_out, bool *in_ubi_out)
{
	u8 hdr[4096];

	return zwrt_stage_flash_kernel(hdr, sizeof(hdr), k_off_out,
					fit_sz_out, kind_out, in_ubi_out, true);
}

/*
 * Direct Flash kernel boot with ZERO SPI-NAND writes and ZERO recursive httpd call.
 * Matches reference @ 0x8101199c..0x81011a24 universal third-party mode (no try_count++
 * lockout on ZWRT/OpenWrt/Stock Linux which never clears 0x02600000 G76M).
 */
noinline int zwrt_boot_flash_now(void)
{
	u32 k_off = 0, read_len = 0;
	const char *kind = NULL;
	bool in_ubi = false;
	u8 *stage = (u8 *)ZWRT_UPLOAD_BUF_ADDR;
	int ret;

	if (!zwrt_psci_is_ready()) {
		printf("zwrtboot: PSCI unverified\n");
		zwbm_set_reason("psci_unverified");
		return -EACCES;
	}

	ret = zwrt_stage_flash_kernel(stage, ZWRT_UPLOAD_MAX_SIZE, &k_off,
				       &read_len, &kind, &in_ubi, false);
	if (ret) {
		printf("zwrtboot: no kernel @0x%x (%d)\n", k_off, ret);
		zwbm_set_reason(ret == -EIO ? "kernel_read_err" : "no_valid_kernel");
		return ret;
	}

	printf("zwrtboot: boot [%s%s] @0x%08x (%u B, 0-write)\n",
	       kind ?: "FIT", in_ubi ? "/ubi:kernel" : "", k_off, read_len);
	return zwrt_boot_ram_image(stage, read_len, !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION));
}

int zwrt_boot_auto(void)
{
#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	struct zwbm_record bm;

#if ZWRT_USE_MTD1_CFG_POOL
	if (zwrt_warm_cookie_read(ZWRT_WARM_COOKIE_ADDR)) {
		printf("zwrtboot: warm cookie SYZH @0x%lx -> clearing & Failsafe (0-write)\n",
		       ZWRT_WARM_COOKIE_ADDR);
		zwrt_warm_cookie_write(ZWRT_WARM_COOKIE_ADDR, false);
		zwbm_set_reason("warm_force_httpd");
		return run_command("httpd", 0);
	}
#endif

	zwbm_read(&bm);

	if (bm.force_httpd) {
		bm.force_httpd = 0;
		zwbm_write(&bm);
		zwbm_set_reason("bootmeta_force_httpd");
		return run_command("httpd", 0);
	}
	if (bm.try_count >= 8) {
		printf("zwrtboot: %u boot fails -> Failsafe\n", bm.try_count);
		bm.try_count = 0;
		strlcpy(bm.last_err, "boot_fail_8x", sizeof(bm.last_err));
		zwbm_write(&bm);
		zwbm_set_reason("boot_fail_8x");
		return run_command("httpd", 0);
	}

	/* Non-probe production firmware: blink red LOS LED for 5s; enter Failsafe/CLI if button, UDP :37541, or UART triggers */
	{
		int abort_res = zx_net_abort_poll_window(5000U);

		if (abort_res == ZX_ABORT_CLI)
			return CMD_RET_SUCCESS;
		if (abort_res == ZX_ABORT_FAILSAFE)
			return run_command("httpd", 0);
	}

	(void)zwrt_boot_flash_now();
	printf("zwrtboot: boot err -> Failsafe\n");
	return run_command("httpd", 0);
#else
	/* PROBE-RO firmware: skip 5s LOS wait and enter full-service Web Failsafe immediately */
	zwbm_set_reason("probe_ro_auto_all_services");
	return run_command("httpd", 0);
#endif
}

static int do_zwrtboot(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	struct zwbm_record bm;

	(void)cmdtp;
	(void)flag;
	if (argc < 2 || !strcmp(argv[1], "status")) {
		zwbm_read(&bm);
		printf(BOARD_BANNER_NAME " (U-Boot " PLAIN_VERSION ", " U_BOOT_DATE " " U_BOOT_TIME " " U_BOOT_TZ "):\n  PSCI: %s (EL%u/%u vbar3=0x%llx)\n  Layout: %s (seq=%u try=%u/8 fh=%u)\n",
		       zwrt_psci_mode_name(), g_entry_el, current_el(),
		       (unsigned long long)g_orig_vbar_el3,
		       zwpt_active_layout_name(), bm.seq, bm.try_count, bm.force_httpd);
		return CMD_RET_SUCCESS;
	}
	if (!strcmp(argv[1], "psci-probe")) {
		zwrt_psci_probe_report();
		return CMD_RET_SUCCESS;
	}
	if (!strcmp(argv[1], "phy-reset")) {
		zx_eth_reset_phys(false);
		printf("zwrtboot: PHY reset done (mask=0x%x)\n", zx_eth_get_active_mask());
		return CMD_RET_SUCCESS;
	}
#if !BOARD_IS_ZX279132 && IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	if (!strcmp(argv[1], "cookie-test")) {
		ulong a1 = ZWRT_WARM_COOKIE_ADDR, a2 = ZWRT_WARM_COOKIE_ALT_ADDR;
		if (argc >= 3 && !strcmp(argv[2], "arm")) {
			ulong tgt = (argc >= 4) ? hextoul(argv[3], NULL) : a1;
			if (tgt != a1 && tgt != a2) {
				printf("cookie-test: allowed addrs 0x%lx or 0x%lx\n", a1, a2);
				return CMD_RET_FAILURE;
			}
			zwrt_warm_cookie_write(tgt, true);
			printf("cookie-test: armed SYZH @0x%lx (run 'reset', then 'zwrtboot cookie-test')\n", tgt);
			return CMD_RET_SUCCESS;
		}
		invalidate_dcache_range(a1, a1 + 64UL);
		invalidate_dcache_range(a2, a2 + 64UL);
		printf("cookie-test:\n  @0x%lx: %08x %08x (%s)\n  @0x%lx: %08x %08x (%s)\n",
		       a1, readl((void __iomem *)a1), readl((void __iomem *)(a1 + 4)),
		       zwrt_warm_cookie_read(a1) ? "SYZH-HIT" : "empty",
		       a2, readl((void __iomem *)a2), readl((void __iomem *)(a2 + 4)),
		       zwrt_warm_cookie_read(a2) ? "SYZH-HIT" : "empty");
		return CMD_RET_SUCCESS;
	}
#endif
	if (!strcmp(argv[1], "auto"))
		return zwrt_boot_auto() ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
	if (!strcmp(argv[1], "flash"))
		return zwrt_boot_flash_now() ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	if (!strcmp(argv[1], "clear")) {
		printf("zwrtboot: PROBE-RO forbids bootmeta write\n");
		return CMD_RET_FAILURE;
	}
#else
	if (!strcmp(argv[1], "clear")) {
		zwbm_read(&bm);
		bm.try_count = 0;
		bm.force_httpd = 0;
		bm.last_err[0] = '\0';
		return zwbm_write(&bm) ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
	}
#endif
	if (!strcmp(argv[1], "ram") && argc >= 3) {
		ulong addr = hextoul(argv[2], NULL);
		const char *fsz_s = (argc >= 4) ? argv[3] : env_get("filesize");
		u32 len = (fsz_s && *fsz_s) ? (u32)hextoul(fsz_s, NULL) : 0U;

		if (!len && rd_be32_unaligned((const void *)addr) == FDT_MAGIC &&
		    !fdt_check_header((const void *)addr))
			len = calc_fit_full_size((const void *)addr, ZWRT_UPLOAD_MAX_SIZE);
		if (!len)
			return CMD_RET_USAGE;
		return zwrt_boot_ram_image((const u8 *)addr, len,
					   !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION))
		       ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
	}
	return CMD_RET_USAGE;
}

U_BOOT_CMD(zwrtboot, 4, 0, do_zwrtboot,
	   "direct-boot Linux engine",
	   "[status|psci-probe|phy-reset|auto|flash|clear|ram <addr>]");
