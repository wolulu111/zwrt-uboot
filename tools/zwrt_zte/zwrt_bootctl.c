// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * zwrt-bootctl: Disassembly-Free Linux Userspace Bootmeta Controller
 * for ZWRT / OpenWrt / OEM Linux on ZTE ZX279133 & ZX279132 ONUs.
 *
 * Writes or inspects CRC32-signed `struct zwbm_record` ("ZWBM" v1) in:
 *   1) Dedicated `bootmeta` MTD partition (e.g. ZX279132 G7615 V1 @ 0x01900000), OR
 *   2) Tail 1 MiB (`size - 0x100000`) of `kernel` MTD partition (ZX279133 models),
 *      with strict live-kernel FIT / ZXBOOT byte-span overlap refusal (`-ENOSPC`)
 *      so running `zwrt-boot recovery && reboot` enters U-Boot `httpd` Web Recovery
 *      on the next boot with zero risk of corrupting an oversized kernel image.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <mtd/mtd-user.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define SPINAND_DEF_PAGE_SIZE 2048U
#define SPINAND_MAX_PAGE_SIZE 4096U
#define SPINAND_DEF_BLK_SIZE  0x20000U
#define ZWRT_BOOTMETA_SIZE    0x100000U
#define ZWRT_ZWBM_MAX_BLKS    4U
#define FDT_MAGIC_BE          0xd00dfeedU

struct zwbm_record {
	char     magic[4];
	uint32_t version;
	uint32_t seq;
	uint8_t  active_slot;
	uint8_t  try_count;
	uint8_t  force_httpd;
	uint8_t  reserved0;
	char     last_err[40];
	uint32_t crc32;
} __attribute__((packed));

typedef char zwbm_size_check[(sizeof(struct zwbm_record) == 60) ? 1 : -1];

static uint32_t rd_be32(const void *p)
{
	const uint8_t *b = (const uint8_t *)p;
	return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
	       ((uint32_t)b[2] << 8) | b[3];
}

static uint32_t rd_le32(const void *p)
{
	const uint8_t *b = (const uint8_t *)p;
	return ((uint32_t)b[3] << 24) | ((uint32_t)b[2] << 16) |
	       ((uint32_t)b[1] << 8) | b[0];
}

static void wr_le32(void *p, uint32_t v)
{
	uint8_t *b = (uint8_t *)p;
	b[0] = (uint8_t)(v & 0xffU);
	b[1] = (uint8_t)((v >> 8) & 0xffU);
	b[2] = (uint8_t)((v >> 16) & 0xffU);
	b[3] = (uint8_t)((v >> 24) & 0xffU);
}

static uint32_t ieee_crc32(const void *data, size_t len)
{
	const uint8_t *p = (const uint8_t *)data;
	uint32_t crc = 0xffffffffU;
	size_t i;
	int bit;

	for (i = 0; i < len; i++) {
		crc ^= p[i];
		for (bit = 0; bit < 8; bit++)
			crc = (crc >> 1) ^ ((crc & 1U) ? 0xedb88320U : 0U);
	}
	return ~crc;
}

/* Minimal FDT property walker to calculate external FIT `data-offset`/`data-position` + `data-size` span */
static uint32_t calc_fdt_fit_full_span(const uint8_t *fdt, uint32_t buf_avail)
{
	uint32_t tot_sz, off_struct, size_struct, off_strings, size_strings;
	uint32_t base_aligned, max_end, pos;
	int depth = 0, in_images = 0;
	uint32_t cur_data_off = 0, cur_data_pos = 0, cur_data_sz = 0;
	bool has_off = false, has_pos = false, has_sz = false;

	if (buf_avail < 40U || rd_be32(fdt) != FDT_MAGIC_BE)
		return 0;
	tot_sz       = rd_be32(fdt + 4);
	off_struct   = rd_be32(fdt + 8);
	off_strings  = rd_be32(fdt + 12);
	size_strings = rd_be32(fdt + 32);
	size_struct  = rd_be32(fdt + 36);
	if (tot_sz < 64U || off_struct >= buf_avail)
		return tot_sz;

	base_aligned = (tot_sz + 3U) & ~3U;
	max_end      = tot_sz;
	pos          = off_struct;

	while (pos + 4U <= buf_avail && pos < off_struct + size_struct) {
		uint32_t tag = rd_be32(fdt + pos);
		pos += 4U;
		if (tag == 1U) { /* FDT_BEGIN_NODE */
			const char *nm = (const char *)(fdt + pos);
			size_t sl = strnlen(nm, buf_avail - pos);
			depth++;
			if (depth == 2 && !strcmp(nm, "images"))
				in_images = 1;
			else if (depth == 3 && in_images) {
				has_off = has_pos = has_sz = false;
			}
			pos += ((uint32_t)sl + 4U) & ~3U;
		} else if (tag == 2U) { /* FDT_END_NODE */
			if (depth == 3 && in_images && has_sz) {
				uint64_t end64 = 0;
				if (has_pos)
					end64 = (uint64_t)cur_data_pos + cur_data_sz;
				else if (has_off)
					end64 = (uint64_t)base_aligned + cur_data_off + cur_data_sz;
				if (end64 <= 0xffffffffULL && (uint32_t)end64 > max_end)
					max_end = (uint32_t)end64;
			}
			if (depth == 2 && in_images)
				in_images = 0;
			depth--;
		} else if (tag == 3U) { /* FDT_PROP */
			uint32_t plen, nameoff;
			if (pos + 8U > buf_avail)
				break;
			plen    = rd_be32(fdt + pos);
			nameoff = rd_be32(fdt + pos + 4U);
			pos += 8U;
			if (pos + plen > buf_avail)
				break;
			if (depth == 3 && in_images && plen == 4U &&
			    off_strings + nameoff < buf_avail && nameoff < size_strings) {
				const char *pname = (const char *)(fdt + off_strings + nameoff);
				uint32_t v = rd_be32(fdt + pos);
				if (!strcmp(pname, "data-size")) {
					cur_data_sz = v;
					has_sz = true;
				} else if (!strcmp(pname, "data-offset")) {
					cur_data_off = v;
					has_off = true;
				} else if (!strcmp(pname, "data-position")) {
					cur_data_pos = v;
					has_pos = true;
				}
			}
			pos += (plen + 3U) & ~3U;
		} else if (tag == 4U) { /* FDT_NOP */
			continue;
		} else if (tag == 9U) { /* FDT_END */
			break;
		} else {
			break;
		}
	}
	return max_end;
}

struct mtd_target {
	char     dev_path[64];
	char     label[64];
	uint32_t part_size;
	uint32_t erasesize;
	uint32_t writesize;
	uint32_t bm_rel_off;
	uint32_t bm_blks;
	bool     dedicated_bm;
	bool     is_regular_file;
};

static uint32_t target_pages_per_blk(const struct mtd_target *t)
{
	uint32_t ps = t->writesize ? t->writesize : SPINAND_DEF_PAGE_SIZE;
	uint32_t eb = t->erasesize ? t->erasesize : SPINAND_DEF_BLK_SIZE;
	return eb / ps;
}

static uint32_t target_bm_blks(const struct mtd_target *t)
{
	if (t->bm_blks)
		return t->bm_blks;
	uint32_t eb = t->erasesize ? t->erasesize : SPINAND_DEF_BLK_SIZE;
	uint32_t avail = (t->part_size > t->bm_rel_off) ? ((t->part_size - t->bm_rel_off) / eb) : 0U;
	uint32_t cap = ZWRT_BOOTMETA_SIZE / eb;
	if (cap > ZWRT_ZWBM_MAX_BLKS)
		cap = ZWRT_ZWBM_MAX_BLKS;
	if (avail < cap)
		cap = avail;
	return cap ? cap : 1U;
}

static bool block_is_bad(int fd, bool is_file, uint32_t off)
{
	loff_t loff = (loff_t)off;

	if (is_file)
		return false;
	return ioctl(fd, MEMGETBADBLOCK, &loff) > 0;
}

static int erase_one_block(int fd, bool is_file, uint32_t off, uint32_t erasesize, uint32_t writesize)
{
	if (is_file) {
		uint8_t ff[SPINAND_MAX_PAGE_SIZE];
		uint32_t step = writesize ? writesize : SPINAND_DEF_PAGE_SIZE;
		uint32_t done;
		if (step > sizeof(ff))
			step = sizeof(ff);
		memset(ff, 0xff, step);
		for (done = 0; done < erasesize; done += step) {
			if (pwrite(fd, ff, step, (off_t)(off + done)) != (ssize_t)step)
				return -errno;
		}
		return 0;
	} else {
		struct erase_info_user ei;
		ei.start  = off;
		ei.length = erasesize;
		if (ioctl(fd, MEMERASE, &ei) < 0)
			return -errno;
		return 0;
	}
}

static int discover_mtd_target(const char *proc_mtd_path, struct mtd_target *out)
{
	FILE *fp = fopen(proc_mtd_path ? proc_mtd_path : "/proc/mtd", "r");
	char line[256];
	int kern_idx = -1;
	uint32_t kern_sz = 0, kern_erase = 0;
	bool saw_oem_kernel1 = false, saw_single_ubi = false;

	if (!fp)
		return -ENOENT;
	memset(out, 0, sizeof(*out));

	while (fgets(line, sizeof(line), fp)) {
		int idx = -1;
		unsigned int sz = 0, er = 0;
		char *q1, *q2, name[64];

		if (sscanf(line, "mtd%d: %x %x", &idx, &sz, &er) != 3 || idx < 0)
			continue;
		q1 = strchr(line, '"');
		q2 = q1 ? strchr(q1 + 1, '"') : NULL;
		if (!q1 || !q2 || (size_t)(q2 - q1 - 1) >= sizeof(name))
			continue;
		memcpy(name, q1 + 1, (size_t)(q2 - q1 - 1));
		name[q2 - q1 - 1] = '\0';

		if (!strcmp(name, "bootmeta") && er > 0 && sz >= er) {
			fclose(fp);
			snprintf(out->dev_path, sizeof(out->dev_path), "/dev/mtd%d", idx);
			snprintf(out->label, sizeof(out->label), "%s", name);
			out->part_size    = sz;
			out->erasesize    = er ? er : SPINAND_DEF_BLK_SIZE;
			out->writesize    = (out->erasesize >= 0x40000U) ? 4096U : SPINAND_DEF_PAGE_SIZE;
			out->bm_rel_off   = 0U;
			out->dedicated_bm = true;
			out->bm_blks      = target_bm_blks(out);
			return 0;
		}
		if (!strcmp(name, "kernel") && kern_idx < 0) {
			kern_idx   = idx;
			kern_sz    = sz;
			kern_erase = er ? er : SPINAND_DEF_BLK_SIZE;
		} else if (!strcmp(name, "kernel1") || !strcmp(name, "kernel2")) {
			saw_oem_kernel1 = true;
		} else if (!strcmp(name, "ubi")) {
			saw_single_ubi = true;
		}
	}
	fclose(fp);

	/* Restrict shared `kernel` tail-bootmeta to 4..16 MiB ZWRT/OpenWrt raw FIT partitions */
	if (kern_idx >= 0 && kern_sz >= 0x00400000U && kern_sz <= 0x01000000U) {
		snprintf(out->dev_path, sizeof(out->dev_path), "/dev/mtd%d", kern_idx);
		snprintf(out->label, sizeof(out->label), "kernel");
		out->part_size    = kern_sz;
		out->erasesize    = kern_erase;
		out->writesize    = (kern_erase >= 0x40000U) ? 4096U : SPINAND_DEF_PAGE_SIZE;
		out->bm_rel_off   = kern_sz - ZWRT_BOOTMETA_SIZE;
		out->dedicated_bm = false;
		out->bm_blks      = target_bm_blks(out);
		return 0;
	}
	if (saw_oem_kernel1)
		return -ENOTSUP;
	if (saw_single_ubi && kern_idx < 0)
		return -EINVAL;
	return -ENOENT;
}

static bool check_live_kernel_overlap(int fd, const struct mtd_target *t, uint32_t *k_span_out)
{
	static const uint8_t zx_magic[16] = {
		0x99, 0x99, 0x99, 0x99, 0x44, 0x44, 0x44, 0x44,
		0x55, 0x55, 0x55, 0x55, 0xaa, 0xaa, 0xaa, 0xaa
	};
	uint8_t hdr[65536];
	uint32_t off = 0, got = 0, kspan = 0;

	if (k_span_out)
		*k_span_out = 0;
	if (t->dedicated_bm)
		return false;

	/* Read first 64 KiB skip-bad from start of kernel partition to inspect FIT / ZXBOOT */
	uint32_t ps = t->writesize ? t->writesize : SPINAND_DEF_PAGE_SIZE;
	while (off < t->bm_rel_off && got + ps <= sizeof(hdr)) {
		if ((off % t->erasesize) == 0 && block_is_bad(fd, t->is_regular_file, off)) {
			off += t->erasesize;
			continue;
		}
		if (pread(fd, hdr + got, ps, (off_t)off) != (ssize_t)ps)
			return true; /* fail-closed on read error */
		got += ps;
		off += ps;
	}
	if (got < 4096U)
		return true;

	if (rd_be32(hdr) == FDT_MAGIC_BE) {
		kspan = calc_fdt_fit_full_span(hdr, got);
	} else if (!memcmp(hdr, zx_magic, sizeof(zx_magic))) {
		uint32_t tot = rd_le32(hdr + 21 * 4);
		uint32_t fofs = rd_le32(hdr + 23 * 4);
		if (tot > 0)
			kspan = tot;
		else if (fofs >= 0x40U && fofs + 64U <= got && rd_be32(hdr + fofs) == FDT_MAGIC_BE)
			kspan = fofs + calc_fdt_fit_full_span(hdr + fofs, got - fofs);
	}

	if (k_span_out)
		*k_span_out = kspan;
	if (kspan > t->bm_rel_off)
		return true;

	/* Also verify blocks in [bm_rel_off .. bm_rel_off + bm_blks*erasesize) contain only 0xFF or ZWBM/G76M records */
	uint32_t nblks = target_bm_blks(t);
	for (uint32_t b = 0; b < nblks; b++) {
		uint32_t boff = t->bm_rel_off + b * t->erasesize;
		uint8_t pg[64];
		if (block_is_bad(fd, t->is_regular_file, boff))
			continue;
		if (pread(fd, pg, sizeof(pg), (off_t)boff) != (ssize_t)sizeof(pg))
			return true;
		if (pg[0] == 0xffU && pg[1] == 0xffU && pg[2] == 0xffU && pg[3] == 0xffU)
			continue;
		if (!memcmp(pg, "ZWBM", 4) || !memcmp(pg, "G76M", 4))
			continue;
		/* Unknown non-erased payload in tail bootmeta blocks -> refuse to clobber! */
		return true;
	}
	return false;
}

static bool zwbm_read_fd(int fd, const struct mtd_target *t, struct zwbm_record *out)
{
	uint8_t buf[SPINAND_MAX_PAGE_SIZE];
	uint32_t ps = t->writesize ? t->writesize : SPINAND_DEF_PAGE_SIZE;
	uint32_t ppb = target_pages_per_blk(t);
	uint32_t nblks = target_bm_blks(t);
	uint32_t best_seq = 0;
	bool found = false;

	memset(out, 0, sizeof(*out));
	memcpy(out->magic, "ZWBM", 4);
	wr_le32(&out->version, 1U);

	for (uint32_t b = 0; b < nblks; b++) {
		uint32_t boff = t->bm_rel_off + b * t->erasesize;
		if (block_is_bad(fd, t->is_regular_file, boff))
			continue;
		for (uint32_t p = 0; p < ppb; p++) {
			struct zwbm_record cand;
			uint32_t poff = boff + p * ps;
			uint32_t ver, seq, stored_crc, calc_crc;

			if (pread(fd, buf, ps, (off_t)poff) != (ssize_t)ps)
				continue;
			if (buf[0] == 0xffU && buf[1] == 0xffU)
				break;
			memcpy(&cand, buf, sizeof(cand));
			ver = rd_le32(&cand.version);
			seq = rd_le32(&cand.seq);
			stored_crc = rd_le32(&cand.crc32);
			if ((memcmp(cand.magic, "ZWBM", 4) && memcmp(cand.magic, "G76M", 4)) ||
			    ver != 1U || cand.active_slot > 1U)
				continue;
			calc_crc = ieee_crc32(&cand, offsetof(struct zwbm_record, crc32));
			if (calc_crc != stored_crc)
				continue;
			if (!found || seq > best_seq) {
				*out = cand;
				best_seq = seq;
				found = true;
			}
		}
	}
	wr_le32(&out->crc32, ieee_crc32(out, offsetof(struct zwbm_record, crc32)));
	return found;
}

static int zwbm_write_fd(int fd, const struct mtd_target *t, const struct zwbm_record *in,
			 struct zwbm_record *written_out)
{
	uint8_t page_buf[SPINAND_MAX_PAGE_SIZE], verify_buf[SPINAND_MAX_PAGE_SIZE];
	uint32_t ps = t->writesize ? t->writesize : SPINAND_DEF_PAGE_SIZE;
	uint32_t ppb = target_pages_per_blk(t);
	uint32_t nblks = target_bm_blks(t);
	struct zwbm_record cur, rec = *in;
	uint32_t kspan = 0, next_seq;

	if (ps > sizeof(page_buf))
		return -EINVAL;

	if (check_live_kernel_overlap(fd, t, &kspan)) {
		fprintf(stderr,
			"zwrt-bootctl: REFUSED (-ENOSPC): live kernel data overlaps bootmeta region @ %s+0x%x (kernel_span=0x%x)!\n",
			t->dev_path, t->bm_rel_off, kspan);
		return -ENOSPC;
	}

	zwbm_read_fd(fd, t, &cur);
	next_seq = rd_le32(&cur.seq) + 1U;
	memcpy(rec.magic, "ZWBM", 4);
	wr_le32(&rec.version, 1U);
	wr_le32(&rec.seq, next_seq);
	wr_le32(&rec.crc32, ieee_crc32(&rec, offsetof(struct zwbm_record, crc32)));

	memset(page_buf, 0xff, ps);
	memcpy(page_buf, &rec, sizeof(rec));

	/* 1. Try appending to next free NAND page in bootmeta blocks */
	for (uint32_t b = 0; b < nblks; b++) {
		uint32_t boff = t->bm_rel_off + b * t->erasesize;
		if (block_is_bad(fd, t->is_regular_file, boff))
			continue;
		for (uint32_t p = 0; p < ppb; p++) {
			uint8_t probe[16];
			uint32_t poff = boff + p * ps;
			if (pread(fd, probe, sizeof(probe), (off_t)poff) != (ssize_t)sizeof(probe))
				break;
			if (probe[0] == 0xffU && probe[1] == 0xffU && probe[2] == 0xffU && probe[3] == 0xffU) {
				if (pwrite(fd, page_buf, ps, (off_t)poff) == (ssize_t)ps &&
				    pread(fd, verify_buf, ps, (off_t)poff) == (ssize_t)ps &&
				    !memcmp(page_buf, verify_buf, sizeof(rec))) {
					fsync(fd);
					if (written_out)
						*written_out = rec;
					return 0;
				}
			}
		}
	}

	/* 2. All pages full -> erase first good block and write page 0 */
	for (uint32_t b = 0; b < nblks; b++) {
		uint32_t boff = t->bm_rel_off + b * t->erasesize;
		if (block_is_bad(fd, t->is_regular_file, boff))
			continue;
		if (erase_one_block(fd, t->is_regular_file, boff, t->erasesize, ps) == 0 &&
		    pwrite(fd, page_buf, ps, (off_t)boff) == (ssize_t)ps &&
		    pread(fd, verify_buf, ps, (off_t)boff) == (ssize_t)ps &&
		    !memcmp(page_buf, verify_buf, sizeof(rec))) {
			fsync(fd);
			if (written_out)
				*written_out = rec;
			return 0;
		}
	}
	return -EIO;
}

static void usage(const char *prog)
{
	fprintf(stderr,
		"Usage: %s [--file <img.bin> [--dedicated-bootmeta]] [status | recovery | clear]\n"
		"  status    Show active ZWBM bootmeta status & live-kernel overlap check (default)\n"
		"  recovery  Arm force_httpd=1 so next `reboot` enters U-Boot Web Recovery (`httpd`)\n"
		"  clear     Clear force_httpd=0 and try_count=0\n",
		prog);
}

int main(int argc, char **argv)
{
	struct mtd_target tgt;
	struct zwbm_record rec, out_rec;
	const char *file_override = NULL;
	const char *proc_mtd_override = NULL;
	uint32_t page_override = 0, erase_override = 0;
	bool force_ded = false;
	const char *cmd = "status";
	int argi = 1, fd, rc;
	uint32_t kspan = 0;
	bool found, overlap;

	while (argi < argc && argv[argi][0] == '-') {
		if (!strcmp(argv[argi], "--file") && argi + 1 < argc) {
			file_override = argv[++argi];
			argi++;
		} else if (!strcmp(argv[argi], "--proc-mtd") && argi + 1 < argc) {
			proc_mtd_override = argv[++argi];
			argi++;
		} else if (!strcmp(argv[argi], "--page-size") && argi + 1 < argc) {
			page_override = (uint32_t)strtoul(argv[++argi], NULL, 0);
			argi++;
		} else if (!strcmp(argv[argi], "--erase-size") && argi + 1 < argc) {
			erase_override = (uint32_t)strtoul(argv[++argi], NULL, 0);
			argi++;
		} else if (!strcmp(argv[argi], "--dedicated-bootmeta")) {
			force_ded = true;
			argi++;
		} else if (!strcmp(argv[argi], "-h") || !strcmp(argv[argi], "--help")) {
			usage(argv[0]);
			return 0;
		} else {
			usage(argv[0]);
			return 1;
		}
	}
	if (argi < argc)
		cmd = argv[argi];

	if (file_override) {
		struct stat st;
		uint32_t eb = erase_override ? erase_override : SPINAND_DEF_BLK_SIZE;
		uint32_t ps = page_override ? page_override :
			      ((eb >= 0x40000U) ? 4096U : SPINAND_DEF_PAGE_SIZE);
		if (ps < 512U || ps > SPINAND_MAX_PAGE_SIZE || eb < ps || (eb % ps) != 0 ||
		    stat(file_override, &st) < 0 || st.st_size < (off_t)eb) {
			fprintf(stderr, "zwrt-bootctl: invalid backing file %s\n", file_override);
			return 1;
		}
		memset(&tgt, 0, sizeof(tgt));
		snprintf(tgt.dev_path, sizeof(tgt.dev_path), "%s", file_override);
		snprintf(tgt.label, sizeof(tgt.label), "%s", force_ded ? "bootmeta" : "kernel");
		tgt.part_size       = (uint32_t)st.st_size;
		tgt.erasesize       = eb;
		tgt.writesize       = ps;
		tgt.dedicated_bm    = force_ded || (tgt.part_size <= ZWRT_BOOTMETA_SIZE);
		if (!tgt.dedicated_bm && (tgt.part_size < 0x00400000U || tgt.part_size > 0x01000000U)) {
			fprintf(stderr, "zwrt-bootctl: shared kernel file size 0x%x outside 4..16 MiB ZWRT range (refusing OEM layout)\n", tgt.part_size);
			return 1;
		}
		tgt.bm_rel_off      = tgt.dedicated_bm ? 0U : (tgt.part_size - ZWRT_BOOTMETA_SIZE);
		tgt.bm_blks         = target_bm_blks(&tgt);
		tgt.is_regular_file = true;
	} else {
		rc = discover_mtd_target(proc_mtd_override, &tgt);
		if (rc < 0) {
			if (rc == -ENOTSUP)
				fprintf(stderr, "zwrt-bootctl: OEM stock 'kernel1/kernel2' layout detected (refusing to touch OEM partitions); hold WLAN/WPS/RESET or send UDP :37541 at boot instead.\n");
			else if (rc == -EINVAL)
				fprintf(stderr, "zwrt-bootctl: single-UBI layout without dedicated 'bootmeta'/'kernel' MTD detected; hold WLAN/WPS/RESET or send UDP :37541 at boot instead.\n");
			else
				fprintf(stderr, "zwrt-bootctl: could not locate ZWRT 'bootmeta' or 4..16MiB 'kernel' in /proc/mtd (%d)\n", rc);
			return 1;
		}
	}

	fd = open(tgt.dev_path, (!strcmp(cmd, "status")) ? O_RDONLY : O_RDWR);
	if (fd < 0) {
		int e = errno;
		perror(tgt.dev_path);
		if (e == EACCES || e == EROFS)
			fprintf(stderr, "zwrt-bootctl: %s ('%s') is marked read-only in active DTB. Boot via updated ZWRT U-Boot (auto-unlocks bootmeta in FDT) or load kmod-mtd-rw.\n",
				tgt.dev_path, tgt.label);
		return 1;
	}
	if (!tgt.is_regular_file) {
		struct mtd_info_user mi;
		if (ioctl(fd, MEMGETINFO, &mi) == 0 &&
		    mi.writesize >= 512U && mi.writesize <= SPINAND_MAX_PAGE_SIZE &&
		    mi.erasesize >= mi.writesize && (mi.erasesize % mi.writesize) == 0) {
			tgt.writesize = mi.writesize;
			tgt.erasesize = mi.erasesize;
			tgt.part_size = mi.size;
			if (!tgt.dedicated_bm && tgt.part_size >= ZWRT_BOOTMETA_SIZE)
				tgt.bm_rel_off = tgt.part_size - ZWRT_BOOTMETA_SIZE;
			tgt.bm_blks = 0;
			tgt.bm_blks = target_bm_blks(&tgt);
		}
	}

	found   = zwbm_read_fd(fd, &tgt, &rec);
	overlap = check_live_kernel_overlap(fd, &tgt, &kspan);

	if (!strcmp(cmd, "status")) {
		printf("{\"ok\":true,\"device\":\"%s\",\"label\":\"%s\",\"dedicated_bootmeta\":%s,"
		       "\"bootmeta_rel_off\":\"0x%08x\",\"kernel_span\":%u,\"overlap_blocked\":%s,"
		       "\"record_found\":%s,\"seq\":%u,\"active_slot\":%u,\"try_count\":%u,"
		       "\"force_httpd\":%u,\"last_err\":\"%s\",\"crc32\":\"0x%08x\"}\n",
		       tgt.dev_path, tgt.label, tgt.dedicated_bm ? "true" : "false",
		       tgt.bm_rel_off, kspan, overlap ? "true" : "false",
		       found ? "true" : "false", rd_le32(&rec.seq), rec.active_slot,
		       rec.try_count, rec.force_httpd, rec.last_err, rd_le32(&rec.crc32));
		close(fd);
		return 0;
	}

	if (!strcmp(cmd, "recovery") || !strcmp(cmd, "enter-httpd") || !strcmp(cmd, "force-httpd")) {
		rec.force_httpd = 1U;
		rec.try_count   = 0U;
		memset(rec.last_err, 0, sizeof(rec.last_err));
		snprintf(rec.last_err, sizeof(rec.last_err), "zwrt_bootctl");
		rc = zwbm_write_fd(fd, &tgt, &rec, &out_rec);
		close(fd);
		if (rc < 0)
			return (rc == -ENOSPC) ? 2 : 1;
		printf("zwrt-bootctl: ARMED force_httpd=1 on %s+0x%x (seq=%u, crc32=0x%08x). Run `reboot` now to enter U-Boot Web Recovery!\n",
		       tgt.dev_path, tgt.bm_rel_off, rd_le32(&out_rec.seq), rd_le32(&out_rec.crc32));
		return 0;
	}

	if (!strcmp(cmd, "clear")) {
		rec.force_httpd = 0U;
		rec.try_count   = 0U;
		memset(rec.last_err, 0, sizeof(rec.last_err));
		rc = zwbm_write_fd(fd, &tgt, &rec, &out_rec);
		close(fd);
		if (rc < 0)
			return (rc == -ENOSPC) ? 2 : 1;
		printf("zwrt-bootctl: CLEARED force_httpd=0 try_count=0 on %s+0x%x (seq=%u, crc32=0x%08x).\n",
		       tgt.dev_path, tgt.bm_rel_off, rd_le32(&out_rec.seq), rd_le32(&out_rec.crc32));
		return 0;
	}

	close(fd);
	usage(argv[0]);
	return 1;
}
