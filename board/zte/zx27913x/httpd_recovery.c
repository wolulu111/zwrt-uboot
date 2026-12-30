// SPDX-License-Identifier: GPL-2.0+
/*
 * Pure-RAM Web Recovery HTTP + Yuzhii Disassembly-Free Failsafe Suite (`httpd`)
 * Target: DENX Mainline U-Boot v2026.10 (`v2026.10`, ZTE ZXHN G7615AV5 ZX279133)
 *
 * Combines reconstructed reference raw TCP/ARP/ICMP/HTTP recovery engine (VA 0x81002d04..0x81007e18)
 * with Yuzhii `bl-mt798x-dhcpd` disassembly-free protocols and 6 editable Web UI workbenches:
 *   - Disassembly-Free Network Triad:
 *       1) Authoritative UDP :53 DNS server (`failsafe.lan`, `uboot.lan`, custom `dnsd_domain`)
 *       2) 8-Lease MAC-tracked UDP :67 DHCP pool (`.100..107` / `.108` + Option 6 DNS + Option 15 `lan`)
 *       3) Live UDP :37541 `UBOOT:ABORT` / `BREED:ABORT` responder (-> UDP :37540)
 *       4) RFC 854 TCP :23 Telnet CLI daemon (IAC state machine + 32 KiB CONSOLE_RECORD capture)
 *   - 33 REST Endpoints powering 6 Editable Workbenches:
 *       System/Logs/NetCfg: `/`, `/status`, `/net-cfg`, `/psci-probe`, `/logs/poll`, `/logs/clear`,
 *                           `/boot-ctrl`, `/verify-boot`, `/reboot`
 *       Firmware/RAM/Slots: `/upload` (192 MiB @ 0x91000000), `/flash-combo`, `/boot-ram`,
 *                           `/flash-write`, `/flash-erase`, `/set-ip`, `/uboot-update`
 *       Dual Env Editor   : `/env/list`, `/env/set` (single & bulk), `/env/unset`, `/env/reset`,
 *                           `/env/stock`, `/env/export-stock`, `/env/download-staged`
 *       Web CLI Terminal  : `/console/exec`, `/console/clear`
 *       Flash Hex/Patcher : `/flash`, `/flash/read` (0..256 MiB + OOB/ECC), `/flash/write` (fenced RMW),
 *                           `/flash/erase-range` (fenced), `/dump`, `/verify`, `/nand-health`
 *       Native UBI & G76P : `/ubi/inspect`, `/ubi/edit` (create/rename/resize/remove/wipe/format),
 *                           `/ubi/write-vol`, `/ubi/dump`, `/part-table`
 */

#include <command.h>
#include <console.h>
#include <cpu_func.h>
#include <dm.h>
#include <env.h>
#include <env_internal.h>
#include <errno.h>
#include <gzip.h>
#include <lzma/LzmaTypes.h>
#include <lzma/LzmaTools.h>
#include <malloc.h>
#include <membuf.h>
#include <net.h>
#include <search.h>
#include <time.h>
#include <vsprintf.h>
#include <u-boot/crc.h>
#include <u-boot/sha256.h>
#include <linux/ctype.h>
#include <linux/delay.h>
#include <linux/string.h>
#include <asm/byteorder.h>
#include <asm/global_data.h>
#include <version.h>
#include <timestamp.h>
#include "zx27913x.h"
#include "web_ui_html.h"

DECLARE_GLOBAL_DATA_PTR;

#define HTTP_PORT            80U
#define TCP_MAX_SLOTS        10
#define TELNET_MAX_CONNS     2
#define TCP_MSS              1460U
#define TCP_REQ_HDR_SZ       8192U
#define TCP_POST_BODY_MAX    4096U
#define TCP_HDR_BUF_SZ       4096U
#define TELNET_TX_BUF_SZ     8192U
#define DUMP_MAX_BYTES       0x02000000U /* 32 MiB @ 0x89000000 */

#define TCP_FIN              0x01U
#define TCP_SYN              0x02U
#define TCP_RST              0x04U
#define TCP_PSH              0x08U
#define TCP_ACK              0x10U

/* RFC 854 Telnet IAC constants */
#define TEL_IAC              255U
#define TEL_DONT             254U
#define TEL_DO               253U
#define TEL_WONT             252U
#define TEL_WILL             251U
#define TEL_SB               250U
#define TEL_SE               240U

enum tcp_slot_state {
	TCP_CLOSED      = 0,
	TCP_SYN_RCVD    = 1,
	TCP_ESTABLISHED = 2,
	TCP_FIN_WAIT    = 3,
};

struct tcp_slot {
	enum tcp_slot_state state;
	u16    local_port;    /* 80 (HTTP) or 23 (Telnet) */
	u8     peer_mac[6];
	u32    peer_ip;       /* network byte order */
	u16    peer_port;     /* host byte order */
	u32    rcv_nxt;
	u32    snd_una;
	u32    snd_nxt;
	ulong  last_rx_ms;
	ulong  last_tx_ms;
	u8     ack_pending;
	bool   hdr_parsed;
	bool   is_upload;
	bool   is_form_post;
	bool   close_after_tx;

	/* HTTP request header, form body & multipart state */
	u32    req_hdr_len;
	char   req_hdr[TCP_REQ_HDR_SZ];
	char   req_method[8];
	char   req_uri[512];
	u32    content_len;
	u32    body_rcvd;
	char   post_body[TCP_POST_BODY_MAX + 1];
	char   boundary[80];
	char   up_filename[128];

	/* Telnet RFC 854 state & line buffer */
	u8     tel_iac_state; /* 0=norm, 1=IAC, 2=cmd, 3=SB, 4=SB_IAC */
	u8     tel_iac_cmd;
	bool   tel_skip_lf;
	bool   tel_authed;
	u32    tel_line_len;
	char   tel_line[256];

	/* Outgoing response header + body pointer (or 128 KiB sliding-block NAND stream) */
	u32    resp_hdr_len;
	char   resp_hdr[TCP_HDR_BUF_SZ];
	const u8 *tx_body;
	u32    tx_total;
	u32    tx_sent;
	u32    tx_acked;
	bool   is_nand_stream;
	u32    stream_good_cnt;
	u32    stream_cached_lblk;
};

struct upload_summary {
	bool valid;
	char name[128];
	u32  size;
	char format[24];
	char desc[80];
	u32  kern_off;
	u32  kern_len;
	u32  root_off;
	u32  root_len;
	bool root_is_hsqs;
	char sha256_hex[65];
};

struct dhcp_lease_entry {
	bool used;
	u8   mac[6];
	u8   host_octet;
};

#define OPLOG_CAP 24
struct oplog_entry {
	u32   seq;
	ulong ms;
	char  cat[8];
	char  msg[112];
};

static struct tcp_slot         g_slots[TCP_MAX_SLOTS];
static char                    g_telnet_tx_buf[TELNET_MAX_CONNS][TELNET_TX_BUF_SZ];
static struct upload_summary   g_up;
static struct dhcp_lease_entry g_leases[8];
static struct oplog_entry      g_oplog[OPLOG_CAP];
static u32                     g_oplog_seq;
static bool                    g_staged_env_valid;
static u32                     g_staged_env_crc;
static char                    g_staged_env_sha[65];

static struct udevice         *g_net_dev;
static u8                      g_our_mac[6];
static u32                     g_our_ip_be;
static u32                     g_ip_id_seq = 0x5a170000U;
static u32                     g_stat_http, g_stat_arp, g_stat_icmp, g_stat_dhcp;
static u32                     g_stat_dns, g_stat_net_abort, g_stat_telnet;
static bool                    g_upload_active;

enum flash_stage_op {
	FJ_OP_NONE = 0,
	FJ_OP_RAW_PART,
	FJ_OP_RAW_RANGE,
	FJ_OP_RAW_CONCAT,
	FJ_OP_UBI_WRAP,
	FJ_OP_UBI_VOL_KERN,
	FJ_OP_WIPE_OVERLAY,
};

struct flash_stage_desc {
	enum flash_stage_op op;
	char                label[20];
	char                part_name[24];
	u32                 part_off;
	u32                 part_sz;
	const u8           *data;
	u32                 len;
	bool                tail_clean;
	bool                is_concat;
	struct ubi_vol_spec vols[3];
	u32                 nvols;
	u32                 vol_id;
	u32                 est_blks;
	bool                has_ubi;
	bool                has_concat;
};

struct flash_job_state {
	bool                    active;
	bool                    has_result;
	bool                    ok;
	u32                     job_id;
	char                    mode[24];
	char                    target[32];
	char                    desc[80];
	char                    sha256[65];
	u32                     kern_len;
	u32                     root_len;
	u32                     written;
	u32                     erase_off;
	u32                     erase_len;
	bool                    reset_data;
	bool                    is_erase;
	u8                      stage_idx;
	u8                      stage_cnt;
	struct flash_stage_desc stages[3];
	union {
		struct zx_raw_flash_ctx raw;
		struct zx_ubi_wrap_ctx  ubi;
	} ctx;
	u32                     stage_base_blks;
	u32                     done_blks;
	u32                     total_blks;
	int                     err;
	char                    err_msg[40];
	ulong                   start_ms;
	ulong                   elapsed_ms;
};

static struct flash_job_state  g_flash_job;

extern bool g_zwrt_quiet_uart;

/* Background Daemon & Live Per-Service Switches */
static bool                    g_bg_running;
static bool                    g_bg_poll_busy;
static bool                    g_bg_led_on;
static ulong                   g_bg_last_wdt_ms;
static u32                     g_bg_prev_link_mask;
static ulong                   g_bg_last_led_ms;
static bool                    g_httpd_enabled = true;
static bool                    g_dhcpd_enabled = true;
static bool                    g_dnsd_enabled = true;
static bool                    g_telnetd_enabled = true;
static char                    g_dns_domain[64] = "failsafe.lan";

/* Deferred post-HTTP actions */
static bool  g_defer_reboot;
static ulong g_defer_reboot_ms;
static bool  g_defer_boot_ram;
static ulong g_defer_boot_ram_ms;
static bool  g_defer_boot_flash;
static ulong g_defer_boot_flash_ms;
static bool  g_defer_ip_switch;
static u32   g_defer_new_ip_be;
static ulong g_defer_ip_ms;
static bool  g_defer_phy_reset;
static ulong g_defer_phy_reset_ms;

static noinline void oplog_add(const char *cat, const char *fmt, ...)
	__attribute__((format(__printf__, 2, 3)));

static noinline void oplog_add(const char *cat, const char *fmt, ...)
{
	struct oplog_entry *e = &g_oplog[g_oplog_seq % OPLOG_CAP];
	va_list args;

	e->seq = ++g_oplog_seq;
	e->ms  = get_timer(0);
	strlcpy(e->cat, cat ?: "INFO", sizeof(e->cat));
	va_start(args, fmt);
	vsnprintf(e->msg, sizeof(e->msg), fmt, args);
	va_end(args);
}

/* Append JSON-escaped string safely into out[pos..cap) */
static noinline int json_append_escaped(char *out, int pos, int cap, const char *s)
{
	if (!s || pos >= cap - 1)
		return pos;
	for (; *s && pos + 7 < cap; s++) {
		unsigned char c = (unsigned char)*s;
		if (c == '"' || c == '\\') {
			out[pos++] = '\\';
			out[pos++] = (char)c;
		} else if (c == '\n') {
			out[pos++] = '\\';
			out[pos++] = 'n';
		} else if (c == '\r') {
			out[pos++] = '\\';
			out[pos++] = 'r';
		} else if (c == '\t') {
			out[pos++] = '\\';
			out[pos++] = 't';
		} else if (c < 0x20U) {
			pos += snprintf(out + pos, cap - pos, "\\u%04x", c);
		} else {
			out[pos++] = (char)c;
		}
	}
	out[pos] = '\0';
	return pos;
}

/* RFC 1071 Checksum helpers (reference @ 0x81002d04..0x81002d6c) */
static noinline __section(".text.early_hook") u32 csum_part(u32 sum, const void *data, u32 len)
{
	const u8 *p = (const u8 *)data;

	while (len >= 2) {
		sum += ((u32)p[0] << 8) | p[1];
		p += 2;
		len -= 2;
	}
	if (len)
		sum += (u32)p[0] << 8;
	return sum;
}

static noinline __section(".text.early_hook") u16 csum_finish(u32 sum)
{
	while (sum >> 16)
		sum = (sum & 0xffffU) + (sum >> 16);
	return (u16)(~sum & 0xffffU);
}

noinline __section(".text.early_hook") void zwrt_digest32_to_hex(const u8 digest[32], char out_hex[65])
{
	static const char hx[] = "0123456789abcdef";
	int i;

	for (i = 0; i < 32; i++) {
		out_hex[i * 2]     = hx[(digest[i] >> 4) & 0xf];
		out_hex[i * 2 + 1] = hx[digest[i] & 0xf];
	}
	out_hex[64] = '\0';
}

noinline __section(".text.early_hook") void zwrt_sha256_to_hex(const u8 *data, u32 len, char out_hex[65])
{
	u8 digest[32];

	sha256_csum_wd(data, len, digest, CHUNKSZ_SHA256);
	zwrt_digest32_to_hex(digest, out_hex);
}

static noinline __section(".text.early_hook") bool uri_path_eq(const char *uri, const char *want_path)
{
	const char *q = strchr(uri, '?');
	size_t plen = q ? (size_t)(q - uri) : strlen(uri);

	return plen == strlen(want_path) && !strncmp(uri, want_path, plen);
}

static noinline bool kv_form_decode(const char *q, const char *key, char *out, size_t out_sz)
{
	size_t klen = strlen(key);

	if (!q || !*q)
		return false;
	while (*q) {
		const char *amp = strchr(q, '&');
		size_t elen = amp ? (size_t)(amp - q) : strlen(q);

		if (elen >= klen + 1U && !strncmp(q, key, klen) && q[klen] == '=') {
			size_t vlen = elen - klen - 1U, oi = 0, i;
			const char *v = q + klen + 1U;

			for (i = 0; i < vlen && oi + 1 < out_sz; i++) {
				if (v[i] == '%' && i + 2 < vlen &&
				    isxdigit((unsigned char)v[i + 1]) &&
				    isxdigit((unsigned char)v[i + 2])) {
					char hex[3] = { v[i + 1], v[i + 2], 0 };
					out[oi++] = (char)hextoul(hex, NULL);
					i += 2;
				} else if (v[i] == '+') {
					out[oi++] = ' ';
				} else {
					out[oi++] = v[i];
				}
			}
			out[oi] = '\0';
			return true;
		}
		if (!amp)
			break;
		q = amp + 1;
	}
	return false;
}

/* Unified GET query-string + POST application/x-www-form-urlencoded parameter lookup */
static const struct tcp_slot *g_req_slot;
static const char *g_req_uri;

static noinline bool http_param(const struct tcp_slot *s, const char *uri,
		       const char *key, char *out, size_t out_sz)
{
	const char *q = uri ? strchr(uri, '?') : NULL;

	if (q && kv_form_decode(q + 1, key, out, out_sz))
		return true;
	if (s && s->post_body[0] && kv_form_decode(s->post_body, key, out, out_sz))
		return true;
	return false;
}

static noinline bool req_param(const char *key, char *out, size_t out_sz)
{
	return http_param(g_req_slot, g_req_uri, key, out, out_sz);
}

static noinline bool req_flag1(const char *key)
{
	char v[12];
	return req_param(key, v, sizeof(v)) && (v[0] == '1' || !strcasecmp(v, "true"));
}

static noinline u32 skip_ws_dectoul(const char *s)
{
	if (!s)
		return 0;
	while (*s == ' ' || *s == '\t')
		s++;
	return (u32)simple_strtoul(s, NULL, 10);
}

static noinline __section(".text.early_hook") u32 parse_u32_auto(const char *s)
{
	if (!s)
		return 0;
	while (*s == ' ' || *s == '\t')
		s++;
	if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
		return (u32)hextoul(s + 2, NULL);
	return (u32)simple_strtoul(s, NULL, 0);
}

static noinline __section(".text.early_hook") const char *ci_strstr(const char *hay, const char *needle)
{
	size_t nlen = strlen(needle);

	for (; *hay; hay++) {
		if (!strncasecmp(hay, needle, nlen))
			return hay;
	}
	return NULL;
}

static noinline int eth_tx_raw(void *pkt, u32 len)
{
	u8 pad_buf[64];

	if (!g_net_dev)
		return -ENODEV;
	if (len < 60) {
		memset(pad_buf, 0, sizeof(pad_buf));
		memcpy(pad_buf, pkt, len);
		return eth_get_ops(g_net_dev)->send(g_net_dev, pad_buf, 60);
	}
	return eth_get_ops(g_net_dev)->send(g_net_dev, pkt, len);
}

static noinline void send_garp(void)
{
	u8 pkt[42];

	memset(pkt, 0xff, 6);
	memcpy(pkt + 6, g_our_mac, 6);
	pkt[12] = 0x08; pkt[13] = 0x06;
	pkt[14] = 0x00; pkt[15] = 0x01;
	pkt[16] = 0x08; pkt[17] = 0x00;
	pkt[18] = 6;    pkt[19] = 4;
	pkt[20] = 0x00; pkt[21] = 0x01;
	memcpy(pkt + 22, g_our_mac, 6);
	memcpy(pkt + 28, &g_our_ip_be, 4);
	memset(pkt + 32, 0x00, 6);
	memcpy(pkt + 38, &g_our_ip_be, 4);
	eth_tx_raw(pkt, sizeof(pkt));
}

static noinline void fill_eth_ipv4(u8 *frame, const u8 dst_mac[6], u32 dst_ip_be, u8 proto, u32 ip_len)
{
	u8 *ip = frame + 14;
	u16 csum;

	memcpy(frame, dst_mac, 6);
	memcpy(frame + 6, g_our_mac, 6);
	frame[12] = 0x08;
	frame[13] = 0x00;
	memset(ip, 0, 20);
	ip[0] = 0x45;
	ip[2] = (u8)(ip_len >> 8);
	ip[3] = (u8)(ip_len & 0xff);
	g_ip_id_seq++;
	ip[4] = (u8)(g_ip_id_seq >> 8);
	ip[5] = (u8)(g_ip_id_seq & 0xff);
	ip[6] = 0x40;
	ip[8] = 64;
	ip[9] = proto;
	memcpy(ip + 12, &g_our_ip_be, 4);
	memcpy(ip + 16, &dst_ip_be, 4);
	csum = csum_finish(csum_part(0, ip, 20));
	ip[10] = (u8)(csum >> 8);
	ip[11] = (u8)(csum & 0xff);
}

static noinline void udp_send_pkt(const u8 dst_mac[6], u32 dst_ip_be, u16 src_port,
			 u16 dst_port, const u8 *payload, u32 plen)
{
	static u8 frame[1024];
	u8 *ip = frame + 14;
	u8 *uh = ip + 20;
	u32 udp_len = 8U + plen;
	u32 ip_len  = 20U + udp_len;
	u16 csum;
	u8 pseudo[12];

	if (14U + ip_len > sizeof(frame))
		return;
	fill_eth_ipv4(frame, dst_mac, dst_ip_be, 17, ip_len);

	memset(uh, 0, 8);
	uh[0] = (u8)(src_port >> 8);
	uh[1] = (u8)(src_port & 0xff);
	uh[2] = (u8)(dst_port >> 8);
	uh[3] = (u8)(dst_port & 0xff);
	uh[4] = (u8)(udp_len >> 8);
	uh[5] = (u8)(udp_len & 0xff);
	if (plen && payload)
		memcpy(uh + 8, payload, plen);

	memcpy(pseudo, &g_our_ip_be, 4);
	memcpy(pseudo + 4, &dst_ip_be, 4);
	pseudo[8] = 0; pseudo[9] = 17;
	pseudo[10] = uh[4]; pseudo[11] = uh[5];
	csum = csum_finish(csum_part(csum_part(0, pseudo, 12), uh, udp_len));
	if (csum == 0)
		csum = 0xffffU;
	uh[6] = (u8)(csum >> 8);
	uh[7] = (u8)(csum & 0xff);

	eth_tx_raw(frame, 14U + ip_len);
}

/* Reconstructed TCP segment transmitter supporting both HTTP (:80) and Telnet (:23) */
static noinline void tcp_send_pkt(u16 local_port, const u8 peer_mac[6], u32 peer_ip_be,
			 u16 peer_port, u32 seq, u32 ack, u8 flags,
			 const u8 *payload, u32 plen)
{
	static u8 frame[1536];
	u8 *ip = frame + 14;
	u8 *tcp;
	u32 opt_len = (flags & TCP_SYN) ? 4U : 0U;
	u32 tcp_len = 20U + opt_len + plen;
	u32 ip_len  = 20U + tcp_len;
	u16 csum;
	u8 pseudo[12];

	if (14U + ip_len > sizeof(frame))
		return;

	fill_eth_ipv4(frame, peer_mac, peer_ip_be, 6, ip_len);

	tcp = ip + 20;
	memset(tcp, 0, 20 + opt_len);
	tcp[0] = (u8)(local_port >> 8);
	tcp[1] = (u8)(local_port & 0xff);
	tcp[2] = (u8)(peer_port >> 8);
	tcp[3] = (u8)(peer_port & 0xff);
	tcp[4] = (u8)(seq >> 24);
	tcp[5] = (u8)(seq >> 16);
	tcp[6] = (u8)(seq >> 8);
	tcp[7] = (u8)(seq & 0xff);
	tcp[8] = (u8)(ack >> 24);
	tcp[9] = (u8)(ack >> 16);
	tcp[10] = (u8)(ack >> 8);
	tcp[11] = (u8)(ack & 0xff);
	tcp[12] = (u8)(((20U + opt_len) / 4U) << 4);
	tcp[13] = flags;
	tcp[14] = 0xff;
	tcp[15] = 0xff;
	if (opt_len == 4) {
		tcp[20] = 2; tcp[21] = 4;
		tcp[22] = (u8)(TCP_MSS >> 8);
		tcp[23] = (u8)(TCP_MSS & 0xff);
	}
	if (plen && payload)
		memcpy(tcp + 20 + opt_len, payload, plen);

	memcpy(pseudo, &g_our_ip_be, 4);
	memcpy(pseudo + 4, &peer_ip_be, 4);
	pseudo[8]  = 0;
	pseudo[9]  = 6;
	pseudo[10] = (u8)(tcp_len >> 8);
	pseudo[11] = (u8)(tcp_len & 0xff);

	csum = csum_finish(csum_part(csum_part(0, pseudo, 12), tcp, tcp_len));
	tcp[16] = (u8)(csum >> 8);
	tcp[17] = (u8)(csum & 0xff);

	eth_tx_raw(frame, 14U + ip_len);
}

static noinline void tcp_slot_ctl(const struct tcp_slot *s, u32 seq, u8 flags)
{
	tcp_send_pkt(s->local_port, s->peer_mac, s->peer_ip, s->peer_port,
		     seq, s->rcv_nxt, flags, NULL, 0);
}

static noinline void tcp_close_slot(struct tcp_slot *s, const char *reason)
{
	if (s->is_upload && s->body_rcvd < s->content_len) {
		printf("httpd: upload aborted (%s): rcvd=%u/%u\n",
		       reason ?: "close", s->body_rcvd, s->content_len);
	}
	if (s->is_upload)
		g_upload_active = false;
	memset(s, 0, sizeof(*s));
}

static noinline void close_slots_by_port(u16 port);

/*
 * Per-slot sliding-block SPI-NAND streaming cache in high DRAM:
 *   Base = ZWRT_STREAM_CACHE_BASE (0x8c000000) + slot_idx * (8 KiB + SPINAND_BLK_SIZE)
 *     [+0x00000 .. +0x02000): u16 good_blks[4096] (8 KiB bad-block-skipped physical map)
 *     [+0x02000 .. +0x02000+SPINAND_BLK_SIZE): u8 blk_cache[128/256 KiB]
 */
#define ZWRT_STREAM_MAP_BYTES   0x00002000UL
#define ZWRT_STREAM_SLOT_STRIDE (ZWRT_STREAM_MAP_BYTES + (ulong)SPINAND_BLK_SIZE)

static inline u16 *slot_stream_blk_map(const struct tcp_slot *s)
{
	u32 idx = (u32)(s - g_slots);
	return (u16 *)(ZWRT_STREAM_CACHE_BASE + (ulong)idx * ZWRT_STREAM_SLOT_STRIDE);
}

static inline u8 *slot_stream_blk_buf(const struct tcp_slot *s)
{
	u32 idx = (u32)(s - g_slots);
	return (u8 *)(ZWRT_STREAM_CACHE_BASE + ZWRT_STREAM_MAP_BYTES +
		      (ulong)idx * ZWRT_STREAM_SLOT_STRIDE);
}

static noinline void nand_stream_copy(struct tcp_slot *s, u32 bpos, u8 *dst, u32 len)
{
	u16 *bmap = slot_stream_blk_map(s);
	u8  *bbuf = slot_stream_blk_buf(s);
	u32 done = 0;

	while (done < len) {
		u32 cur  = bpos + done;
		u32 lblk = cur / SPINAND_BLK_SIZE;
		u32 off  = cur % SPINAND_BLK_SIZE;
		u32 take = min_t(u32, len - done, SPINAND_BLK_SIZE - off);

		if (lblk >= s->stream_good_cnt) {
			memset(dst + done, 0xff, take);
		} else {
			if (s->stream_cached_lblk != lblk) {
				u32 pblk = bmap[lblk], pg;
				if ((lblk & 15U) == 0U)
					zx_wdt_pet_all();
				for (pg = 0; pg < SPINAND_PAGES_PER_BLK; pg++) {
					u8 *pdst = bbuf + pg * SPINAND_PAGE_SIZE;
					if (zx_spifc_read_page_raw(pblk * SPINAND_PAGES_PER_BLK + pg,
								   pdst, 0, SPINAND_PAGE_SIZE, NULL))
						memset(pdst, 0xff, SPINAND_PAGE_SIZE);
				}
				s->stream_cached_lblk = lblk;
			}
			memcpy(dst + done, bbuf + off, take);
		}
		done += take;
	}
}

static noinline void tcp_pump_tx(struct tcp_slot *s)
{
	u8 seg[TCP_MSS];

	while (s->state == TCP_ESTABLISHED && s->tx_total > 0 && s->tx_sent < s->tx_total) {
		u32 in_flight = s->tx_sent - s->tx_acked;
		u32 rem, chunk, pos = s->tx_sent, copied = 0;

		if (in_flight >= (8U * TCP_MSS))
			break;
		rem = s->tx_total - s->tx_sent;
		chunk = min_t(u32, rem, TCP_MSS);

		if (pos < s->resp_hdr_len) {
			u32 hpart = min_t(u32, chunk, s->resp_hdr_len - pos);
			memcpy(seg, s->resp_hdr + pos, hpart);
			copied += hpart;
			pos += hpart;
		}
		if (copied < chunk) {
			u32 bpos = pos - s->resp_hdr_len;
			if (s->is_nand_stream)
				nand_stream_copy(s, bpos, seg + copied, chunk - copied);
			else if (s->tx_body)
				memcpy(seg + copied, s->tx_body + bpos, chunk - copied);
		}

		tcp_send_pkt(s->local_port, s->peer_mac, s->peer_ip, s->peer_port,
			     s->snd_nxt, s->rcv_nxt,
			     (s->tx_sent + chunk >= s->tx_total) ? (TCP_ACK | TCP_PSH) : TCP_ACK,
			     seg, chunk);
		s->snd_nxt += chunk;
		s->tx_sent += chunk;
		s->last_tx_ms = get_timer(0);
	}

	if (s->state == TCP_ESTABLISHED && s->tx_total > 0 &&
	    s->tx_sent >= s->tx_total && s->tx_acked >= s->tx_total) {
		if (s->close_after_tx) {
			s->state = TCP_FIN_WAIT;
			tcp_slot_ctl(s, s->snd_nxt, TCP_FIN | TCP_ACK);
			s->snd_nxt += 1;
			s->last_tx_ms = get_timer(0);
		} else {
			/* Persistent stream (Telnet :23): reset TX buffer once fully ACKed */
			s->resp_hdr_len = 0;
			s->tx_body = NULL;
			s->tx_total = s->tx_sent = s->tx_acked = 0;
		}
	}
}

static noinline void http_queue_response_ext(struct tcp_slot *s, const char *status,
				    const char *ctype, const char *extra_hdr,
				    const void *body, u32 body_len)
{
	s->close_after_tx = true;
	s->resp_hdr_len = snprintf(s->resp_hdr, sizeof(s->resp_hdr),
		"HTTP/1.1 %s\r\n"
		"Content-Type: %s\r\n"
		"%s"
		"Content-Length: %u\r\n"
		"Connection: close\r\n"
		"Cache-Control: no-store\r\n\r\n",
		status, ctype, extra_hdr ?: "", body_len);
	s->is_nand_stream = false;
	s->tx_body  = (const u8 *)body;
	s->tx_total = s->resp_hdr_len + body_len;
	s->tx_sent  = 0;
	s->tx_acked = 0;
	tcp_pump_tx(s);
}

static inline void http_queue_response(struct tcp_slot *s, const char *status,
				const char *ctype, const void *body, u32 body_len)
{
	http_queue_response_ext(s, status, ctype, NULL, body, body_len);
}

static noinline void http_queue_download(struct tcp_slot *s, const char *suffix, const void *body, u32 len)
{
	char disp[112];
	snprintf(disp, sizeof(disp),
		 "Content-Disposition: attachment; filename=\"" BOARD_SLUG "-%s\"\r\n", suffix);
	http_queue_response_ext(s, "200 OK", "application/octet-stream", disp, body, len);
}

static noinline void http_queue_json(struct tcp_slot *s, const char *status, const char *json_str)
{
	http_queue_response_ext(s, status, "application/json; charset=utf-8", "",
				json_str, (u32)strlen(json_str));
}

/* --- Captured U-Boot 2026.10 CLI Command Executor (Web CLI + Telnet :23) --- */

static noinline void http_json_err(struct tcp_slot *s, int code, const char *msg)
{
	static char ebuf[256];
	const char *st = (code == 403) ? "403 Forbidden" :
			 (code == 404) ? "404 Not Found" :
			 (code == 500) ? "500 Internal Server Error" : "400 Bad Request";
	snprintf(ebuf, sizeof(ebuf), "{\"ok\":false,\"error\":\"%s\"}\n", msg);
	http_queue_json(s, st, ebuf);
}

static noinline __section(".text.early_hook") void http_json_ok(struct tcp_slot *s)
{
	http_queue_json(s, "200 OK", "{\"ok\":true}\n");
}

static noinline void http_vjson_status(struct tcp_slot *s, const char *st,
				       const char *fmt, va_list ap)
{
	static char jbuf[2560];
	vsnprintf(jbuf, sizeof(jbuf), fmt, ap);
	http_queue_json(s, st, jbuf);
}

static noinline __maybe_unused void http_json_statusf(struct tcp_slot *s, const char *st, const char *fmt, ...)
	__attribute__((format(__printf__, 3, 4)));
static noinline __maybe_unused void http_json_statusf(struct tcp_slot *s, const char *st, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	http_vjson_status(s, st, fmt, ap);
	va_end(ap);
}

static noinline __maybe_unused void http_json_fail(struct tcp_slot *s, int code, int err, const char *tag)
{
	http_json_statusf(s, code == 500 ? "500 Internal Server Error" : "400 Bad Request",
			  "{\"ok\":false,\"err\":%d,\"error\":\"%s\"}\n", err, tag);
}

static noinline void http_json_okf(struct tcp_slot *s, const char *fmt, ...)
	__attribute__((format(__printf__, 2, 3)));
static noinline void http_json_okf(struct tcp_slot *s, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	http_vjson_status(s, "200 OK", fmt, ap);
	va_end(ap);
}

static bool cli_subcmd_blocked(const char *cmd, const char **reason_out,
			       bool *is_reboot_out, bool *is_boot_out)
{
	const char *p = cmd;

	*is_reboot_out = false;
	*is_boot_out   = false;
	while (*p) {
		char tok[32];
		size_t ti = 0;

		while (*p == ' ' || *p == '\t' || *p == ';' || *p == '\r' || *p == '\n')
			p++;
		if (!*p)
			break;
		while (*p && *p != ' ' && *p != '\t' && *p != ';' && *p != '\r' && *p != '\n') {
			if (ti + 1 < sizeof(tok))
				tok[ti++] = (char)tolower((unsigned char)*p);
			p++;
		}
		tok[ti] = '\0';

		if ((!strcmp(tok, "httpd") || !strcmp(tok, "zwrtsvc")) && strstr(p, "fg")) {
			*reason_out = "[blocked] TTL only\n";
			return true;
		}
		if (!strcmp(tok, "tftpboot") || !strcmp(tok, "tftp") ||
		    !strcmp(tok, "dhcp") || !strcmp(tok, "bootp") || !strcmp(tok, "ping")) {
			*reason_out = "[blocked] TTL only\n";
			return true;
		}
		if (!strcmp(tok, "go") || !strcmp(tok, "bootm") || !strcmp(tok, "booti")) {
			*reason_out = "[blocked] use zwrtboot\n";
			return true;
		}
		if (!strcmp(tok, "reset") || !strcmp(tok, "reboot")) {
			*is_reboot_out = true;
			return true;
		}
		if ((!strcmp(tok, "zwrtkey") && strstr(p, "watch")) ||
		    (!strcmp(tok, "zwrtprobe") && (strstr(p, "keys") || strstr(p, "all")))) {
			*reason_out = "[blocked] use TTL UART for 6s key watch.\n";
			return true;
		}
		if (!strcmp(tok, "zwrtboot")) {
			const char *arg = p;
			while (*arg == ' ' || *arg == '\t')
				arg++;
			if ((!strncmp(arg, "auto", 4) &&
			     (!arg[4] || arg[4] == ' ' || arg[4] == ';' || arg[4] == '\r' || arg[4] == '\n')) ||
			    (!strncmp(arg, "flash", 5) &&
			     (!arg[5] || arg[5] == ' ' || arg[5] == ';' || arg[5] == '\r' || arg[5] == '\n'))) {
				*is_boot_out = true;
				return true;
			}
			if (!strncmp(arg, "phy-reset", 9) &&
			    (!arg[9] || arg[9] == ' ' || arg[9] == ';' || arg[9] == '\r' || arg[9] == '\n')) {
				*reason_out = "@PHY_RST";
				return true;
			}
			if (!strncmp(arg, "ram", 3) && (arg[3] == ' ' || arg[3] == '\t')) {
				*reason_out = "[blocked] use /boot-ram or TTL UART.\n";
				return true;
			}
		}
		while (*p && *p != ';' && *p != '\n')
			p++;
	}
	return false;
}

static noinline int exec_cli_captured(const char *cmd, char *out_buf, size_t out_cap, bool *truncated_out)
{
	const char *why = NULL;
	bool want_reboot = false, want_boot = false;
	int rc = 0, got = 0;

	if (truncated_out)
		*truncated_out = false;
	if (!out_buf || out_cap < 2)
		return -EINVAL;
	out_buf[0] = '\0';
	if (!cmd || !*cmd)
		return 0;

	if (cli_subcmd_blocked(cmd, &why, &want_reboot, &want_boot)) {
		if (want_reboot) {
			g_defer_reboot = true;
			g_defer_reboot_ms = get_timer(0) + 250;
			strlcpy(out_buf, "[scheduled] Rebooting " BOARD_SLUG " via WDT0 in 250 ms...\n", out_cap);
			oplog_add("CLI", "scheduled reboot via CLI");
			return 0;
		}
		if (want_boot) {
			g_defer_boot_flash = true;
			g_defer_boot_flash_ms = get_timer(0) + 250;
			strlcpy(out_buf, "[scheduled] Flash boot (0-write) in 250ms\n", out_cap);
			oplog_add("CLI", "scheduled flash boot via CLI");
			return 0;
		}
		if (why && !strcmp(why, "@PHY_RST")) {
			g_defer_phy_reset = true;
			g_defer_phy_reset_ms = get_timer(0) + 200;
			strlcpy(out_buf, "[scheduled] PHY reset in 200 ms...\n", out_cap);
			oplog_add("NET", "scheduled PHY reset via CLI");
			return 0;
		}
		strlcpy(out_buf, why ?: "[blocked]\n", out_cap);
		return 1;
	}

#ifdef CONFIG_CONSOLE_RECORD
	if (!gd->console_out.start)
		console_record_init();
	console_record_reset_enable();
	g_zwrt_quiet_uart = true;
#endif
	{
		int prev_ctrlc = disable_ctrlc(1);
		rc = run_command_list(cmd, -1, 0);
		disable_ctrlc(prev_ctrlc);
	}
#ifdef CONFIG_CONSOLE_RECORD
	g_zwrt_quiet_uart = false;
	got = membuf_get((struct membuf *)&gd->console_out, out_buf, (int)out_cap - 1);
	if (got < 0)
		got = 0;
	out_buf[got] = '\0';
	if (truncated_out && (gd->flags & GD_FLG_RECORD_OVF))
		*truncated_out = true;
	console_record_reset();
	gd->flags &= ~(GD_FLG_RECORD | GD_FLG_RECORD_OVF);
#endif
	oplog_add("CLI", "exec '%s' -> rc=%d (%d B)", cmd, rc, got);
	return rc;
}

/* --- Stock ZTE mtd1/boot Environment Inspector & CRC32 Signer (3M / 2M / 2M-512K / 2M-TAIL) --- */
#define UB_CHAIN_BUF_SZ 384

static bool build_ub_chain_nul(char *buf)
{
	u32 sa = UBOOT_SLOT_A_OFF, sb = UBOOT_SLOT_B_OFF;
	bool tail = zx_mtd1_tail_slot_active() || (sa == sb);
	bool no_go = tail || (BOARD_MTD1_SIZE == 0x00200000U && UBOOT_STOCK_ENV_SIZE == 0x00080000U);
	int n, i;

	n = snprintf(buf, UB_CHAIN_BUF_SZ - 1U,
		     "ub_ra=nand read 89200000 %x 40000\n"
		     "ub_rb=nand read 89200000 %x 40000\n"
		     "ub_v=bootm start 89200000\n"
		     "ub_l=bootm loados\n"
		     "ub_go=dcache flush; icache flush; bootm go wps%s\n"
		     "ub_a=run ub_ra ub_v ub_l ub_go\n"
		     "ub_b=run ub_rb ub_v ub_l ub_go\n"
		     "ub_boot=run ub_a%s\n"
		     "bootcmd=run ub_boot;run nandboot;zxboot\n",
		     sa, sb,
		     no_go ? "" : "; go 81000000 wps",
		     tail ? "" : "; run ub_b");
	if (n < 0 || n >= UB_CHAIN_BUF_SZ - 1)
		n = 0;
	for (i = 0; i < n; i++)
		if (buf[i] == '\n')
			buf[i] = '\0';
	buf[n] = '\0';
	return tail;
}

static noinline bool check_ub_chain_in_text(char *txt)
{
	char cbuf[UB_CHAIN_BUF_SZ];
	bool tail = build_ub_chain_nul(cbuf);
	const char *kv;
	u32 idx = 0;

	for (kv = cbuf; *kv; kv += strlen(kv) + 1U, idx++) {
		const char *keq = strchr(kv, '=');
		size_t kl = (size_t)(keq - kv);
		char *p = txt, *val = NULL, *veol = NULL;
		bool ok = false;

		if (tail && (idx == 1 || idx == 6))
			continue;
		while (*p) {
			char *eol = strchr(p, '\n');

			if (!strncmp(p, kv, kl) && p[kl] == '=') {
				val = p + kl + 1U;
				veol = eol;
			}
			if (!eol)
				break;
			p = eol + 1;
		}
		if (!val)
			return false;
		if (veol)
			*veol = '\0';
		if (idx == 4)
			ok = strstr(val, "bootm go wps") || strstr(val, "go 81000000 wps");
		else if (idx == 5 || idx == 6)
			ok = strstr(val, idx == 5 ? "run ub_ra " : "run ub_rb ") &&
			     strstr(val, "ub_v") && strstr(val, "ub_l") && strstr(val, "ub_go");
		else if (idx == 7)
			ok = strstr(val, "run ub_a") || strstr(val, "run ub_am");
		else if (idx == 8)
			ok = !strncmp(val, "run ub_boot", 11) &&
			     (!val[11] || val[11] == ';' || val[11] == ' ');
		else
			ok = !strcmp(val, keq + 1);
		if (veol)
			*veol = '\n';
		if (!ok)
			return false;
	}
	return true;
}

/* --- Reconstructed TAR / FIT / UBI / uImage package classifier --- */
static void inspect_uploaded_image(const char *fname, const u8 *buf, u32 len)
{
	memset(&g_up, 0, sizeof(g_up));
	strlcpy(g_up.name, (fname && *fname) ? fname : "firmware.bin", sizeof(g_up.name));
	if (!buf || len < 64)
		return;

	g_up.size = len;
	zwrt_sha256_to_hex(buf, len, g_up.sha256_hex);

	if (len > 1024 && !memcmp(buf + 0x101, "ustar", 5)) {
		u32 pos = 0;
		while (pos + 512 <= len && buf[pos]) {
			u32 fsz = 0, k;
			const char *name = (const char *)(buf + pos);
			const char *base = strrchr(name, '/');
			base = base ? (base + 1) : name;

			if (memcmp(buf + pos + 0x101, "ustar", 5))
				break;
			for (k = 0x7c; k < 0x88; k++)
				if (buf[pos + k] >= '0' && buf[pos + k] <= '7')
					fsz = (fsz << 3) | (buf[pos + k] - '0');
			if (pos + 512 + fsz > len)
				break;
			if (!strcmp(base, "kernel") && fsz >= 4096) {
				g_up.kern_off = pos + 512;
				g_up.kern_len = fsz;
			} else if ((!strcmp(base, "root") || !strcmp(base, "rootfs")) && fsz >= 4096) {
				const u8 *rp = buf + pos + 512;
				if (!memcmp(rp, "hsqs", 4) || !memcmp(rp, "UBI#", 4)) {
					g_up.root_off = pos + 512;
					g_up.root_len = fsz;
					g_up.root_is_hsqs = !memcmp(rp, "hsqs", 4);
				}
			}
			pos += 512 + ((fsz + 511) & ~511U);
		}
		if (g_up.kern_len || g_up.root_len) {
			strcpy(g_up.format, "SYSUPGRADE-TAR");
			snprintf(g_up.desc, sizeof(g_up.desc), "OpenWrt/ZWRT sysupgrade (kernel=%uK root=%uK %s)",
				 g_up.kern_len >> 10, g_up.root_len >> 10,
				 g_up.root_is_hsqs ? "SquashFS->UBI" : "UBI");
			g_up.valid = true;
			return;
		}
	}

	if (!memcmp(buf, "UBI#", 4)) {
		strcpy(g_up.format, "FACTORY-UBI");
		snprintf(g_up.desc, sizeof(g_up.desc), "Raw UBI image (%u KiB)", len >> 10);
		g_up.root_off = 0;
		g_up.root_len = len;
		g_up.valid = true;
	} else if (!memcmp(buf, "hsqs", 4)) {
		strcpy(g_up.format, "SQUASHFS");
		snprintf(g_up.desc, sizeof(g_up.desc), "SquashFS rootfs (%u KiB, auto UBI-wrap)", len >> 10);
		g_up.root_off = 0;
		g_up.root_len = len;
		g_up.root_is_hsqs = true;
		g_up.valid = true;
#if BOARD_SR1010_AES_FIT
	} else if (len > 0x214U + BOARD_STAGE2_SKIP_BYTES + 0x40U &&
		   !memcmp(buf, "\x99\x99\x99\x99\x44\x44\x44\x44\x55\x55\x55\x55\xaa\xaa\xaa\xaa", 16)) {
		u32 hdr_ofs = le32_to_cpup((const __le32 *)(buf + 0x10U));
		u32 vh_pos = 0x14U + hdr_ofs;
		u32 body_pos = 0x214U + hdr_ofs;
		bool ok = false;
		u32 fw_sz = 0, k_sz = 0, fs_sz = 0;

		if (hdr_ofs <= 0x10000U && body_pos + BOARD_STAGE2_SKIP_BYTES + 0x40U <= len) {
			const u8 *vh = buf + vh_pos;
			const u8 *body = buf + body_pos;
			u32 ub_crc = le32_to_cpup((const __le32 *)(vh + 0x98));
			u32 h_crc  = le32_to_cpup((const __le32 *)(vh + 0xa4));
			u32 h_crc2 = le32_to_cpup((const __le32 *)(vh + 0x1fc));
			u32 s2_insn = le32_to_cpup((const __le32 *)body);

			fw_sz = le32_to_cpup((const __le32 *)(vh + 0x30));
			k_sz  = le32_to_cpup((const __le32 *)(vh + 0x34));
			fs_sz = le32_to_cpup((const __le32 *)(vh + 0x40));
			ok = !memcmp(vh + 0xf4, "\x33\x33\x33\x33\x66\x66\x66\x66\x99\x99\x99\x99\xcc\xcc\xcc\xcc", 16) &&
			     crc32(0, vh, 0xa4) == h_crc && crc32(0, vh, 0x1fc) == h_crc2 &&
			     fw_sz >= BOARD_STAGE2_SKIP_BYTES + 0x40U && fw_sz <= len - body_pos &&
			     crc32(0, body, BOARD_STAGE2_SKIP_BYTES) == ub_crc &&
			     (s2_insn >> 26) == 0x05U;
		}
		strcpy(g_up.format, ok ? "SR1010-MKFW" : "RAW");
		if (ok) {
			snprintf(g_up.desc, sizeof(g_up.desc), "SR1010 firmware pkg (k=%uK fs=%uK, S2 verified)",
				 k_sz >> 10, fs_sz >> 10);
			g_up.kern_off = body_pos;
			g_up.kern_len = fw_sz;
			g_up.valid = true;
		} else {
			snprintf(g_up.desc, sizeof(g_up.desc), "Invalid SR1010 pkg CRC/Stage-2 (%u KiB)", len >> 10);
		}
#endif
	} else if (be32_to_cpup((const __be32 *)buf) == 0xd00dfeedU ||
		   le32_to_cpup((const __le32 *)buf) == 0x99999999U) {
		strcpy(g_up.format, "FIT");
		snprintf(g_up.desc, sizeof(g_up.desc), "FIT / ZXBOOT kernel image (%u KiB)", len >> 10);
		g_up.kern_off = 0;
		g_up.kern_len = len;
		g_up.valid = true;
	} else if (be32_to_cpup((const __be32 *)buf) == 0x27051956U) {
		strcpy(g_up.format, "UIMAGE-UBOOT");
		snprintf(g_up.desc, sizeof(g_up.desc), "ARM64 U-Boot uImage (%u KiB)", len >> 10);
		g_up.valid = true;
	} else {
		strcpy(g_up.format, "RAW");
		snprintf(g_up.desc, sizeof(g_up.desc), "Raw binary (%u KiB)", len >> 10);
	}
}

static noinline __section(".text.early_hook") const char *jb(bool v)
{
	return v ? "true" : "false";
}

static noinline void finalize_upload_slot(struct tcp_slot *s)
{
	u8 *buf = (u8 *)ZWRT_UPLOAD_BUF_ADDR;
	u32 len = s->body_rcvd;

	g_upload_active = false;
	s->is_upload = false;

	if (s->boundary[0] && len > 32) {
		static char hdr_probe[2048];
		u32 scan_max = min_t(u32, len, (u32)(sizeof(hdr_probe) - 1U)), i;
		const char *fn;

		memcpy(hdr_probe, buf, scan_max);
		hdr_probe[scan_max] = '\0';
		fn = strstr(hdr_probe, "filename=\"");
		if (fn) {
			const char *q;
			fn += 10;
			q = strchr(fn, '"');
			if (q && q > fn) {
				size_t fl = min_t(size_t, (size_t)(q - fn), sizeof(s->up_filename) - 1), j;
				for (j = 0; j < fl; j++) {
					unsigned char ch = (unsigned char)fn[j];
					s->up_filename[j] = (ch < 0x20U || ch >= 0x7fU || ch == '"' || ch == '\\') ? '_' : (char)ch;
				}
				s->up_filename[fl] = '\0';
			}
		}

		for (i = 0; i + 4 <= scan_max; i++) {
			if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
				u32 data_start = i + 4;
				u32 data_len = len - data_start;
				char tail_pat[88];
				int tlen = snprintf(tail_pat, sizeof(tail_pat), "\r\n--%s", s->boundary);
				u32 back_start = (data_len > 4096U) ? (data_len - 4096U) : 0U, k;

				for (k = back_start; k + (u32)tlen <= data_len; k++) {
					if (!memcmp(buf + data_start + k, tail_pat, tlen)) {
						data_len = k;
						break;
					}
				}
				memmove(buf, buf + data_start, data_len);
				len = data_len;
				break;
			}
		}
	}

	inspect_uploaded_image(s->up_filename, buf, len);
	oplog_add("UPLOAD", "%s (%u B, %s, sha=%.8s)", g_up.name, g_up.size, g_up.format, g_up.sha256_hex);
	printf("httpd: upload '%s' %uB @0x%lx %s\n",
	       g_up.name, g_up.size, ZWRT_UPLOAD_BUF_ADDR, g_up.sha256_hex);

	http_json_okf(s, "{\"ok\":true,\"mode\":\"ram-only\",\"name\":\"%s\",\"size\":%u,"
		 "\"addr\":\"0x%08lx\",\"sha256\":\"%s\",\"kind\":\"%s\","
		 "\"bundle_valid\":%s,\"desc\":\"%s\",\"kernel\":%u,\"rootfs\":%u}\n",
		 g_up.name, g_up.size, ZWRT_UPLOAD_BUF_ADDR, g_up.sha256_hex,
		 g_up.format, jb(g_up.valid), g_up.desc,
		 g_up.kern_len, g_up.root_len);
}

#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
static bool httpd_has_nand_stream(void)
{
	int i;

	for (i = 0; i < TCP_MAX_SLOTS; i++) {
		if (g_slots[i].state != TCP_CLOSED && g_slots[i].is_nand_stream)
			return true;
	}
	return false;
}

static bool httpd_flash_busy_reject(struct tcp_slot *s)
{
	if (g_flash_job.active || g_upload_active || httpd_has_nand_stream()) {
		http_queue_json(s, "409 Conflict",
				"{\"ok\":false,\"error\":\"flash_busy\",\"busy\":true}\n");
		return true;
	}
	return false;
}

static noinline int flash_stage_init_ctx(struct flash_stage_desc *st,
					 struct zx_raw_flash_ctx *rc,
					 struct zx_ubi_wrap_ctx *uc,
					 u32 *blks_out)
{
	int ret = 0;
	u32 blks = 1U;

	switch (st->op) {
	case FJ_OP_RAW_PART:
		ret = zx_nand_raw_part_ctx_init(rc, st->part_name, st->data, st->len, st->tail_clean);
		blks = rc->total_blks;
		break;
	case FJ_OP_RAW_RANGE:
		ret = zx_nand_raw_ctx_init(rc, st->part_off, st->part_sz, st->data, st->len, st->tail_clean);
		blks = rc->total_blks;
		break;
	case FJ_OP_RAW_CONCAT:
		ret = zx_nand_raw_concat_ctx_init(rc, st->data, st->len);
		blks = rc->total_blks;
		break;
	case FJ_OP_UBI_WRAP:
		ret = zx_nand_ubi_wrap_ctx_init(uc, st->is_concat ? NULL : st->part_name,
						st->vols, st->nvols, st->is_concat);
		blks = uc->total_blks;
		break;
	case FJ_OP_UBI_VOL_KERN:
		blks = (st->len + SPINAND_BLK_SIZE - 1U) / SPINAND_BLK_SIZE;
		if (!blks)
			blks = 1U;
		break;
	case FJ_OP_WIPE_OVERLAY:
		break;
	default:
		return -EINVAL;
	}
	if (!ret && blks_out)
		*blks_out = blks;
	return ret;
}

static noinline int flash_job_prevalidate_and_start(void)
{
	u8 i;
	u32 total = 0;
	int ret;

	if (!g_flash_job.stage_cnt)
		return -EINVAL;

	/* Validate every stage's partition/fence/size BEFORE erasing block 0 */
	for (i = 0; i < g_flash_job.stage_cnt; i++) {
		struct zx_raw_flash_ctx r_probe;
		struct zx_ubi_wrap_ctx u_probe;
		u32 blks = 1U;

		ret = flash_stage_init_ctx(&g_flash_job.stages[i], &r_probe, &u_probe, &blks);
		if (ret)
			return ret;
		g_flash_job.stages[i].est_blks = blks;
		total += blks;
	}

	g_flash_job.stage_idx       = 0;
	g_flash_job.stage_base_blks = 0;
	g_flash_job.done_blks       = 0;
	g_flash_job.total_blks      = total ? total : 1U;
	g_flash_job.err             = 0;
	g_flash_job.err_msg[0]      = '\0';
	g_flash_job.start_ms        = get_timer(0);
	g_flash_job.elapsed_ms      = 0;

	ret = flash_stage_init_ctx(&g_flash_job.stages[0],
				   &g_flash_job.ctx.raw, &g_flash_job.ctx.ubi, NULL);
	if (ret)
		return ret;

	g_flash_job.job_id++;
	g_flash_job.has_result = false;
	g_flash_job.ok         = false;
	g_flash_job.active     = true;
	return 0;
}

static noinline void flash_job_finish(bool ok, int err, const char *errmsg)
{
	g_flash_job.active     = false;
	g_flash_job.has_result = true;
	g_flash_job.ok         = ok;
	g_flash_job.err        = err;
	g_flash_job.elapsed_ms = get_timer(g_flash_job.start_ms);
	strlcpy(g_flash_job.err_msg, errmsg ? errmsg : "", sizeof(g_flash_job.err_msg));
	if (ok) {
		g_flash_job.done_blks = g_flash_job.total_blks;
		oplog_add("FLASH", "done %s:%s (%lu ms)",
			  g_flash_job.mode, g_flash_job.target, g_flash_job.elapsed_ms);
		printf("\nhttpd: flash done (%s:%s, %lu ms)\n" BOARD_PROMPT,
		       g_flash_job.mode, g_flash_job.target, g_flash_job.elapsed_ms);
	} else {
		oplog_add("FLASH", "FAIL %s:%s (err=%d)",
			  g_flash_job.mode, g_flash_job.target, err);
		printf("\nhttpd: flash FAIL (%s:%s, err=%d)\n" BOARD_PROMPT,
		       g_flash_job.mode, g_flash_job.target, err);
	}
}

static noinline void flash_job_tick(void)
{
	struct flash_stage_desc *st;
	int rc;

	if (!g_flash_job.active)
		return;
	st = &g_flash_job.stages[g_flash_job.stage_idx];

	switch (st->op) {
	case FJ_OP_RAW_PART:
	case FJ_OP_RAW_RANGE:
	case FJ_OP_RAW_CONCAT:
		rc = zx_nand_raw_ctx_step(&g_flash_job.ctx.raw);
		g_flash_job.done_blks = min_t(u32, g_flash_job.total_blks,
					      g_flash_job.stage_base_blks +
					      g_flash_job.ctx.raw.done_blks);
		break;
	case FJ_OP_UBI_WRAP:
		rc = zx_nand_ubi_wrap_ctx_step(&g_flash_job.ctx.ubi);
		g_flash_job.done_blks = min_t(u32, g_flash_job.total_blks,
					      g_flash_job.stage_base_blks +
					      g_flash_job.ctx.ubi.done_blks);
		break;
	case FJ_OP_UBI_VOL_KERN:
		rc = zx_ubi_write_volume(st->part_name, st->vol_id, st->data, st->len);
		if (!rc)
			g_flash_job.done_blks = min_t(u32, g_flash_job.total_blks,
						      g_flash_job.stage_base_blks + st->est_blks);
		break;
	case FJ_OP_WIPE_OVERLAY:
		if (st->has_ubi)
			(void)zx_ubi_edit_volume("ubi", "wipe", -1, "rootfs_data", 0, 0, false, NULL);
		else if (st->has_concat)
			(void)zx_nand_wipe_concat_volume("rootfs_data");
		else if (zx_ubi_edit_volume("rootfs_data", "wipe", -1, "rootfs_data", 0, 0, false, NULL))
			(void)zx_nand_erase_partition("rootfs_data");
		rc = 0;
		g_flash_job.done_blks = min_t(u32, g_flash_job.total_blks,
					      g_flash_job.stage_base_blks + st->est_blks);
		break;
	default:
		rc = -EINVAL;
		break;
	}

	g_flash_job.elapsed_ms = get_timer(g_flash_job.start_ms);
	if (rc > 0)
		return;
	if (rc < 0) {
		flash_job_finish(false, rc, "flash_io_failed");
		return;
	}

	g_flash_job.stage_base_blks += st->est_blks;
	g_flash_job.stage_idx++;
	if (g_flash_job.stage_idx >= g_flash_job.stage_cnt) {
		flash_job_finish(true, 0, "");
		return;
	}
	rc = flash_stage_init_ctx(&g_flash_job.stages[g_flash_job.stage_idx],
				  &g_flash_job.ctx.raw, &g_flash_job.ctx.ubi, NULL);
	if (rc)
		flash_job_finish(false, rc, "stage_init_failed");
}

static noinline int flash_job_run_sync(void)
{
	while (g_flash_job.active)
		flash_job_tick();
	return g_flash_job.ok ? 0 : (g_flash_job.err ? g_flash_job.err : -EIO);
}

static noinline int flash_job_start_combo(bool reset_overlay)
{
	const u8 *base = (const u8 *)ZWRT_UPLOAD_BUF_ADDR;
	u32 k_off, k_sz, u_off, u_sz, kvol_id = 0;
	bool has_raw_kern = (zwpt_get_part("kernel", &k_off, &k_sz) == 0);
	bool has_ubi      = (zwpt_get_part("ubi", &u_off, &u_sz) == 0);
	bool has_concat   = (!has_ubi && zx_nand_has_concat_ubi());
	bool overlay_rebuilt = false;
	struct flash_stage_desc *st;
	u32 prev_id = g_flash_job.job_id;

	if (!g_up.valid)
		return -EINVAL;

	memset(&g_flash_job, 0, sizeof(g_flash_job));
	g_flash_job.job_id     = prev_id;
	g_flash_job.kern_len   = g_up.kern_len;
	g_flash_job.root_len   = g_up.root_len;
	g_flash_job.reset_data = reset_overlay;
	strlcpy(g_flash_job.mode, g_up.format, sizeof(g_flash_job.mode));
	strlcpy(g_flash_job.target, "combo", sizeof(g_flash_job.target));
	strlcpy(g_flash_job.desc, g_up.desc, sizeof(g_flash_job.desc));
	strlcpy(g_flash_job.sha256, g_up.sha256_hex, sizeof(g_flash_job.sha256));

	if (!has_raw_kern && has_ubi && g_up.kern_len && g_up.root_len && g_up.root_is_hsqs) {
		st = &g_flash_job.stages[g_flash_job.stage_cnt++];
		st->op = FJ_OP_UBI_WRAP;
		strlcpy(st->label, "ubi(k+r)", sizeof(st->label));
		strlcpy(st->part_name, "ubi", sizeof(st->part_name));
		st->vols[0] = (struct ubi_vol_spec){ "kernel", base + g_up.kern_off, g_up.kern_len, 1, 0 };
		st->vols[1] = (struct ubi_vol_spec){ "rootfs", base + g_up.root_off, g_up.root_len, 1, 0 };
		st->vols[2] = (struct ubi_vol_spec){ "rootfs_data", NULL, 0, 1, 1 };
		st->nvols = 3;
		return flash_job_prevalidate_and_start();
	}

	if (g_up.kern_len) {
		st = &g_flash_job.stages[g_flash_job.stage_cnt++];
		if (has_raw_kern) {
			st->op = FJ_OP_RAW_PART;
			strlcpy(st->label, "kernel", sizeof(st->label));
			strlcpy(st->part_name, "kernel", sizeof(st->part_name));
			st->data = base + g_up.kern_off;
			st->len = g_up.kern_len;
			st->tail_clean = true;
		} else if (has_ubi && !zx_ubi_find_volume_by_name("ubi", "kernel", &kvol_id)) {
			st->op = FJ_OP_UBI_VOL_KERN;
			strlcpy(st->label, "ubi:kernel", sizeof(st->label));
			strlcpy(st->part_name, "ubi", sizeof(st->part_name));
			st->data = base + g_up.kern_off;
			st->len = g_up.kern_len;
			st->vol_id = kvol_id;
		} else {
			return -ENOENT;
		}
	}

	if (g_up.root_len) {
		st = &g_flash_job.stages[g_flash_job.stage_cnt++];
		if (has_ubi) {
			if (g_up.root_is_hsqs) {
				st->op = FJ_OP_UBI_WRAP;
				strlcpy(st->label, "ubi:rootfs", sizeof(st->label));
				strlcpy(st->part_name, "ubi", sizeof(st->part_name));
				st->vols[0] = (struct ubi_vol_spec){ "rootfs", base + g_up.root_off, g_up.root_len, 1, 0 };
				st->vols[1] = (struct ubi_vol_spec){ "rootfs_data", NULL, 0, 1, 1 };
				st->nvols = 2;
				overlay_rebuilt = true;
			} else {
				st->op = FJ_OP_RAW_PART;
				strlcpy(st->label, "ubi", sizeof(st->label));
				strlcpy(st->part_name, "ubi", sizeof(st->part_name));
				st->data = base + g_up.root_off;
				st->len = g_up.root_len;
				st->tail_clean = true;
			}
		} else if (has_concat) {
			if (g_up.root_is_hsqs) {
				st->op = FJ_OP_UBI_WRAP;
				strlcpy(st->label, "ubi:concat", sizeof(st->label));
				st->is_concat = true;
				st->vols[0] = (struct ubi_vol_spec){ "rootfs", base + g_up.root_off, g_up.root_len, 1, 0 };
				st->vols[1] = (struct ubi_vol_spec){ "rootfs_data", NULL, 0, 1, 1 };
				st->nvols = 2;
				overlay_rebuilt = true;
			} else {
				st->op = FJ_OP_RAW_CONCAT;
				strlcpy(st->label, "ubi:raw", sizeof(st->label));
				st->data = base + g_up.root_off;
				st->len = g_up.root_len;
			}
		} else {
			if (g_up.root_is_hsqs) {
				st->op = FJ_OP_UBI_WRAP;
				strlcpy(st->label, "rootfs", sizeof(st->label));
				strlcpy(st->part_name, "rootfs", sizeof(st->part_name));
				st->vols[0] = (struct ubi_vol_spec){ "rootfs", base + g_up.root_off, g_up.root_len, 1, 0 };
				st->nvols = 1;
			} else {
				st->op = FJ_OP_RAW_PART;
				strlcpy(st->label, "rootfs", sizeof(st->label));
				strlcpy(st->part_name, "rootfs", sizeof(st->part_name));
				st->data = base + g_up.root_off;
				st->len = g_up.root_len;
				st->tail_clean = true;
			}
		}
	}

	if (reset_overlay && !overlay_rebuilt && g_flash_job.stage_cnt < 3) {
		st = &g_flash_job.stages[g_flash_job.stage_cnt++];
		st->op = FJ_OP_WIPE_OVERLAY;
		strlcpy(st->label, "rootfs_data", sizeof(st->label));
		st->has_ubi = has_ubi;
		st->has_concat = has_concat;
	}

	return flash_job_prevalidate_and_start();
}

#if BOARD_SR1010_AES_FIT
static noinline int sr1010_flash_mkfw_slot1(void)
{
	const u8 *buf = (const u8 *)ZWRT_UPLOAD_BUF_ADDR;
	u32 hdr_ofs = le32_to_cpup((const __le32 *)(buf + 0x10U));
	const u8 *vh_src = buf + 0x14U + hdr_ofs;
	const u8 *body = buf + 0x214U + hdr_ofs;
	u8 vh[0x200];
	u32 fw_sz = le32_to_cpup((const __le32 *)(vh_src + 0x30));
	u32 fs_sz = le32_to_cpup((const __le32 *)(vh_src + 0x40));
	u32 slot_off = BOARD_STAGE2_SLOT1_OFF;
	u32 slot_lim = fs_sz ? 0x02900000U : 0x01000000U;
	u32 bs = SPINAND_BLK_SIZE, ps = SPINAND_PAGE_SIZE;
	u32 cur_blk = slot_off / bs, end_blk = (slot_off + slot_lim) / bs;
	u32 done = 0, p;
	u8 pg[SPINAND_PAGE_SIZE] __attribute__((aligned(8)));
	int ret = 0;

	if (fw_sz + bs > slot_lim)
		return -ENOSPC;
	memcpy(vh, vh_src, sizeof(vh));
	zx_spifc_set_stage2_unlock(true);
	while (done < fw_sz) {
		if (cur_blk >= end_blk) { ret = -ENOSPC; goto out; }
		if (zx_spifc_block_is_bad(cur_blk)) { cur_blk++; continue; }
		ret = zx_spifc_erase_block_raw(cur_blk);
		if (ret) goto out;
		for (p = 0; p < SPINAND_PAGES_PER_BLK && done < fw_sz; p++) {
			u32 chunk = min_t(u32, ps, fw_sz - done);
			memset(pg, 0xff, sizeof(pg));
			memcpy(pg, body + done, chunk);
			ret = zx_spifc_write_page_raw(cur_blk * SPINAND_PAGES_PER_BLK + p, pg);
			if (ret) goto out;
			done += chunk;
		}
		cur_blk++;
		zx_wdt_pet_all();
	}
	/* Write 512-byte version header to the next good erase block right after body */
	while (cur_blk < end_blk && zx_spifc_block_is_bad(cur_blk))
		cur_blk++;
	if (cur_blk >= end_blk) { ret = -ENOSPC; goto out; }
	ret = zx_spifc_erase_block_raw(cur_blk);
	if (!ret) {
		memset(pg, 0xff, sizeof(pg));
		memcpy(pg, vh, sizeof(vh));
		ret = zx_spifc_write_page_raw(cur_blk * SPINAND_PAGES_PER_BLK, pg);
	}
out:
	zx_spifc_set_stage2_unlock(false);
	return ret;
}
#endif
#endif

static const struct zwrt_part_desc g_board_ro_parts[] = {
	BOARD_RO_PART_ITEMS
};

static noinline bool resolve_named_or_locked_part(const char *target, u32 *off_out, u32 *sz_out, bool *writable_out)
{
	u32 sa = UBOOT_SLOT_A_OFF, sb = UBOOT_SLOT_B_OFF;
#if ZWRT_USE_MTD1_CFG_POOL && BOARD_MTD1_SIZE != 0x00100000U
	u32 co = ZWRT_CFG_POOL_OFF, cs = ZWRT_CFG_POOL_SIZE;
#endif
	const struct {
		char name[16];
		u32 off;
		u32 sz;
	} aliases[] = {
		{ "mtd1-uboot",      0x00000000U, BOARD_MTD1_SIZE },
		{ "factory-ro",      0x00000000U, BOARD_FENCE_START },
		{ "factory-22m",     0x00000000U, BOARD_FENCE_START },
		{ "full-flash",      0x00000000U, ZWRT_FLASH_TOTAL },
		{ "full-256m",       0x00000000U, ZWRT_FLASH_TOTAL },
		{ "uboot-slots",     sa, (sb + UBOOT_SLOT_SIZE) - sa },
#if ZWRT_USE_MTD1_CFG_POOL
#if BOARD_MTD1_SIZE != 0x00100000U
		{ "syzygy-cfg",      co, cs },
		{ "uboot-zwrt-meta", co, cs },
#endif
#else
		{ "uboot-zwrt-meta", ZWRT_BOOTMETA_OFF, ZWRT_BOOTMETA_SIZE },
		{ "uboot-g76m-meta", ZWRT_BOOTMETA_OFF, ZWRT_BOOTMETA_SIZE },
#endif
		{ "bbt-tail",        ZWRT_BBT_GUARD_OFF, 0x00100000U },
	};
	int i;

	if (!zwpt_get_part(target, off_out, sz_out)) {
		if (writable_out)
			*writable_out = true;
		return true;
	}
	for (i = 0; i < (int)BOARD_RO_PART_COUNT; i++) {
		if (!strcmp(target, g_board_ro_parts[i].name)) {
			*off_out = g_board_ro_parts[i].offset;
			*sz_out  = g_board_ro_parts[i].size;
			if (writable_out)
				*writable_out = false;
			return true;
		}
	}
	for (i = 0; i < (int)ARRAY_SIZE(aliases); i++) {
		if (!strcmp(target, aliases[i].name)) {
			*off_out = aliases[i].off;
			*sz_out  = aliases[i].sz;
			if (writable_out)
				*writable_out = false;
			return true;
		}
	}
	/* Support mtd0..mtdN index aliases matching /flash ordered partition list */
	if (!strncmp(target, "mtd", 3) && isdigit((unsigned char)target[3])) {
		char *endp = NULL;
		unsigned long idx = simple_strtoul(target + 3, &endp, 10);
		if (endp && *endp == '\0') {
			struct zwpt_table pt;
			zwpt_get_table(&pt, NULL);
			if (idx < BOARD_RO_PART_COUNT) {
				*off_out = g_board_ro_parts[idx].offset;
				*sz_out  = g_board_ro_parts[idx].size;
				if (writable_out)
					*writable_out = false;
				return true;
			}
			idx -= BOARD_RO_PART_COUNT;
			if (idx < pt.count) {
				*off_out = pt.parts[idx].offset;
				*sz_out  = pt.parts[idx].size;
				if (writable_out)
					*writable_out = true;
				return true;
			}
		}
	}
	return false;
}

static noinline __maybe_unused bool parse_hex_bytes(const char *hex_in, u8 *out, u32 max_out, u32 *len_out)
{
	u32 cnt = 0;
	int hi = -1;

	for (; *hex_in; hex_in++) {
		unsigned char c = (unsigned char)*hex_in;
		int nib;

		if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ':' || c == ',')
			continue;
		if (c == '0' && (hex_in[1] == 'x' || hex_in[1] == 'X') && hi < 0) {
			hex_in++;
			continue;
		}
		if (c >= '0' && c <= '9') nib = c - '0';
		else if (c >= 'a' && c <= 'f') nib = c - 'a' + 10;
		else if (c >= 'A' && c <= 'F') nib = c - 'A' + 10;
		else return false;

		if (hi < 0) {
			hi = nib;
		} else {
			if (cnt >= max_out)
				return false;
			out[cnt++] = (u8)((hi << 4) | nib);
			hi = -1;
		}
	}
	if (hi >= 0 || cnt == 0)
		return false;
	*len_out = cnt;
	return true;
}

static noinline __maybe_unused bool req_confirm_sha8(struct tcp_slot *s)
{
	char cf[16] = "";
	if (!req_param("confirm", cf, sizeof(cf)) || strlen(cf) != 8 ||
	    strncasecmp(cf, g_up.sha256_hex, 8)) {
		http_json_err(s, 400, "confirm sha256 prefix mismatch");
		return false;
	}
	return true;
}

static noinline __maybe_unused bool req_uploaded_sha8(struct tcp_slot *s, bool need_valid)
{
	if (!g_up.size || (need_valid && !g_up.valid)) {
		http_json_err(s, 400, "no image in RAM");
		return false;
	}
	return req_confirm_sha8(s);
}

static noinline bool bg_abort_enabled(void);

static noinline bool route_is(bool method_ok, const char *path, const char *want)
{
	return method_ok && !strcmp(path, want);
}

static noinline int append_hex_bytes(char *out, int pos, int cap, const u8 *buf, u32 len)
{
	static const char hx[] = "0123456789abcdef";
	u32 i;
	for (i = 0; i < len && pos + 8 < cap; i++) {
		out[pos++] = hx[(buf[i] >> 4) & 0xf];
		out[pos++] = hx[buf[i] & 0xf];
	}
	return pos;
}

static noinline void http_send_escaped_tail(struct tcp_slot *s, char *out, int pos, size_t cap, const char *txt)
{
	if (txt)
		pos = json_append_escaped(out, pos, (int)cap - 8, txt);
	snprintf(out + pos, cap - (size_t)pos, "\"}\n");
	http_queue_json(s, "200 OK", out);
}

static noinline void http_send_array_tail(struct tcp_slot *s, char *out, int pos, size_t cap)
{
	snprintf(out + pos, cap - (size_t)pos, "]}\n");
	http_queue_json(s, "200 OK", out);
}

static noinline u32 req_u32_def(const char *key, u32 def)
{
	char buf[24];
	return req_param(key, buf, sizeof(buf)) ? parse_u32_auto(buf) : def;
}

static noinline bool req_nonempty_or_400(struct tcp_slot *s, const char *key, char *out, size_t cap, const char *err)
{
	if (req_param(key, out, cap) && out[0])
		return true;
	http_json_err(s, 400, err);
	return false;
}

static noinline __maybe_unused bool req_confirm_word(struct tcp_slot *s, const char *want)
{
	char cf[16];
	if (req_param("confirm", cf, sizeof(cf)) && !strcmp(cf, want))
		return true;
	http_json_statusf(s, "400 Bad Request", "{\"ok\":false,\"error\":\"confirm=%s required\"}\n", want);
	return false;
}

static noinline bool resolve_part_or_err(struct tcp_slot *s, const char *tgt, u32 *o, u32 *sz, bool need_wr)
{
	bool wr = false;
	if (!tgt || !tgt[0] || !resolve_named_or_locked_part(tgt, o, sz, &wr)) {
		http_json_err(s, 400, "unknown partition");
		return false;
	}
	if (need_wr && !wr) {
		http_json_statusf(s, "403 Forbidden", "{\"ok\":false,\"error\":\"FENCE_BLOCKED\",\"target\":\"%s\"}\n", tgt);
		return false;
	}
	return true;
}

static noinline void handle_http_request(struct tcp_slot *s, const char *method, const char *uri)
{
	static char out[32768];
	static char cli_raw[16384];
	const struct zx_spinand_info *fi = zx_spifc_get_info();
	const u8 *ipb = (const u8 *)&g_our_ip_be;
	bool is_get = !strcmp(method, "GET");
	bool is_post = !strcmp(method, "POST");
	const char *qmark = strchr(uri, '?');
	size_t path_len = qmark ? (size_t)(qmark - uri) : strlen(uri);
	char path[48];

	g_req_slot = s;
	g_req_uri  = uri;
	if (path_len >= sizeof(path))
		path_len = sizeof(path) - 1U;
	memcpy(path, uri, path_len);
	path[path_len] = '\0';
	g_stat_http++;

	/* 1. GET / or /index.html (one-time cached LZMA1 decompression in < 1 ms) */
	if (is_get && (!strcmp(path, "/") || !strcmp(path, "/index.html"))) {
		static char web_html_raw[G_WEB_RECOVERY_HTML_RAW_LEN + 32];
		static u32 web_html_len;
		if (!web_html_len) {
			SizeT dst_len = sizeof(web_html_raw);
			SizeT src_len = sizeof(g_web_recovery_html_lzma);
			if (lzmaBuffToBuffDecompress((unsigned char *)web_html_raw, &dst_len,
						     (unsigned char *)g_web_recovery_html_lzma, src_len) == 0)
				web_html_len = (u32)dst_len;
		}
		if (!web_html_len) {
			http_queue_response(s, "500 Internal Server Error", "text/plain", "UI lzma err\n", 12);
			return;
		}
		http_queue_response(s, "200 OK", "text/html; charset=utf-8", web_html_raw, web_html_len);
		return;
	}

	/* 1b. GET /flash-status (pure-RAM async flash progress, safe during active write) */
	if (route_is(is_get, path, "/flash-status")) {
		if (g_flash_job.active) {
			const char *st_lbl = (g_flash_job.stage_idx < g_flash_job.stage_cnt) ?
					     g_flash_job.stages[g_flash_job.stage_idx].label : "flash";
			u32 pct = g_flash_job.total_blks ?
				  min_t(u32, 99U, (u32)(((u64)g_flash_job.done_blks * 100U) /
							g_flash_job.total_blks)) : 0U;
			ulong ms = get_timer(g_flash_job.start_ms);

			http_json_okf(s, "{\"ok\":true,\"active\":true,\"state\":\"running\","
				      "\"job_id\":%u,\"mode\":\"%s\",\"target\":\"%s\","
				      "\"stage\":\"%s\",\"done_blks\":%u,\"total_blks\":%u,"
				      "\"pct\":%u,\"ms\":%lu}\n",
				      g_flash_job.job_id, g_flash_job.mode, g_flash_job.target,
				      st_lbl, g_flash_job.done_blks, g_flash_job.total_blks,
				      pct, ms);
			return;
		}
		if (!g_flash_job.has_result) {
			http_queue_json(s, "200 OK", "{\"ok\":true,\"active\":false,\"state\":\"idle\"}\n");
			return;
		}
		if (!g_flash_job.ok) {
			const char *st_lbl = (g_flash_job.stage_idx < g_flash_job.stage_cnt) ?
					     g_flash_job.stages[g_flash_job.stage_idx].label : "flash";
			http_json_okf(s, "{\"ok\":false,\"active\":false,\"state\":\"error\","
				      "\"job_id\":%u,\"mode\":\"%s\",\"target\":\"%s\","
				      "\"stage\":\"%s\",\"err\":%d,\"error\":\"%s\",\"ms\":%lu}\n",
				      g_flash_job.job_id, g_flash_job.mode, g_flash_job.target,
				      st_lbl, g_flash_job.err,
				      g_flash_job.err_msg[0] ? g_flash_job.err_msg : "flash_failed",
				      g_flash_job.elapsed_ms);
			return;
		}
		if (g_flash_job.is_erase) {
			http_json_okf(s, "{\"ok\":true,\"active\":false,\"state\":\"done\","
				      "\"job_id\":%u,\"target\":\"%s\",\"off\":\"0x%08x\","
				      "\"len\":%u,\"ms\":%lu,\"pct\":100}\n",
				      g_flash_job.job_id, g_flash_job.target,
				      g_flash_job.erase_off, g_flash_job.erase_len,
				      g_flash_job.elapsed_ms);
		} else if (g_flash_job.kern_len || g_flash_job.root_len) {
			http_json_okf(s, "{\"ok\":true,\"active\":false,\"state\":\"done\","
				      "\"job_id\":%u,\"mode\":\"%s\",\"desc\":\"%s\","
				      "\"reset_data\":%s,\"kernel_written\":%u,\"rootfs_written\":%u,"
				      "\"total_ms\":%lu,\"ms\":%lu,\"sha256\":\"%s\",\"pct\":100}\n",
				      g_flash_job.job_id, g_flash_job.mode, g_flash_job.desc,
				      jb(g_flash_job.reset_data),
				      g_flash_job.kern_len, g_flash_job.root_len,
				      g_flash_job.elapsed_ms, g_flash_job.elapsed_ms,
				      g_flash_job.sha256);
		} else {
			http_json_okf(s, "{\"ok\":true,\"active\":false,\"state\":\"done\","
				      "\"job_id\":%u,\"target\":\"%s\",\"written\":%u,"
				      "\"ms\":%lu,\"sha256\":\"%s\",\"pct\":100}\n",
				      g_flash_job.job_id, g_flash_job.target,
				      g_flash_job.written, g_flash_job.elapsed_ms,
				      g_flash_job.sha256);
		}
		return;
	}

	/* 2. GET /status */
	if (route_is(is_get, path, "/status")) {
		struct zwbm_record bm;
		struct zx_lan1_diag l1;
		char l1_desc[80];
		u32 k_off = 0, fit_sz = 0, abort_ms = 1200;
		const char *k_kind = "EMPTY";
		const char *ab_ms_s = env_get("net_abort_ms");
		const char *tok = env_get("failsafe_console_token");
		bool k_valid = false, k_in_ubi = false;
		bool abort_en = bg_abort_enabled();

		if (ab_ms_s && *ab_ms_s)
			abort_ms = min_t(u32, skip_ws_dectoul(ab_ms_s), 10000U);

		memset(&bm, 0, sizeof(bm));
		if (!g_flash_job.active)
			zwbm_read(&bm);
		zx279201_lan1_get_diag(&l1);
		if (!l1.enabled) {
			snprintf(l1_desc, sizeof(l1_desc), "disabled (lan2..4 direct 1G active)");
#if !BOARD_HAS_ZX279201 || BOARD_IS_GENERIC_PROBE
		} else if (l1.direct_soc && l1.link_up) {
			snprintf(l1_desc, sizeof(l1_desc), "Direct-SoC UP %uM/%s (%s, phy=0x%08x)",
				 l1.speed, l1.duplex ? "Full" : "Half",
				 l1.is_2500basex ? "2500base-x" : "sgmii", l1.phy_id);
		} else if (l1.direct_soc) {
			snprintf(l1_desc, sizeof(l1_desc), "Direct-SoC standby, RJ45 down (phy=0x%08x)", l1.phy_id);
#endif
		} else if (l1.link_up) {
			snprintf(l1_desc, sizeof(l1_desc), "ZX279201(0x%04x) UP %uM/%s (%s, phy=0x%08x)",
				 l1.zx201_id, l1.speed, l1.duplex ? "Full" : "Half",
				 l1.is_2500basex ? "2500base-x" : "sgmii", l1.phy_id);
		} else if (l1.trunk_up) {
			snprintf(l1_desc, sizeof(l1_desc), "ZX279201(0x%04x) 10G-trunk UP, RJ45 down (phy=0x%08x)",
				 l1.zx201_id, l1.phy_id);
		} else {
			snprintf(l1_desc, sizeof(l1_desc), "standby (lan2..4 direct 1G active)");
		}
		if (!g_flash_job.active && !zwrt_load_flash_kernel_info(&k_off, &fit_sz, &k_kind, &k_in_ubi))
			k_valid = true;
		(void)k_in_ubi;

		snprintf(out, sizeof(out),
			 "{\"board\":\"" BOARD_BANNER_NAME " (" BOARD_MODEL ")\",\"version\":\"" PLAIN_VERSION "\",\"build_time\":\"" U_BOOT_DATE " " U_BOOT_TIME " " U_BOOT_TZ "\","
			 "\"probe_ro\":%s,\"flash_busy\":%s,\"layout\":\"%s\",\"recovery_reason\":\"%s\","
			 "\"ip\":\"%u.%u.%u.%u\",\"http_reqs\":%u,\"arp\":%u,\"icmp\":%u,\"dhcp\":%u,"
			 "\"dns\":%u,\"net_abort\":%u,\"telnet_conns\":%u,"
			 "\"net_services\":{\"dhcpd\":%s,\"dnsd\":%s,\"dns_domain\":\"%s\",\"telnetd\":%s,"
			 "\"net_abort\":%s,\"net_abort_ms\":%u,\"console_token_set\":%s},"
			 "\"keys\":{\"reset\":\"%s\"},\"psci_ready\":%s,\"psci_mode\":\"%s\","
			 "\"lan1_phy\":\"%s\","
			 "\"lan1_2g5\":{\"enabled\":%s,\"probed\":%s,\"trunk_up\":%s,\"link_up\":%s,"
			 "\"speed\":%u,\"mode\":\"%s\",\"zx201_id\":\"0x%04x\",\"phy_id\":\"0x%08x\",\"b21\":\"0x%x\"},"
			 "\"upload_max_mib\":192,"
			 "\"bootmeta\":{\"seq\":%u,\"active_slot\":\"A\",\"try_count\":%u,\"max_tries\":8,"
			 "\"force_httpd\":%u,\"last_err\":\"%s\","
			 "\"slot_a\":{\"valid\":%s,\"kind\":\"%s\",\"desc\":\"kernel @ 0x%08x\",\"size\":%u}},"
			 "\"flash\":{\"model\":\"%s\",\"id\":\"%02x:%02x:%02x\",\"size_mib\":%u,"
			 "\"total_bytes\":%u,\"blk_size\":%u,\"page_size\":%u,"
			 "\"planes\":%u,\"oob\":%u,\"timing\":\"0x%08x\","
			 "\"env_off\":\"0x%06x\",\"env_size\":%u,\"slot_a\":\"0x%06x\",\"single_slot\":%s,"
			 "\"sr1010\":%s,\"ro_hole\":{\"start\":\"0x%08x\",\"end\":\"0x%08x\"},"
			 "\"guard\":\"FENCED [" BOARD_FENCE_START_STR "..0x%08x) | 0.." BOARD_FENCE_MIB_STR "MiB LOCKED\"},"
			 "\"last_upload\":{\"name\":\"%s\",\"size\":%u,\"addr\":\"0x%08lx\","
			 "\"sha256\":\"%s\",\"kind\":\"%s\",\"bundle_valid\":%s,\"desc\":\"%s\"},\"leases\":[",
			 jb(IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)),
			 jb(g_flash_job.active),
			 zwpt_active_layout_name(), zwbm_get_reason(),
			 ipb[0], ipb[1], ipb[2], ipb[3],
			 g_stat_http, g_stat_arp, g_stat_icmp, g_stat_dhcp,
			 g_stat_dns, g_stat_net_abort, g_stat_telnet,
			 jb(g_dhcpd_enabled), jb(g_dnsd_enabled), g_dns_domain,
			 jb(g_telnetd_enabled),
			 jb(abort_en), abort_ms,
			 jb((tok && *tok)),
			 zwrt_keys_status_str(),
			 jb(zwrt_psci_is_ready()), zwrt_psci_mode_name(),
			 l1_desc,
			 jb(l1.enabled), jb(l1.probed),
			 jb(l1.trunk_up), jb(l1.link_up),
			 l1.speed, l1.is_2500basex ? "2500base-x" : "sgmii",
			 l1.zx201_id, l1.phy_id, l1.zx201_link_stat,
			 bm.seq, bm.try_count, bm.force_httpd, bm.last_err,
			 jb(k_valid), k_valid ? k_kind : "EMPTY", k_off, fit_sz,
			 fi->model ?: "SPI-NAND", fi->id[0], fi->id[1], fi->id[2],
			 fi->size_mib, zx_spifc_flash_total(), SPINAND_BLK_SIZE, SPINAND_PAGE_SIZE,
			 fi->planes, fi->oob_size, fi->spifc_timing,
			 UBOOT_STOCK_ENV_OFF, UBOOT_STOCK_ENV_SIZE, UBOOT_SLOT_A_OFF,
			 jb(UBOOT_SLOT_A_OFF == UBOOT_SLOT_B_OFF),
			 jb(BOARD_SR1010_AES_FIT != 0),
			 (u32)BOARD_RO_HOLE_START, (u32)BOARD_RO_HOLE_END,
			 zx_spifc_fence_end(),
			 g_up.name, g_up.size, ZWRT_UPLOAD_BUF_ADDR,
			 g_up.sha256_hex, g_up.format, jb(g_up.valid), g_up.desc);
		{
			size_t pos = strlen(out);
			int li, lcnt = 0;
			for (li = 0; li < 8 && pos + 80 < sizeof(out); li++) {
				if (!g_leases[li].used)
					continue;
				pos += snprintf(out + pos, sizeof(out) - pos,
						"%s{\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"ip\":\"%u.%u.%u.%u\"}",
						lcnt++ ? "," : "",
						g_leases[li].mac[0], g_leases[li].mac[1], g_leases[li].mac[2],
						g_leases[li].mac[3], g_leases[li].mac[4], g_leases[li].mac[5],
						ipb[0], ipb[1], ipb[2], g_leases[li].host_octet);
			}
			snprintf(out + pos, sizeof(out) - pos, "]}\n");
		}
		http_queue_json(s, "200 OK", out);
		return;
	}

	/* Centralized mutex: while async NAND flash job runs, block all other routes except pure-RAM /logs/poll */
	if (g_flash_job.active && !route_is(is_get, path, "/logs/poll")) {
		http_queue_json(s, "409 Conflict",
				"{\"ok\":false,\"error\":\"flash_busy\",\"busy\":true}\n");
		return;
	}

	/* 3. POST /net-cfg (live toggle DNS/Telnet/NetAbort/LAN1-2.5G/ConsoleToken) */
	if (route_is(is_post, path, "/net-cfg")) {
		char val[80];
		int i;

		if (req_param("dhcpd", val, sizeof(val))) {
			g_dhcpd_enabled = req_flag1("dhcpd");
			env_set("dhcpd_enable", g_dhcpd_enabled ? "1" : "0");
		}
		if (req_param("dnsd", val, sizeof(val)))
			g_dnsd_enabled = req_flag1("dnsd");
		if (req_param("dns_domain", val, sizeof(val)) && val[0]) {
			size_t dl = strlen(val), k;
			bool ok = (dl >= 3 && dl < sizeof(g_dns_domain) && val[0] != '.' && val[dl - 1] != '.');
			for (k = 0; k < dl && ok; k++) {
				unsigned char c = (unsigned char)val[k];
				if (!(isalnum(c) || c == '-' || c == '.'))
					ok = false;
			}
			if (ok) {
				strlcpy(g_dns_domain, val, sizeof(g_dns_domain));
				env_set("dnsd_domain", g_dns_domain);
			}
		}
		(void)i;
		if (req_param("telnetd", val, sizeof(val))) {
			g_telnetd_enabled = req_flag1("telnetd");
			if (!g_telnetd_enabled)
				close_slots_by_port(ZX_TELNET_PORT);
		}
		if (req_param("net_abort", val, sizeof(val)))
			env_set("disable_net_abort", req_flag1("net_abort") ? NULL : "1");
		if (req_param("net_abort_ms", val, sizeof(val)) && val[0]) {
			u32 ms = min_t(u32, skip_ws_dectoul(val), 10000U);
			char nb[16];
			snprintf(nb, sizeof(nb), "%u", ms);
			env_set("net_abort_ms", nb);
		}
		if (req_param("lan1", val, sizeof(val))) {
			zx279201_lan1_set_enabled(req_flag1("lan1"));
			zx_eth_poll_link_changes();
		}
		if (req_param("console_token", val, sizeof(val))) {
			env_set("failsafe_console_token", val[0] ? val : NULL);
		}
		oplog_add("NET", "dhcp=%d dns=%d(%s) telnet=%d", g_dhcpd_enabled, g_dnsd_enabled, g_dns_domain, g_telnetd_enabled);
		http_json_okf(s, "{\"ok\":true,\"dhcpd\":%s,\"dnsd\":%s,\"dns_domain\":\"%s\",\"telnetd\":%s}\n",
			      jb(g_dhcpd_enabled), jb(g_dnsd_enabled), g_dns_domain,
			      jb(g_telnetd_enabled));
		return;
	}

	/* 4. POST /psci-probe */
	if (route_is(is_post, path, "/psci-probe")) {
		int pos;
		(void)exec_cli_captured("zwrtboot psci-probe", cli_raw, sizeof(cli_raw), NULL);
		pos = snprintf(out, sizeof(out),
			       "{\"ok\":true,\"psci_ready\":%s,\"psci_mode\":\"%s\",\"report\":\"",
			       jb(zwrt_psci_is_ready()), zwrt_psci_mode_name());
		http_send_escaped_tail(s, out, pos, sizeof(out), cli_raw);
		return;
	}

	/* 5. GET /logs/poll & POST /logs/clear */
	if (route_is(is_get, path, "/logs/poll")) {
		char since_s[16] = "";
		u32 since = 0, start_seq, seq;
		int pos, first = 1;

		if (req_param("since", since_s, sizeof(since_s)))
			since = skip_ws_dectoul(since_s);
		pos = snprintf(out, sizeof(out), "{\"ok\":true,\"next_seq\":%u,\"logs\":[", g_oplog_seq);
		start_seq = (g_oplog_seq > OPLOG_CAP) ? (g_oplog_seq - OPLOG_CAP + 1U) : 1U;
		if (since >= start_seq)
			start_seq = since + 1U;
		for (seq = start_seq; seq <= g_oplog_seq && pos + 200 < (int)sizeof(out); seq++) {
			const struct oplog_entry *e = &g_oplog[(seq - 1U) % OPLOG_CAP];
			if (e->seq != seq)
				continue;
			pos += snprintf(out + pos, sizeof(out) - pos,
					"%s{\"seq\":%u,\"ms\":%lu,\"cat\":\"%s\",\"msg\":\"",
					first ? "" : ",", e->seq, e->ms, e->cat);
			pos = json_append_escaped(out, pos, sizeof(out) - 16, e->msg);
			pos += snprintf(out + pos, sizeof(out) - pos, "\"}");
			first = 0;
		}
		http_send_array_tail(s, out, pos, sizeof(out));
		return;
	}
	if (route_is(is_post, path, "/logs/clear")) {
		memset(g_oplog, 0, sizeof(g_oplog));
		g_oplog_seq = 0;
		http_json_ok(s);
		return;
	}

	/* 6. Interactive Environment Manager (/env/...) */
	if (route_is(is_get, path, "/env/list")) {
		char *ebuf = NULL;
		ssize_t elen = hexport_r(&env_htab, '\n', 0, &ebuf, 0, 0, NULL);
		int pos;
		u32 cnt = 0;

		if (elen > 0 && ebuf) {
			const char *p;
			for (p = ebuf; *p; p++)
				if (*p == '\n')
					cnt++;
		}
		pos = snprintf(out, sizeof(out), "{\"ok\":true,\"count\":%u,\"text\":\"", cnt);
		http_send_escaped_tail(s, out, pos, sizeof(out), (elen > 0) ? ebuf : NULL);
		if (ebuf)
			free(ebuf);
		return;
	}
	if (route_is(is_post, path, "/env/set")) {
		static char bulk[TCP_POST_BODY_MAX + 1];
		char name[64] = "", val[512] = "", clr_s[8] = "";

		if (req_param("bulk", bulk, sizeof(bulk))) {
			bool clr = req_param("clear", clr_s, sizeof(clr_s)) && clr_s[0] == '1';
			char saved_ip[24] = "";
			strlcpy(saved_ip, env_get("ipaddr") ?: "192.168.1.1", sizeof(saved_ip));
			if (!himport_r(&env_htab, bulk, strlen(bulk), '\n',
				       clr ? H_INTERACTIVE : (H_NOCLEAR | H_INTERACTIVE), 1, 0, NULL)) {
				http_json_err(s, 400, "himport_r failed");
				return;
			}
			zwrt_sync_net_ip_vars(env_get("ipaddr") ?: saved_ip, env_get("serverip"));
			if (env_get("dnsd_domain") && *env_get("dnsd_domain"))
				strlcpy(g_dns_domain, env_get("dnsd_domain"), sizeof(g_dns_domain));
			oplog_add("ENV", "bulk import (%u B, clear=%d)", (u32)strlen(bulk), clr);
			http_queue_json(s, "200 OK", "{\"ok\":true,\"mode\":\"bulk\"}\n");
			return;
		}
		if (!req_nonempty_or_400(s, "name", name, sizeof(name), "missing name"))
			return;
		for (size_t k = 0; name[k]; k++) {
			unsigned char c = (unsigned char)name[k];
			if (c <= 0x20U || c >= 0x7fU || c == '=') {
				http_json_err(s, 400, "invalid var name");
				return;
			}
		}
		req_param("value", val, sizeof(val));
		if (env_set(name, val)) {
			http_json_err(s, 500, "env_set failed");
			return;
		}
		if (!strcmp(name, "ipaddr") || !strcmp(name, "serverip") || !strcmp(name, "netmask"))
			zwrt_sync_net_ip_vars(env_get("ipaddr"), env_get("serverip"));
		if (!strcmp(name, "dnsd_domain") && val[0])
			strlcpy(g_dns_domain, val, sizeof(g_dns_domain));
		oplog_add("ENV", "set %s", name);
		http_json_ok(s);
		return;
	}
	if (route_is(is_post, path, "/env/unset")) {
		char name[64] = "";
		if (!req_nonempty_or_400(s, "name", name, sizeof(name), "missing name"))
			return;
		env_set(name, NULL);
		oplog_add("ENV", "unset %s", name);
		http_json_ok(s);
		return;
	}
	if (route_is(is_post, path, "/env/reset")) {
		char ip_s[20], srv_s[20];
		env_set_default(NULL, 0);
		snprintf(ip_s, sizeof(ip_s), "%u.%u.%u.%u", ipb[0], ipb[1], ipb[2], ipb[3]);
		snprintf(srv_s, sizeof(srv_s), "%u.%u.%u.100", ipb[0], ipb[1], ipb[2]);
		zwrt_sync_net_ip_vars(ip_s, srv_s);
		env_set("dnsd_domain", g_dns_domain);
		oplog_add("ENV", "reset default RAM env");
		http_json_ok(s);
		return;
	}

	/* 7. Stock Stage-2 Flash Env Inspector & 128 KiB CRC32 Signer (/env/stock, /env/export-stock, /env/download-staged) */
	if (route_is(is_get, path, "/env/stock")) {
		u8 *scratch = (u8 *)ZWRT_DUMP_SCRATCH_ADDR;
		static char stxt[12288];
		u32 env_sz = UBOOT_STOCK_ENV_SIZE;
		u32 stored_crc, calc_crc, pos_t = 0, cnt = 0, off = 4;
		bool crc_ok, chain_ok;
		int pos;

		if (zx_nand_read_skip_bad(UBOOT_STOCK_ENV_OFF, env_sz, scratch, env_sz)) {
			http_json_err(s, 500, "stock env read err");
			return;
		}
		stored_crc = le32_to_cpup((const __le32 *)scratch);
		calc_crc   = crc32(0, scratch + 4, env_sz - 4U);
		crc_ok     = (stored_crc == calc_crc);

		stxt[0] = '\0';
		while (off < env_sz && scratch[off] != 0x00U && scratch[off] != 0xffU) {
			u32 slen = 0;
			while (off + slen < env_sz && scratch[off + slen] != 0x00U)
				slen++;
			if (!slen || off + slen >= env_sz)
				break;
			if (memchr(scratch + off, '=', slen) && pos_t + slen + 2 < sizeof(stxt)) {
				memcpy(stxt + pos_t, scratch + off, slen);
				pos_t += slen;
				stxt[pos_t++] = '\n';
				stxt[pos_t] = '\0';
				cnt++;
			}
			off += slen + 1U;
		}
		chain_ok = check_ub_chain_in_text(stxt);
		pos = snprintf(out, sizeof(out),
			       "{\"ok\":true,\"crc_ok\":%s,\"stored_crc\":\"0x%08x\",\"calc_crc\":\"0x%08x\","
			       "\"chain_ok\":%s,\"count\":%u,\"text\":\"",
			       jb(crc_ok), stored_crc, calc_crc,
			       jb(chain_ok), cnt);
		http_send_escaped_tail(s, out, pos, sizeof(out), stxt);
		return;
	}
	if (route_is(is_post, path, "/env/export-stock")) {
		static char in_txt[TCP_POST_BODY_MAX + 1];
		static char norm_txt[8192];
		char cbuf[UB_CHAIN_BUF_SZ];
		char heal_s[8] = "";
		bool heal = true, healed_all = false;
		u8 *scratch = (u8 *)ZWRT_DUMP_SCRATCH_ADDR;
		u32 env_sz = UBOOT_STOCK_ENV_SIZE;
		u32 bpos = 4, npos = 0, cnt = 0;
		const char *p;
		__le32 crc_le;
		int pos;

		req_param("text", in_txt, sizeof(in_txt));
		if (req_param("heal_chain", heal_s, sizeof(heal_s))) heal = req_flag1("heal_chain");
		if (heal)
			build_ub_chain_nul(cbuf);

		memset(scratch, 0, env_sz);
		norm_txt[0] = '\0';
		p = in_txt;
		while (*p) {
			const char *eol = strchr(p, '\n');
			size_t llen = eol ? (size_t)(eol - p) : strlen(p);
			const char *eq;

			if (llen > 0 && p[llen - 1] == '\r')
				llen--;
			eq = memchr(p, '=', llen);
			if (llen > 1 && p[0] != '#' && eq && eq > p) {
				size_t klen = (size_t)(eq - p);
				bool skip_for_heal = false;
				if (heal) {
					const char *kv;
					for (kv = cbuf; *kv; kv += strlen(kv) + 1U) {
						const char *keq = strchr(kv, '=');
						if (keq && (size_t)(keq - kv) == klen && !strncmp(p, kv, klen)) {
							skip_for_heal = true;
							break;
						}
					}
				}
				if (!skip_for_heal) {
					if (bpos + llen + 2U >= env_sz) {
						http_json_err(s, 400, "env exceeds partition");
						return;
					}
					memcpy(scratch + bpos, p, llen);
					bpos += (u32)llen;
					scratch[bpos++] = '\0';
					if (npos + llen + 2U < sizeof(norm_txt)) {
						memcpy(norm_txt + npos, p, llen);
						npos += (u32)llen;
						norm_txt[npos++] = '\n';
						norm_txt[npos] = '\0';
					}
					cnt++;
				}
			}
			if (!eol)
				break;
			p = eol + 1;
		}
		if (heal) {
			const char *kv;
			healed_all = true;
			for (kv = cbuf; *kv; kv += strlen(kv) + 1U) {
				size_t el = strlen(kv);
				if (bpos + (u32)el + 2U >= env_sz) {
					healed_all = false;
					break;
				}
				memcpy(scratch + bpos, kv, el + 1U);
				bpos += (u32)el + 1U;
				if (npos + el + 2U < sizeof(norm_txt)) {
					memcpy(norm_txt + npos, kv, el);
					npos += (u32)el;
					norm_txt[npos++] = '\n';
					norm_txt[npos] = '\0';
				}
				cnt++;
			}
		}
		scratch[bpos] = '\0';
		g_staged_env_crc = crc32(0, scratch + 4, env_sz - 4U);
		crc_le = cpu_to_le32(g_staged_env_crc);
		memcpy(scratch, &crc_le, 4);
		zwrt_sha256_to_hex(scratch, env_sz, g_staged_env_sha);
		g_staged_env_valid = true;
		oplog_add("ENV", "built %uKiB stock env.bin (crc=0x%08x, vars=%u)",
			  env_sz / 1024U, g_staged_env_crc, cnt);

		pos = snprintf(out, sizeof(out),
			       "{\"ok\":true,\"size\":%u,\"crc32\":\"0x%08x\",\"sha256\":\"%s\","
			       "\"vars\":%u,\"chain_ok\":%s,\"text\":\"",
			       env_sz, g_staged_env_crc, g_staged_env_sha,
			       cnt, jb(healed_all || check_ub_chain_in_text(norm_txt)));
		http_send_escaped_tail(s, out, pos, sizeof(out), norm_txt);
		return;
	}
	if (route_is(is_get, path, "/env/download-staged")) {
		if (!g_staged_env_valid) {
			http_json_err(s, 400, "build env.bin first");
			return;
		}
		char env_fn[32];
		snprintf(env_fn, sizeof(env_fn), "stock-env-%uk.bin", UBOOT_STOCK_ENV_SIZE / 1024U);
		http_queue_download(s, env_fn, (const void *)ZWRT_DUMP_SCRATCH_ADDR, UBOOT_STOCK_ENV_SIZE);
		return;
	}

	/* 8. Interactive Web CLI Terminal (/console/exec, /console/clear) */
	if (route_is(is_post, path, "/console/exec")) {
		const char *req_tok = env_get("failsafe_console_token");
		char tok[80] = "", cmd[512] = "";
		bool trunc = false;
		int rc, pos;

		if (req_tok && *req_tok) {
			if (!req_param("token", tok, sizeof(tok)) || strcmp(tok, req_tok) != 0) {
				http_json_err(s, 403, "invalid console token");
				return;
			}
		}
		if (!req_nonempty_or_400(s, "cmd", cmd, sizeof(cmd), "empty command"))
			return;
		rc = exec_cli_captured(cmd, cli_raw, sizeof(cli_raw), &trunc);
		pos = snprintf(out, sizeof(out),
			       "{\"ok\":true,\"ret\":%d,\"truncated\":%s,\"output\":\"",
			       rc, jb(trunc));
		http_send_escaped_tail(s, out, pos, sizeof(out), cli_raw);
		return;
	}
	if (route_is(is_post, path, "/console/clear")) {
#ifdef CONFIG_CONSOLE_RECORD
		console_record_reset();
#endif
		http_json_ok(s);
		return;
	}

	/* 9. GET /flash (Hardware Fence & Per-Board ZWRT FDT Partition Table) */
	if (route_is(is_get, path, "/flash")) {
		struct zwpt_table pt;
		bool is_cust = false, has_dts_bbt_part = false;
		int pos, i, emitted = 0;

		zwpt_get_table(&pt, &is_cust);
		pos = snprintf(out, sizeof(out),
			"{\"ok\":true,\"mode\":\"fenced-" BOARD_SLUG "\",\"part_source\":\"%s\",\"part_seq\":%u,"
			"\"guard\":\"LOCKED [0x00000000.." BOARD_FENCE_START_STR ") | FENCED [" BOARD_FENCE_START_STR "..0x%08x)\","
			"\"model\":\"%s\",\"id\":\"%02x:%02x:%02x\",\"size_mib\":%u,"
			"\"block_kib\":%u,\"page_b\":%u,\"timing\":\"0x%08x\",\"parts\":[",
			is_cust ? "custom-ZWPT" : BOARD_LAYOUT_NAME, pt.seq, zx_spifc_fence_end(),
			fi->model ?: "SPI-NAND", fi->id[0], fi->id[1], fi->id[2],
			fi->size_mib, SPINAND_BLK_SIZE / 1024U, SPINAND_PAGE_SIZE, fi->spifc_timing);
		for (i = 0; i < (int)BOARD_RO_PART_COUNT; i++) {
			if (g_board_ro_parts[i].offset >= 0x0ff00000U)
				has_dts_bbt_part = true;
			pos += snprintf(out + pos, sizeof(out) - pos,
				"%s{\"name\":\"%s\",\"off\":\"0x%08x\",\"size\":%u,\"policy\":\"LOCKED\"}",
				emitted++ ? "," : "", g_board_ro_parts[i].name,
				g_board_ro_parts[i].offset, g_board_ro_parts[i].size);
		}
		for (i = 0; i < (int)pt.count; i++) {
			pos += snprintf(out + pos, sizeof(out) - pos,
				"%s{\"name\":\"%s\",\"off\":\"0x%08x\",\"size\":%u,\"policy\":\"WRITABLE\"}",
				emitted++ ? "," : "", pt.parts[i].name, pt.parts[i].offset, pt.parts[i].size);
		}
#if !ZWRT_USE_MTD1_CFG_POOL || BOARD_MTD1_SIZE != 0x00100000U
		pos += snprintf(out + pos, sizeof(out) - pos,
			",{\"name\":\"uboot-g76m-meta\",\"off\":\"0x%08x\",\"size\":%u,\"policy\":\"FENCED-META\"}",
#if ZWRT_USE_MTD1_CFG_POOL
			ZWRT_CFG_POOL_OFF, ZWRT_CFG_POOL_SIZE);
#else
			ZWRT_BOOTMETA_OFF, ZWRT_BOOTMETA_SIZE);
#endif
#endif
		if (fi->has_tail_bbt && !has_dts_bbt_part) {
			pos += snprintf(out + pos, sizeof(out) - pos,
				",{\"name\":\"bbt-tail\",\"off\":\"0x0ff00000\",\"size\":1048576,\"policy\":\"LOCKED\"}");
		}
		http_send_array_tail(s, out, pos, sizeof(out));
		return;
	}

	/* 10. Online Flash Hex Inspector & Fenced Byte/Sector Editor (/flash/read, /flash/write, /flash/erase-range) */
	if (route_is(is_get, path, "/flash/read")) {
		static const char hx[] = "0123456789abcdef";
		char off_s[24] = "", len_s[16] = "", oob_s[8] = "";
		u32 off = 0, len = 512, done = 0, oob_len = 0;
		bool want_oob = false;
		u8 rbuf[2048], pbuf[SPINAND_PAGE_SIZE], oob_buf[256];
		u8 max_ecc = 0;
		u32 blk, page, in_page, i;
		const char *pol;
		int pos;

		(void)off_s; off = req_u32_def("off", off);
		(void)len_s; len = req_u32_def("len", len);
		if (req_param("oob", oob_s, sizeof(oob_s)))
			want_oob = (oob_s[0] == '1' || !strcasecmp(oob_s, "true"));
		if (len < 16U) len = 16U;
		if (len > 2048U) len = 2048U;
		if (off >= ZWRT_FLASH_TOTAL || len > (ZWRT_FLASH_TOTAL - off)) {
			http_json_err(s, 400, "off out of range");
			return;
		}

		blk     = off / SPINAND_BLK_SIZE;
		page    = off / SPINAND_PAGE_SIZE;
		in_page = off % SPINAND_PAGE_SIZE;
		while (done < len) {
			u32 c_off = off + done;
			u32 c_pg  = c_off / SPINAND_PAGE_SIZE;
			u32 c_in  = c_off % SPINAND_PAGE_SIZE;
			u32 chunk = min_t(u32, len - done, SPINAND_PAGE_SIZE - c_in);
			u8 ecc = 0;

			if (zx_spifc_read_page_raw(c_pg, pbuf, 0, SPINAND_PAGE_SIZE, &ecc)) {
				http_json_err(s, 500, "spifc read failed");
				return;
			}
			if (ecc > max_ecc)
				max_ecc = ecc;
			memcpy(rbuf + done, pbuf + c_in, chunk);
			done += chunk;
		}
		if (want_oob) {
			oob_len = min_t(u32, fi->oob_size ?: 64U, 256U);
			if (zx_spifc_read_page_raw(page, oob_buf, SPINAND_PAGE_SIZE, oob_len, NULL))
				oob_len = 0;
		}

		pol = zx_spifc_range_is_writable(off, len) ? "FENCED-WRITABLE" : "LOCKED (Read-Only)";
		pos = snprintf(out, sizeof(out),
			"{\"ok\":true,\"off\":\"0x%08x\",\"len\":%u,\"blk\":%u,\"page\":%u,\"in_page\":%u,"
			"\"bad_block\":%s,\"ecc_level\":%u,\"writable\":%s,\"policy\":\"%s\",\"hex\":\"",
			off, len, blk, page, in_page,
			jb(zx_spifc_block_is_bad(blk)), max_ecc,
			jb(zx_spifc_range_is_writable(off, len)), pol);
		(void)hx; (void)i;
		pos = append_hex_bytes(out, pos, (int)sizeof(out), rbuf, len);
		pos += snprintf(out + pos, sizeof(out) - pos, "\",\"oob_hex\":\"");
		pos = append_hex_bytes(out, pos, (int)sizeof(out), oob_buf, oob_len);
		snprintf(out + pos, sizeof(out) - pos, "\"}\n");
		http_queue_json(s, "200 OK", out);
		return;
	}
	if (route_is(is_post, path, "/flash/write")) {
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
		oplog_add("FENCE", "PROBE-RO blocked /flash/write");
		http_json_err(s, 403, "PROBE_RO_LOCKED: Flash write disabled in PROBE-RO");
		return;
#else
		static char hex_in[TCP_POST_BODY_MAX + 1];
		static u8 patch_bytes[2048];
		char cf[16] = "", off_s[24] = "", src_s[16] = "", len_s[24] = "";
		u32 off = 0, plen = 0, touched = 0;
		const u8 *pdata = patch_bytes;
		ulong t0 = get_timer(0);
		int ret;

		(void)cf;
		if (!req_confirm_word(s, "PATCH"))
			return;
		if (!req_param("off", off_s, sizeof(off_s))) {
			http_json_err(s, 400, "missing off");
			return;
		}
		off = parse_u32_auto(off_s);

		if (req_param("src", src_s, sizeof(src_s)) && !strcmp(src_s, "upload")) {
			if (!g_up.size || !req_param("len", len_s, sizeof(len_s))) {
				http_json_err(s, 400, "need upload+len");
				return;
			}
			plen = parse_u32_auto(len_s);
			if (!plen || plen > g_up.size || plen > 0x40000U) {
				http_json_err(s, 400, "len>256K");
				return;
			}
			pdata = (const u8 *)ZWRT_UPLOAD_BUF_ADDR;
		} else {
			if (!req_param("hex", hex_in, sizeof(hex_in)) ||
			    !parse_hex_bytes(hex_in, patch_bytes, sizeof(patch_bytes), &plen)) {
				http_json_err(s, 400, "bad hex");
				return;
			}
		}

		ret = zx_nand_patch_bytes(off, pdata, plen, &touched);
		if (ret == -EROFS) {
			oplog_add("FENCE", "BLOCKED /flash/write @ 0x%08x (%u B)", off, plen);
			http_json_err(s, 403, "FENCE_BLOCKED: [0.." BOARD_FENCE_START_STR ") RO zone locked");
			return;
		}
		if (ret) {
			http_json_fail(s, 500, ret, "rmw_patch_failed");
			return;
		}
		oplog_add("FLASH", "RMW patched 0x%08x (%u B, %u blks)", off, plen, touched);
		http_json_okf(s, "{\"ok\":true,\"off\":\"0x%08x\",\"bytes\":%u,\"blocks_rewritten\":%u,\"ms\":%lu}\n",
			      off, plen, touched, get_timer(t0));
		return;
#endif
	}
	if (route_is(is_post, path, "/flash/erase-range")) {
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
		oplog_add("FENCE", "PROBE-RO blocked /flash/erase-range");
		http_json_err(s, 403, "PROBE_RO_LOCKED: Flash erase disabled in PROBE-RO");
		return;
#else
		char cf[16] = "", off_s[24] = "", len_s[24] = "";
		u32 off, len, erased = 0, bad = 0;
		ulong t0 = get_timer(0);
		int ret;

		(void)cf;
		if (!req_confirm_word(s, "ERASE"))
			return;
		if (!req_param("off", off_s, sizeof(off_s)) ||
		    !req_param("len", len_s, sizeof(len_s))) {
			http_json_err(s, 400, "missing off/len");
			return;
		}
		off = parse_u32_auto(off_s);
		len = parse_u32_auto(len_s);
		ret = zx_nand_erase_range_fenced(off, len, &erased, &bad);
		if (ret == -EROFS) {
			oplog_add("FENCE", "BLOCKED /flash/erase-range @ 0x%08x", off);
			http_json_err(s, 403, "FENCE_BLOCKED");
			return;
		}
		if (ret) {
			http_json_fail(s, 400, ret, "invalid_or_io_err");
			return;
		}
		oplog_add("FLASH", "erased [0x%08x..+0x%x] (%u blks)", off, len, erased);
		http_json_okf(s, "{\"ok\":true,\"off\":\"0x%08x\",\"len\":%u,\"erased_blocks\":%u,\"skipped_bad\":%u,\"ms\":%lu}\n",
			      off, len, erased, bad, get_timer(t0));
		return;
#endif
	}

	/* 11. Native On-Flash UBI Volume Manager (/ubi/inspect, /ubi/edit, /ubi/write-vol, /ubi/dump) */
	if (route_is(is_get, path, "/ubi/inspect")) {
		char part[32] = "ubi";
		struct zx_ubi_scan_summary us;
		int pos, ret;
		u32 i;

		req_param("part", part, sizeof(part));
		ret = zx_ubi_scan_partition(part, &us);
		if (ret) {
			http_json_fail(s, 400, ret, "ubi_scan_failed");
			return;
		}
		pos = snprintf(out, sizeof(out),
			"{\"ok\":true,\"part\":\"%s\",\"part_off\":\"0x%08x\",\"part_mib\":%u,"
			"\"formatted\":%s,\"has_vtbl\":%s,\"total_pebs\":%u,\"bad_pebs\":%u,"
			"\"ubi_pebs\":%u,\"free_pebs\":%u,\"non_ubi_pebs\":%u,\"reserved_total\":%u,"
			"\"image_seq\":\"0x%08x\",\"min_ec\":%llu,\"avg_ec\":%llu,\"max_ec\":%llu,\"volumes\":[",
			part, us.part_off, us.part_size >> 20,
			jb(us.formatted), jb(us.has_vtbl),
			us.total_pebs, us.bad_pebs, us.ubi_pebs, us.free_pebs,
			us.non_ubi_pebs, us.reserved_total, us.image_seq,
			us.min_ec, us.avg_ec, us.max_ec);
		for (i = 0; i < us.vol_count && pos + 180 < (int)sizeof(out); i++) {
			const struct zx_ubi_vol_entry *v = &us.vols[i];
			pos += snprintf(out + pos, sizeof(out) - pos,
				"%s{\"id\":%u,\"name\":\"", i ? "," : "", v->vol_id);
			pos = json_append_escaped(out, pos, sizeof(out) - 120, v->name);
			pos += snprintf(out + pos, sizeof(out) - pos,
				"\",\"reserved_pebs\":%u,\"mapped_pebs\":%u,\"size_kib\":%u,"
				"\"type\":\"%s\",\"autoresize\":%s,\"upd_marker\":%u}",
				v->reserved_pebs, v->mapped_pebs, v->reserved_pebs * 124U,
				v->vol_type == 2 ? "static" : "dynamic",
				jb(v->autoresize), v->upd_marker);
		}
		http_send_array_tail(s, out, pos, sizeof(out));
		return;
	}
	if (route_is(is_post, path, "/ubi/edit")) {
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
		oplog_add("FENCE", "PROBE-RO blocked /ubi/edit");
		http_json_err(s, 403, "PROBE_RO_LOCKED: UBI edit disabled in PROBE-RO");
		return;
#else
		char part[32] = "ubi", op[16] = "", vid_s[16] = "-1", vname[64] = "";
		char pebs_s[16] = "0", type_s[16] = "1", auto_s[8] = "0", cf[16] = "";
		int vid = -1, ret;
		u32 pebs = 0, affected = 0;
		u8 vtype = 1;
		bool ar = false;
		ulong t0 = get_timer(0);

		req_param("part", part, sizeof(part));
		req_param("op", op, sizeof(op));
		(void)cf;
		if (!req_confirm_word(s, !strcmp(op, "format") ? "FORMAT" : "UBI"))
			return;
		if (req_param("vol_id", vid_s, sizeof(vid_s)) && vid_s[0])
			vid = (vid_s[0] == '-') ? -1 : (int)skip_ws_dectoul(vid_s);
		req_param("name", vname, sizeof(vname));
		(void)pebs_s; pebs = req_u32_def("pebs", pebs);
		if (req_param("type", type_s, sizeof(type_s)))
			vtype = (!strcmp(type_s, "2") || !strcasecmp(type_s, "static")) ? 2 : 1;
		if (req_param("autoresize", auto_s, sizeof(auto_s)))
			ar = (auto_s[0] == '1' || !strcasecmp(auto_s, "true"));

		ret = zx_ubi_edit_volume(part, op, vid, vname, pebs, vtype, ar, &affected);
		if (ret) {
			http_json_statusf(s, "400 Bad Request",
					  "{\"ok\":false,\"op\":\"%s\",\"err\":%d,\"error\":\"ubi_edit_failed\"}\n", op, ret);
			return;
		}
		oplog_add("UBI", "%s on %s (vol=%d '%s', pebs=%u, aff=%u)", op, part, vid, vname, pebs, affected);
		http_json_okf(s, "{\"ok\":true,\"part\":\"%s\",\"op\":\"%s\",\"affected_pebs\":%u,\"ms\":%lu}\n",
			      part, op, affected, get_timer(t0));
		return;
#endif
	}
	if (route_is(is_post, path, "/ubi/write-vol")) {
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
		oplog_add("FENCE", "PROBE-RO blocked /ubi/write-vol");
		http_json_err(s, 403, "PROBE_RO_LOCKED: UBI write disabled in PROBE-RO");
		return;
#else
		char part[32] = "ubi", vid_s[16] = "";
		u32 vid;
		ulong t0 = get_timer(0);
		int ret;

		if (!req_uploaded_sha8(s, false))
			return;
		req_param("part", part, sizeof(part));
		if (!req_nonempty_or_400(s, "vol_id", vid_s, sizeof(vid_s), "missing vol_id"))
			return;
		vid = skip_ws_dectoul(vid_s);
		ret = zx_ubi_write_volume(part, vid, (const u8 *)ZWRT_UPLOAD_BUF_ADDR, g_up.size);
		if (ret) {
			http_json_fail(s, 500, ret, "ubi_write_vol_failed");
			return;
		}
		oplog_add("UBI", "wrote %u B -> %s vol %u", g_up.size, part, vid);
		http_json_okf(s, "{\"ok\":true,\"part\":\"%s\",\"vol_id\":%u,\"bytes\":%u,\"ms\":%lu}\n",
			      part, vid, g_up.size, get_timer(t0));
		return;
#endif
	}
	if (route_is(is_get, path, "/ubi/dump")) {
		char part[32] = "ubi", vid_s[16] = "", vname[32] = "vol", disp[128];
		u8 *scratch = (u8 *)ZWRT_DUMP_SCRATCH_ADDR;
		u32 vid, dlen = 0;
		int ret;

		req_param("part", part, sizeof(part));
		if (!req_nonempty_or_400(s, "vol_id", vid_s, sizeof(vid_s), "missing vol_id"))
			return;
		vid = skip_ws_dectoul(vid_s);
		ret = zx_ubi_read_volume(part, vid, scratch, DUMP_MAX_BYTES, &dlen, vname, sizeof(vname));
		if (ret) {
			http_json_fail(s, 400, ret, "ubi_dump_failed_or_gt_32m");
			return;
		}
		for (size_t k = 0; vname[k]; k++)
			if (!isalnum((unsigned char)vname[k]) && vname[k] != '_' && vname[k] != '-')
				vname[k] = '_';
		snprintf(disp, sizeof(disp), "ubi-vol%u-%s.bin", vid, vname);
		http_queue_download(s, disp, scratch, dlen);
		return;
	}

	/* 12. GET /nand-health */
	if (route_is(is_get, path, "/nand-health")) {
		ulong t0 = get_timer(0);
		u32 b, bad = 0, used = 0, erased = 0, ecc0 = 0, ecc1 = 0, ecc2 = 0, ecc3 = 0, first = 1;
		int pos;
		u8 probe[16], ecc = 0;

		for (b = 0; b < SPINAND_TOTAL_BLKS; b++) {
			if ((b & 63) == 0)
				zx_wdt_pet_all();
			if (zx_spifc_block_is_bad(b)) {
				bad++;
				continue;
			}
			if (zx_spifc_read_page_raw(b * SPINAND_PAGES_PER_BLK, probe, 0, sizeof(probe), &ecc)) {
				ecc2++;
				continue;
			}
			if (ecc == 0) ecc0++;
			else if (ecc == 1) ecc1++;
			else if (ecc == 3) ecc3++;
			else ecc2++;

			if (probe[0] == 0xff && probe[1] == 0xff && probe[2] == 0xff && probe[3] == 0xff)
				erased++;
			else
				used++;
		}
		u32 score = (bad > 40 || ecc2 > 0) ? 40 : (100 - bad * 2 - (ecc3 ? 5 : 0));
		pos = snprintf(out, sizeof(out),
			"{\"ok\":true,\"model\":\"%s\",\"id\":\"%02x:%02x:%02x\","
			"\"verdict\":\"%s\",\"health_score\":%u,\"ms\":%lu,"
			"\"total_blocks\":%u,\"good_blocks\":%u,\"bad_blocks\":%u,"
			"\"used_blocks\":%u,\"erased_blocks\":%u,"
			"\"ecc_clean\":%u,\"ecc_corrected\":%u,\"ecc_high_wear\":%u,\"ecc_uncorrectable\":%u,"
			"\"bad_list\":[",
			fi->model ?: "SPI-NAND", fi->id[0], fi->id[1], fi->id[2],
			(bad <= 20 && ecc2 == 0) ? "HEALTHY" : "DEGRADED",
			score, get_timer(t0), SPINAND_TOTAL_BLKS, SPINAND_TOTAL_BLKS - bad, bad,
			used, erased, ecc0, ecc1, ecc3, ecc2);
		for (b = 0; b < SPINAND_TOTAL_BLKS && pos + 64 < (int)sizeof(out); b++) {
			if (zx_spifc_block_is_bad(b)) {
				pos += snprintf(out + pos, sizeof(out) - pos,
					"%s{\"blk\":%u,\"off\":\"0x%08x\"}",
					first ? "" : ",", b, b * SPINAND_BLK_SIZE);
				first = 0;
			}
		}
		http_send_array_tail(s, out, pos, sizeof(out));
		return;
	}

	/* 13. GET /verify?target=<part> */
	if (route_is(is_get, path, "/verify")) {
		char tgt[32] = "";
		u32 off = 0, sz = 0, p, pages, bad = 0, ecc_c = 0, ecc_u = 0;
		bool all_ff = true;
		ulong t0 = get_timer(0);
		sha256_context ctx;
		u8 page_buf[SPINAND_PAGE_SIZE], digest[32];
		char hex[65];
		int i;

		req_param("target", tgt, sizeof(tgt));
		if (!resolve_part_or_err(s, tgt, &off, &sz, false))
			return;
		sha256_starts(&ctx);
		pages = sz / SPINAND_PAGE_SIZE;
		for (p = 0; p < pages; p++) {
			u32 abs_page = (off / SPINAND_PAGE_SIZE) + p;
			u8 ecc = 0;
			int k;

			if ((p & 63) == 0) {
				zx_wdt_pet_all();
				if (zx_spifc_block_is_bad(abs_page / SPINAND_PAGES_PER_BLK)) {
					bad++;
					p += SPINAND_PAGES_PER_BLK - 1;
					continue;
				}
			}
			if (!zx_spifc_read_page_raw(abs_page, page_buf, 0, SPINAND_PAGE_SIZE, &ecc)) {
				if (ecc == 1 || ecc == 3) ecc_c++;
				else if (ecc == 2) ecc_u++;
				sha256_update(&ctx, page_buf, SPINAND_PAGE_SIZE);
				if (all_ff) {
					for (k = 0; k < (int)SPINAND_PAGE_SIZE; k++) {
						if (page_buf[k] != 0xff) {
							all_ff = false;
							break;
						}
					}
				}
			}
		}
		(void)i;
		sha256_finish(&ctx, digest);
		zwrt_digest32_to_hex(digest, hex);
		http_json_okf(s, "{\"ok\":true,\"target\":\"%s\",\"off\":\"0x%08x\",\"len\":%u,\"ms\":%lu,"
			      "\"all_ff\":%s,\"bad\":%u,\"ecc_c\":%u,\"ecc_u\":%u,\"sha256\":\"%s\"}\n",
			      tgt, off, sz, get_timer(t0), jb(all_ff), bad, ecc_c, ecc_u, hex);
		return;
	}

	/* 14. POST /verify-boot */
	if (route_is(is_post, path, "/verify-boot")) {
		u8 *scratch = (u8 *)ZWRT_DUMP_SCRATCH_ADDR;
		char sha_boot[65], sha_slot[65];
		ulong t0 = get_timer(0), ms1;
		u32 boot_len = UBOOT_STOCK_ENV_OFF;
		u32 sa = UBOOT_SLOT_A_OFF;
		u32 slot_len = (boot_len > sa) ? (boot_len - sa) : UBOOT_SLOT_SIZE;

		if (zx_nand_read_skip_bad(0, boot_len, scratch, boot_len)) {
			http_json_err(s, 500, "boot read err");
			return;
		}
		zwrt_sha256_to_hex(scratch, boot_len, sha_boot);
		ms1 = get_timer(t0);
		zwrt_sha256_to_hex(scratch + sa, slot_len, sha_slot);
		http_json_okf(s, "{\"ok\":true,\"mode\":\"fenced-" BOARD_SLUG "\","
			      "\"boot_2_5m\":{\"off\":\"0x00000000\",\"size\":%u,\"ms\":%lu,\"sha256\":\"%s\"},"
			      "\"uboot_slots_768k\":{\"off\":\"0x%08x\",\"size\":%u,\"sha256\":\"%s\"}}\n",
			      boot_len, ms1, sha_boot, sa, slot_len, sha_slot);
		return;
	}

	/* 15. GET /dump?target=<name> | /dump?mtd=<idx> | /dump?off=<hex>&len=<hex> (0..256 MiB streaming) */
	if (route_is(is_get, path, "/dump")) {
		char tgt[32] = "", mtd_s[16] = "", off_s[24] = "", len_s[24] = "", raw_s[8] = "";
		char fname[64] = BOARD_SLUG "-dump.bin";
		u32 off = 0, sz = 0, blk_s, blk_e, b, good = 0, stream_bytes;
		bool keep_bad = req_flag1("raw"); (void)raw_s;
		u16 *bmap = slot_stream_blk_map(s);
		size_t k;

		if (!req_param("target", tgt, sizeof(tgt)) &&
		    req_param("mtd", mtd_s, sizeof(mtd_s)) && mtd_s[0]) {
			if (!strncmp(mtd_s, "mtd", 3))
				strlcpy(tgt, mtd_s, sizeof(tgt));
			else
				snprintf(tgt, sizeof(tgt), "mtd%s", mtd_s);
		}

		if (tgt[0]) {
			if (!resolve_named_or_locked_part(tgt, &off, &sz, NULL) || !sz) {
				http_json_err(s, 400, "unknown dump target");
				return;
			}
			snprintf(fname, sizeof(fname), BOARD_SLUG "-%s.bin", tgt);
			for (k = 0; fname[k]; k++)
				if (fname[k] == ' ' || fname[k] == '/')
					fname[k] = '_';
		} else if (req_param("off", off_s, sizeof(off_s)) &&
			   req_param("len", len_s, sizeof(len_s))) {
			off = parse_u32_auto(off_s);
			sz  = parse_u32_auto(len_s);
			if ((off & (SPINAND_BLK_SIZE - 1)) || (sz & (SPINAND_BLK_SIZE - 1)) ||
			    sz == 0 || off >= ZWRT_FLASH_TOTAL || sz > (ZWRT_FLASH_TOTAL - off)) {
				http_json_err(s, 400, "need block align");
				return;
			}
			snprintf(fname, sizeof(fname), BOARD_SLUG "-0x%08x-0x%x.bin", off, sz);
		} else {
			http_json_err(s, 400, "need target/off");
			return;
		}

		blk_s = off / SPINAND_BLK_SIZE;
		blk_e = (off + sz) / SPINAND_BLK_SIZE;
		for (b = blk_s; b < blk_e && b < SPINAND_TOTAL_BLKS; b++) {
			if ((b & 63U) == 0U)
				zx_wdt_pet_all();
			if (!keep_bad && zx_spifc_block_is_bad(b))
				continue;
			bmap[good++] = (u16)b;
		}
		if (!good) {
			http_json_err(s, 500, "no good NAND blocks");
			return;
		}
		stream_bytes = min_t(u32, sz, good * SPINAND_BLK_SIZE);
		oplog_add("DUMP", "streaming %s (0x%08x, %u KiB, %u blks)", fname, off, stream_bytes >> 10, good);

		s->close_after_tx     = true;
		s->is_nand_stream     = true;
		s->stream_good_cnt    = good;
		s->stream_cached_lblk = 0xffffffffU;
		s->tx_body            = NULL;
		s->resp_hdr_len       = snprintf(s->resp_hdr, sizeof(s->resp_hdr),
			"HTTP/1.1 200 OK\r\n"
			"Content-Type: application/octet-stream\r\n"
			"Content-Disposition: attachment; filename=\"%s\"\r\n"
			"X-ZWRT-Good-Blocks: %u\r\n"
			"Content-Length: %u\r\n"
			"Connection: close\r\n"
			"Cache-Control: no-store\r\n\r\n",
			fname, good, stream_bytes);
		s->tx_total = s->resp_hdr_len + stream_bytes;
		s->tx_sent  = 0;
		s->tx_acked = 0;
		tcp_pump_tx(s);
		return;
	}

#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	if (is_post && (!strcmp(path, "/flash-combo") || !strcmp(path, "/flash-write") ||
			!strcmp(path, "/flash-erase") || !strcmp(path, "/part-table") ||
			!strcmp(path, "/set-ip") ||
			!strcmp(path, "/uboot-update"))) {
		oplog_add("FENCE", "PROBE-RO blocked %s", uri);
		http_json_err(s, 403, "PROBE_RO_LOCKED: Flash write disabled (use /boot-ram)");
		return;
	}
#else
	/* 16. POST /flash-combo */
	if (route_is(is_post, path, "/flash-combo")) {
		bool rst, is_async;
		int ret;

		if (httpd_flash_busy_reject(s))
			return;
		if (!req_uploaded_sha8(s, true))
			return;
		if (!strcmp(g_up.format, "UIMAGE-UBOOT")) {
			http_json_err(s, 400, "UBOOT_UIMAGE_MISFLASH: use /uboot-update");
			return;
		}
#if BOARD_SR1010_AES_FIT
		if (!strcmp(g_up.format, "SR1010-MKFW")) {
			ulong t0 = get_timer(0);
			ret = sr1010_flash_mkfw_slot1();
			if (ret) {
				http_json_fail(s, 500, ret, "sr1010_mkfw_flash_failed");
				return;
			}
			oplog_add("FLASH", "SR1010-MKFW slot1 (%u B, %lu ms)", g_up.kern_len, get_timer(t0));
			http_json_okf(s, "{\"ok\":true,\"mode\":\"SR1010-MKFW\",\"desc\":\"%s\",\"reset_data\":false,"
				      "\"kernel_written\":%u,\"rootfs_written\":0,\"total_ms\":%lu,\"sha256\":\"%s\"}\n",
				      g_up.desc, g_up.kern_len, get_timer(t0), g_up.sha256_hex);
			return;
		}
#endif
		rst = req_flag1("reset_data");
		is_async = req_flag1("async");
		ret = flash_job_start_combo(rst);
		if (ret) {
			http_json_fail(s, 500, ret, "flash_combo_failed");
			return;
		}
		if (is_async) {
			http_json_okf(s, "{\"ok\":true,\"async\":true,\"job_id\":%u,\"mode\":\"%s\","
				      "\"target\":\"combo\",\"total_blks\":%u}\n",
				      g_flash_job.job_id, g_flash_job.mode, g_flash_job.total_blks);
			return;
		}
		ret = flash_job_run_sync();
		if (ret) {
			http_json_fail(s, 500, ret, "flash_combo_failed");
			return;
		}
		http_json_okf(s, "{\"ok\":true,\"mode\":\"%s\",\"desc\":\"%s\",\"reset_data\":%s,"
			      "\"kernel_written\":%u,\"rootfs_written\":%u,\"total_ms\":%lu,\"sha256\":\"%s\"}\n",
			      g_up.format, g_up.desc, jb(rst),
			      g_up.kern_len, g_up.root_len, g_flash_job.elapsed_ms, g_up.sha256_hex);
		return;
	}

	/* 17. POST /flash-write */
	if (route_is(is_post, path, "/flash-write")) {
		char tgt[32] = "", off_s[24] = "", max_s[24] = "";
		bool is_async = req_flag1("async");
		u32 prev_id = g_flash_job.job_id;
		struct flash_stage_desc *st;
		int ret;

		if (httpd_flash_busy_reject(s))
			return;
		if (!req_uploaded_sha8(s, false))
			return;
		if (req_param("target", tgt, sizeof(tgt)) && tgt[0]) {
			bool force = req_flag1("force");
			u32 o = 0, sz = 0;

			if (!resolve_part_or_err(s, tgt, &o, &sz, true))
				return;
			if (!force) {
				if (!strcmp(g_up.format, "UIMAGE-UBOOT")) {
					http_json_err(s, 400, "UBOOT_UIMAGE_MISFLASH: use /uboot-update");
					return;
				}
				if (!strcmp(g_up.format, "SYSUPGRADE-TAR") || !strcmp(g_up.format, "SR1010-MKFW")) {
					http_json_err(s, 400, "use /flash-combo");
					return;
				}
				if (!strcmp(tgt, "kernel") && strcmp(g_up.format, "FIT")) {
					http_json_err(s, 400, "need FIT/force");
					return;
				}
				if ((!strcmp(tgt, "ubi") || !strcmp(tgt, "rootfs")) &&
				    strcmp(g_up.format, "FACTORY-UBI") && strcmp(g_up.format, "SQUASHFS")) {
					http_json_err(s, 400, "need UBI/force");
					return;
				}
			}
			memset(&g_flash_job, 0, sizeof(g_flash_job));
			g_flash_job.job_id  = prev_id;
			g_flash_job.written = g_up.size;
			strlcpy(g_flash_job.mode, "PARTITION", sizeof(g_flash_job.mode));
			strlcpy(g_flash_job.target, tgt, sizeof(g_flash_job.target));
			strlcpy(g_flash_job.sha256, g_up.sha256_hex, sizeof(g_flash_job.sha256));
			st = &g_flash_job.stages[g_flash_job.stage_cnt++];
			strlcpy(st->label, tgt, sizeof(st->label));
			strlcpy(st->part_name, tgt, sizeof(st->part_name));
			if (!strcmp(tgt, "ubi") && !memcmp((const void *)ZWRT_UPLOAD_BUF_ADDR, "hsqs", 4)) {
				st->op = FJ_OP_UBI_WRAP;
				st->vols[0] = (struct ubi_vol_spec){ "rootfs", (const u8 *)ZWRT_UPLOAD_BUF_ADDR, g_up.size, 1, 0 };
				st->vols[1] = (struct ubi_vol_spec){ "rootfs_data", NULL, 0, 1, 1 };
				st->nvols = 2;
			} else if (!strcmp(tgt, "rootfs") && !memcmp((const void *)ZWRT_UPLOAD_BUF_ADDR, "hsqs", 4)) {
				st->op = FJ_OP_UBI_WRAP;
				st->vols[0] = (struct ubi_vol_spec){ "rootfs", (const u8 *)ZWRT_UPLOAD_BUF_ADDR, g_up.size, 2, 0 };
				st->nvols = 1;
			} else {
				st->op = FJ_OP_RAW_PART;
				st->data = (const u8 *)ZWRT_UPLOAD_BUF_ADDR;
				st->len = g_up.size;
				st->tail_clean = true;
			}
		} else if (req_param("off", off_s, sizeof(off_s)) &&
			   req_param("max", max_s, sizeof(max_s))) {
			u32 o = parse_u32_auto(off_s), m = parse_u32_auto(max_s);

			strlcpy(tgt, "custom", sizeof(tgt));
			memset(&g_flash_job, 0, sizeof(g_flash_job));
			g_flash_job.job_id  = prev_id;
			g_flash_job.written = g_up.size;
			strlcpy(g_flash_job.mode, "PARTITION", sizeof(g_flash_job.mode));
			strlcpy(g_flash_job.target, tgt, sizeof(g_flash_job.target));
			strlcpy(g_flash_job.sha256, g_up.sha256_hex, sizeof(g_flash_job.sha256));
			st = &g_flash_job.stages[g_flash_job.stage_cnt++];
			st->op = FJ_OP_RAW_RANGE;
			strlcpy(st->label, "custom", sizeof(st->label));
			st->part_off = o;
			st->part_sz = m;
			st->data = (const u8 *)ZWRT_UPLOAD_BUF_ADDR;
			st->len = g_up.size;
			st->tail_clean = true;
		} else {
			http_json_err(s, 400, "need target/off");
			return;
		}
		ret = flash_job_prevalidate_and_start();
		if (ret == -EROFS) {
			http_json_err(s, 403, "FENCE_BLOCKED");
			return;
		}
		if (ret) {
			http_json_statusf(s, "500 Internal Server Error",
					  "{\"ok\":false,\"target\":\"%s\",\"err\":%d}\n", tgt, ret);
			return;
		}
		if (is_async) {
			http_json_okf(s, "{\"ok\":true,\"async\":true,\"job_id\":%u,\"mode\":\"PARTITION\","
				      "\"target\":\"%s\",\"total_blks\":%u}\n",
				      g_flash_job.job_id, tgt, g_flash_job.total_blks);
			return;
		}
		ret = flash_job_run_sync();
		if (ret) {
			http_json_statusf(s, "500 Internal Server Error",
					  "{\"ok\":false,\"target\":\"%s\",\"err\":%d}\n", tgt, ret);
			return;
		}
		http_json_okf(s, "{\"ok\":true,\"target\":\"%s\",\"written\":%u,\"ms\":%lu,\"sha256\":\"%s\"}\n",
			      tgt, g_up.size, g_flash_job.elapsed_ms, g_up.sha256_hex);
		return;
	}

	/* 18. POST /flash-erase */
	if (route_is(is_post, path, "/flash-erase")) {
		char tgt[32] = "";
		bool is_async = req_flag1("async");
		u32 o = 0, sz = 0, prev_id = g_flash_job.job_id;
		struct flash_stage_desc *st;
		int ret;

		if (httpd_flash_busy_reject(s))
			return;
		if (!req_confirm_word(s, "ERASE"))
			return;
		req_param("target", tgt, sizeof(tgt));
		if (!resolve_part_or_err(s, tgt, &o, &sz, true))
			return;
		memset(&g_flash_job, 0, sizeof(g_flash_job));
		g_flash_job.job_id    = prev_id;
		g_flash_job.is_erase  = true;
		g_flash_job.erase_off = o;
		g_flash_job.erase_len = sz;
		strlcpy(g_flash_job.mode, "ERASE", sizeof(g_flash_job.mode));
		strlcpy(g_flash_job.target, tgt, sizeof(g_flash_job.target));
		st = &g_flash_job.stages[g_flash_job.stage_cnt++];
		st->op = FJ_OP_RAW_RANGE;
		strlcpy(st->label, tgt, sizeof(st->label));
		st->part_off = o;
		st->part_sz = sz;
		st->data = NULL;
		st->len = 0;
		st->tail_clean = true;
		ret = flash_job_prevalidate_and_start();
		if (ret) {
			http_json_statusf(s, "500 Internal Server Error",
					  "{\"ok\":false,\"error\":\"erase_failed\",\"err\":%d}\n", ret);
			return;
		}
		if (is_async) {
			http_json_okf(s, "{\"ok\":true,\"async\":true,\"job_id\":%u,\"mode\":\"ERASE\","
				      "\"target\":\"%s\",\"total_blks\":%u}\n",
				      g_flash_job.job_id, tgt, g_flash_job.total_blks);
			return;
		}
		ret = flash_job_run_sync();
		if (ret) {
			http_json_statusf(s, "500 Internal Server Error",
					  "{\"ok\":false,\"error\":\"erase_failed\",\"err\":%d}\n", ret);
			return;
		}
		http_json_okf(s, "{\"ok\":true,\"target\":\"%s\",\"off\":\"0x%08x\",\"len\":%u,\"ms\":%lu}\n",
			      tgt, o, sz, g_flash_job.elapsed_ms);
		return;
	}

	/* 19. POST /part-table */
	if (route_is(is_post, path, "/part-table")) {
		char pre[32] = "", spec[512] = "";
		struct zwpt_table pt;
		u32 seq = 0;
		int ret;

		if (req_param("preset", pre, sizeof(pre)) && pre[0]) {
			ret = zwpt_apply_preset(pre);
			zwpt_get_table(&pt, NULL);
			if (!ret)
				oplog_add("ZWPT", "applied preset '%s' (seq=%u)", pre, pt.seq);
			http_json_statusf(s, ret == -EROFS ? "403 Forbidden" : (ret ? "400 Bad Request" : "200 OK"),
					  "{\"ok\":%s,\"preset\":\"%s\",\"saved\":%s,\"ret\":%d,\"seq\":%u,\"error\":\"%s\"}\n",
					  jb(!ret), pre, jb(!ret), ret, pt.seq,
					  ret == -EROFS ? "FENCE_BLOCKED" : (ret ? "invalid_preset" : ""));
			return;
		}
		if (req_param("spec", spec, sizeof(spec)) && spec[0]) {
			ret = zwpt_save_custom_spec(spec, &seq);
			if (!ret)
				oplog_add("ZWPT", "saved custom spec (seq=%u)", seq);
			http_json_statusf(s, ret == -EROFS ? "403 Forbidden" : (ret ? "400 Bad Request" : "200 OK"),
					  "{\"ok\":%s,\"saved\":%s,\"ret\":%d,\"seq\":%u,\"error\":\"%s\"}\n",
					  jb(!ret), jb(!ret), ret, seq,
					  ret == -EROFS ? "FENCE_BLOCKED" : (ret ? "invalid_spec" : ""));
			return;
		}
		http_json_err(s, 400, "specify preset= or spec=");
		return;
	}
#endif

	/* 20. POST /boot-ram */
	if (route_is(is_post, path, "/boot-ram")) {
		if (!g_up.size || strcmp(g_up.format, "FIT")) {
			http_json_err(s, 400, "upload FIT image first");
			return;
		}
		if (!zwrt_psci_is_ready()) {
			http_json_err(s, 500, "PSCI unverified");
			return;
		}
		g_defer_boot_ram = true;
		g_defer_boot_ram_ms = get_timer(0) + 250;
		oplog_add("BOOT", "direct-boot RAM FIT %s (%u B)", g_up.name, g_up.size);
		http_json_okf(s, "{\"ok\":true,\"msg\":\"Direct-booting %s from RAM (0 flash writes)...\"}\n", g_up.name);
		return;
	}

	/* 21. POST /boot-ctrl */
	if (route_is(is_post, path, "/boot-ctrl")) {
		char act[24] = "";
#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
		struct zwbm_record bm;
		int ret;
#endif

		req_param("action", act, sizeof(act));
		if (!strcmp(act, "phy-reset")) {
			g_defer_phy_reset = true;
			g_defer_phy_reset_ms = get_timer(0) + 200;
			oplog_add("NET", "scheduled PHY reset (200 ms)");
			http_queue_json(s, "200 OK",
					"{\"ok\":true,\"action\":\"phy-reset\",\"msg\":\"PHY reset scheduled (200 ms)...\"}\n");
			return;
		}
		if (!strcmp(act, "boot") || !strcmp(act, "boot-a")) {
			g_defer_boot_flash = true;
			g_defer_boot_flash_ms = get_timer(0) + 250;
			oplog_add("BOOT", "boot-ctrl boot Flash");
			http_queue_json(s, "200 OK", "{\"ok\":true,\"msg\":\"Direct-booting Linux kernel...\"}\n");
			return;
		}
#if IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
		oplog_add("FENCE", "PROBE-RO blocked /boot-ctrl %s", act);
		http_json_err(s, 403, "PROBE_RO_LOCKED: bootmeta write disabled in PROBE-RO");
		return;
	}
#else
		if (!strcmp(act, "clear-fail")) {
			zwbm_read(&bm);
			bm.try_count = 0;
			bm.force_httpd = 0;
			bm.last_err[0] = '\0';
			ret = zwbm_write(&bm);
			oplog_add("BOOT", "cleared ZWBM fail counter");
			http_json_okf(s, "{\"ok\":%s,\"action\":\"clear-fail\",\"ret\":%d}\n", jb(!ret), ret);
			return;
		}
		if (!strcmp(act, "force-httpd")) {
			zwbm_read(&bm);
			bm.force_httpd = 1;
			ret = zwbm_write(&bm);
			oplog_add("BOOT", "armed ZWBM force_httpd=1");
			http_json_okf(s, "{\"ok\":%s,\"action\":\"force-httpd\",\"ret\":%d}\n", jb(!ret), ret);
			return;
		}
		http_queue_json(s, "400 Bad Request",
				"{\"ok\":false,\"error\":\"unknown action\",\"allowed\":[\"boot\",\"phy-reset\",\"clear-fail\",\"force-httpd\"]}\n");
		return;
	}

	/* 22. POST /set-ip */
	if (route_is(is_post, path, "/set-ip")) {
		char ip_s[24] = "";
		u8 c = 0;
		ulong t0 = get_timer(0);
		int ret;

		if (!req_param("ip", ip_s, sizeof(ip_s)) ||
		    !zwrt_parse_lan_ipv4(ip_s, &c)) {
			http_json_err(s, 400, "want 192.168.<0..254>.1");
			return;
		}
		ret = zwrt_save_lan_ip(c);
		if (ret) {
			http_json_fail(s, 500, ret, "dual_slot_save_failed");
			return;
		}
		u8 nip[4] = { 192, 168, c, 1 };
		memcpy(&g_defer_new_ip_be, nip, 4);
		g_defer_ip_switch = true;
		g_defer_ip_ms = get_timer(0) + 450;
		oplog_add("NET", "saved dual-slot LAN IP 192.168.%u.1", c);
		http_json_okf(s, "{\"ok\":true,\"lan_ip\":\"192.168.%u.1\",\"live_switch_ms\":450,"
			      "\"slot_b_ok\":true,\"slot_a_ok\":true,\"ms\":%lu}\n",
			      c, get_timer(t0));
		return;
	}

	/* 23. POST /uboot-update */
	if (route_is(is_post, path, "/uboot-update")) {
		char sl[12] = "", cf[16] = "", ip_s[24] = "";
		u8 mask = 0;
		const u8 *up_src = (const u8 *)ZWRT_UPLOAD_BUF_ADDR;
		u8 *img = (u8 *)ZWRT_DUMP_SCRATCH_ADDR;
		char final_sha[65];
		ulong t0 = get_timer(0);
		int ret;

		if (!g_up.size || strcmp(g_up.format, "UIMAGE-UBOOT")) {
			http_json_err(s, 400, "need uImage");
			return;
		}
		(void)cf;
		if (!req_confirm_sha8(s))
			return;
		req_param("slot", sl, sizeof(sl));
		if (!strcmp(sl, "a")) mask = 0x01;
		else if (!strcmp(sl, "b")) mask = 0x02;
		else if (!strcmp(sl, "both")) mask = 0x03;
		else {
			http_json_err(s, 400, "bad slot");
			return;
		}

		if (g_up.size > UBOOT_SLOT_SIZE) {
			http_json_err(s, 400, "uImage>256K");
			return;
		}
		memcpy(img, up_src, g_up.size);
		strlcpy(final_sha, g_up.sha256_hex, sizeof(final_sha));

		if (req_param("ip", ip_s, sizeof(ip_s)) && ip_s[0]) {
			u32 dsize, hit_off = 0;
			u8 c = 0;
			__be32 *hdr32 = (__be32 *)img;

			if (!zwrt_parse_lan_ipv4(ip_s, &c)) {
				http_json_err(s, 400, "want 192.168.<0..254>.1");
				return;
			}
			dsize = be32_to_cpu(hdr32[3]);
			if (g_up.size < 64U || dsize > g_up.size - 64U ||
			    !zwrt_find_ip_record_offset(img, 64U, 64U + dsize, &hit_off)) {
				http_json_err(s, 400, "no ZWRTIP0");
				return;
			}
			img[hit_off + 10] = c;
			hdr32[6] = cpu_to_be32(crc32(0, img + 64, dsize));
			hdr32[1] = 0;
			hdr32[1] = cpu_to_be32(crc32(0, img, 64));
			zwrt_sha256_to_hex(img, g_up.size, final_sha);
		}

		ret = zwrt_update_uboot_slots(img, g_up.size, mask);
		if (ret) {
			http_json_fail(s, 500, ret, "uboot_slot_update_failed");
			return;
		}
		oplog_add("UBOOT", "updated slot=%s (%u B, sha=%.8s)", sl, g_up.size, final_sha);
		http_json_okf(s, "{\"ok\":true,\"slot\":\"%s\",\"slot_b_ok\":%s,\"slot_a_ok\":%s,"
			      "\"bytes\":%u,\"ms\":%lu,\"sha256\":\"%s\"}\n",
			      sl, jb((mask & 2)), jb((mask & 1)),
			      g_up.size, get_timer(t0), final_sha);
		return;
	}
#endif

	/* 24. POST /reboot */
	if (route_is(is_post, path, "/reboot")) {
		g_defer_reboot = true;
		g_defer_reboot_ms = get_timer(0) + 200;
		oplog_add("BOOT", "reboot requested via Web UI");
		http_queue_json(s, "200 OK", "{\"ok\":true,\"msg\":\"Rebooting " BOARD_SLUG "...\"}\n");
		return;
	}

	http_queue_response(s, "404 Not Found", "text/plain", "Not Found\n", 10);
}

/* Strict HTTP request-line parser (`METHOD SP URI SP HTTP/...`) without vsscanf */
static noinline void http_parse_req_line(const char *hdr, char *method, u32 m_cap, char *uri, u32 u_cap)
{
	u32 i = 0;

	while (*hdr == ' ' || *hdr == '\t')
		hdr++;
	while (*hdr && *hdr != ' ' && *hdr != '\t' && *hdr != '\r' && *hdr != '\n') {
		if (i + 1 < m_cap)
			method[i++] = *hdr;
		hdr++;
	}
	method[i] = '\0';
	while (*hdr == ' ' || *hdr == '\t')
		hdr++;
	i = 0;
	while (*hdr && *hdr != ' ' && *hdr != '\t' && *hdr != '\r' && *hdr != '\n') {
		if (i + 1 < u_cap)
			uri[i++] = *hdr;
		hdr++;
	}
	uri[i] = '\0';
}

/* --- RFC 854 Telnet (:23) Session Output & Input State Machine --- */
static char *telnet_slot_buf(struct tcp_slot *s)
{
	int idx = (int)(s - g_slots);
	return g_telnet_tx_buf[(idx >= 0 ? idx : 0) % TELNET_MAX_CONNS];
}

static noinline void telnet_queue_text(struct tcp_slot *s, const char *raw_str, bool close_conn)
{
	char *tbuf = telnet_slot_buf(s);
	u32 pos = 0;

	/* Convert LF -> CRLF cleanly */
	for (; *raw_str && pos + 4 < TELNET_TX_BUF_SZ; raw_str++) {
		if (*raw_str == '\n') {
			tbuf[pos++] = '\r';
			tbuf[pos++] = '\n';
		} else if (*raw_str != '\r') {
			tbuf[pos++] = *raw_str;
		}
	}
	s->close_after_tx = close_conn;
	s->resp_hdr_len = 0;
	s->tx_body  = (const u8 *)tbuf;
	s->tx_total = pos;
	s->tx_sent  = 0;
	s->tx_acked = 0;
	tcp_pump_tx(s);
}

static noinline void telnet_send_banner(struct tcp_slot *s)
{
	const char *tok = env_get("failsafe_console_token");
	char ban[256];

	s->tel_authed = !(tok && *tok);
	snprintf(ban, sizeof(ban),
		 "=== " BOARD_BANNER_NAME " (U-Boot " PLAIN_VERSION ", " U_BOOT_DATE " " U_BOOT_TIME " " U_BOOT_TZ ") ===\n"
		 "Type 'help' or 'exit'.\n%s",
		 s->tel_authed ? BOARD_PROMPT : "Password: ");
	telnet_queue_text(s, ban, false);
}

static noinline void telnet_on_payload(struct tcp_slot *s, const u8 *data, u32 len)
{
	static char cli_out[6144];
	static char __maybe_unused reply[6656];
	u8 iac_rep[24];
	u32 iac_rlen = 0, i;

	if (s->tx_total > 0)
		return; /* wait until current command response drains */

	for (i = 0; i < len; i++) {
		u8 b = data[i];

		if (s->tel_iac_state == 1) {
			if (b == TEL_WILL || b == TEL_WONT || b == TEL_DO || b == TEL_DONT) {
				s->tel_iac_cmd = b;
				s->tel_iac_state = 2;
			} else if (b == TEL_SB) {
				s->tel_iac_state = 3;
			} else {
				s->tel_iac_state = 0;
			}
			continue;
		}
		if (s->tel_iac_state == 2) {
			/* Keep client in standard NVT line mode (refuse remote DO/WILL options) */
			if (iac_rlen + 3 <= sizeof(iac_rep)) {
				if (s->tel_iac_cmd == TEL_DO) {
					iac_rep[iac_rlen++] = TEL_IAC;
					iac_rep[iac_rlen++] = TEL_WONT;
					iac_rep[iac_rlen++] = b;
				} else if (s->tel_iac_cmd == TEL_WILL) {
					iac_rep[iac_rlen++] = TEL_IAC;
					iac_rep[iac_rlen++] = TEL_DONT;
					iac_rep[iac_rlen++] = b;
				}
			}
			s->tel_iac_state = 0;
			continue;
		}
		if (s->tel_iac_state == 3) {
			if (b == TEL_IAC)
				s->tel_iac_state = 4;
			continue;
		}
		if (s->tel_iac_state == 4) {
			s->tel_iac_state = (b == TEL_SE) ? 0 : 3;
			continue;
		}
		if (b == TEL_IAC) {
			s->tel_iac_state = 1;
			continue;
		}

		if (s->tel_skip_lf) {
			s->tel_skip_lf = false;
			if (b == '\n' || b == '\0')
				continue;
		}

		if (b == '\r' || b == '\n') {
			const char *req_tok = env_get("failsafe_console_token");
			bool trunc = false;

			if (b == '\r')
				s->tel_skip_lf = true;
			s->tel_line[s->tel_line_len] = '\0';
			s->tel_line_len = 0;

			if (!s->tel_authed) {
				if (req_tok && !strcmp(s->tel_line, req_tok)) {
					s->tel_authed = true;
					telnet_queue_text(s, "Authenticated.\n" BOARD_PROMPT "", false);
				} else {
					telnet_queue_text(s, "Access denied.\nPassword: ", false);
				}
				return;
			}
			if (!strcmp(s->tel_line, "exit") || !strcmp(s->tel_line, "quit")) {
				telnet_queue_text(s, "Bye.\n", true);
				return;
			}
			if (s->tel_line[0] == '\0') {
				telnet_queue_text(s, BOARD_PROMPT, false);
				return;
			}
			if (g_flash_job.active) {
				telnet_queue_text(s, "Flash job in progress; please wait.\n" BOARD_PROMPT, false);
				return;
			}
			exec_cli_captured(s->tel_line, cli_out, sizeof(cli_out), &trunc);
			snprintf(reply, sizeof(reply), "%s%s" BOARD_PROMPT,
				 cli_out, trunc ? "\n[...truncated...]\n" : "");
			telnet_queue_text(s, reply, false);
			return;
		} else if (b == 0x08U || b == 0x7fU) {
			if (s->tel_line_len > 0)
				s->tel_line_len--;
		} else if (b == 0x03U) {
			s->tel_line_len = 0;
			telnet_queue_text(s, "^C\n" BOARD_PROMPT, false);
			return;
		} else if (b >= 0x20U && b < 0x7fU) {
			if (s->tel_line_len + 1 < sizeof(s->tel_line))
				s->tel_line[s->tel_line_len++] = (char)b;
		}
	}

	if (iac_rlen > 0 && s->tx_total == 0) {
		tcp_send_pkt(s->local_port, s->peer_mac, s->peer_ip, s->peer_port,
			     s->snd_nxt, s->rcv_nxt, TCP_ACK | TCP_PSH, iac_rep, iac_rlen);
		s->snd_nxt += iac_rlen;
		s->ack_pending = 0;
	}
}

/* Process newly arrived in-order TCP payload bytes */
static noinline void tcp_on_payload(struct tcp_slot *s, const u8 *data, u32 len)
{
	if (s->local_port == ZX_TELNET_PORT) {
		telnet_on_payload(s, data, len);
		return;
	}

	if (!s->hdr_parsed) {
		u32 space = (TCP_REQ_HDR_SZ - 1) - s->req_hdr_len;
		u32 copy = min_t(u32, len, space);
		char *eoh;

		memcpy(s->req_hdr + s->req_hdr_len, data, copy);
		s->req_hdr_len += copy;
		s->req_hdr[s->req_hdr_len] = '\0';

		eoh = strstr(s->req_hdr, "\r\n\r\n");
		if (!eoh) {
			if (s->req_hdr_len >= TCP_REQ_HDR_SZ - 1U) {
				s->hdr_parsed = true;
				http_queue_json(s, "431 Err", "{\"ok\":false,\"error\":\"hdr>8K\"}\n");
			}
			return;
		}

		u32 hdr_bytes = (u32)(eoh - s->req_hdr) + 4U;
		u32 prev_hdr  = s->req_hdr_len - copy;
		u32 consumed  = (hdr_bytes > prev_hdr) ? (hdr_bytes - prev_hdr) : 0U;
		const u8 *body_ptr = data + consumed;
		u32 body_rem = (len > consumed) ? (len - consumed) : 0U;

		s->hdr_parsed = true;
		s->req_hdr[hdr_bytes - 2] = '\0';
		http_parse_req_line(s->req_hdr, s->req_method, sizeof(s->req_method),
				    s->req_uri, sizeof(s->req_uri));

		/* 1. POST /upload streams directly into 0x91000000 (up to 192 MiB) */
		if (!strcmp(s->req_method, "POST") && uri_path_eq(s->req_uri, "/upload")) {
			const char *cl = ci_strstr(s->req_hdr, "content-length:");
			const char *bd = ci_strstr(s->req_hdr, "boundary=");

			if (g_upload_active || g_flash_job.active) {
				http_queue_json(s, "409 Conflict", "{\"ok\":false,\"error\":\"upload/flash busy\"}\n");
				return;
			}
			if (!cl) {
				http_json_err(s, 400, "missing Content-Length");
				return;
			}
			s->content_len = skip_ws_dectoul(cl + 15);
			if (s->content_len == 0 || s->content_len > ZWRT_UPLOAD_MAX_SIZE) {
				http_queue_json(s, "413 Err", "{\"ok\":false,\"error\":\"size>192M\"}\n");
				return;
			}
			if (bd) {
				const char *p = bd + 9;
				size_t bi = 0;
				if (*p == '"') p++;
				while (*p && *p != '\r' && *p != '\n' && *p != '"' && *p != ';' &&
				       bi + 1 < sizeof(s->boundary))
					s->boundary[bi++] = *p++;
				s->boundary[bi] = '\0';
			}
			if (ci_strstr(s->req_hdr, "expect: 100-continue")) {
				static const char cont[] = "HTTP/1.1 100 Continue\r\n\r\n";
				tcp_send_pkt(s->local_port, s->peer_mac, s->peer_ip, s->peer_port,
					     s->snd_nxt, s->rcv_nxt, TCP_ACK | TCP_PSH,
					     (const u8 *)cont, sizeof(cont) - 1);
				s->snd_nxt += sizeof(cont) - 1;
			}
			s->is_upload = true;
			s->body_rcvd = 0;
			g_upload_active = true;

			if (body_rem > 0) {
				u32 take = min_t(u32, body_rem, s->content_len);
				memcpy((void *)ZWRT_UPLOAD_BUF_ADDR, body_ptr, take);
				s->body_rcvd = take;
			}
			if (s->body_rcvd >= s->content_len)
				finalize_upload_slot(s);
			return;
		}

		/* 2. Non-upload POST with URL-encoded form body (<= 4 KiB) */
		if (!strcmp(s->req_method, "POST")) {
			const char *cl = ci_strstr(s->req_hdr, "content-length:");
			if (cl) {
				s->content_len = skip_ws_dectoul(cl + 15);
				if (s->content_len > TCP_POST_BODY_MAX) {
					http_queue_json(s, "413 Err", "{\"ok\":false,\"error\":\"form>4K\"}\n");
					return;
				}
				if (s->content_len > 0) {
					u32 take = min_t(u32, body_rem, s->content_len);
					s->is_form_post = true;
					if (take > 0)
						memcpy(s->post_body, body_ptr, take);
					s->body_rcvd = take;
					s->post_body[s->body_rcvd] = '\0';
					if (s->body_rcvd < s->content_len)
						return;
					s->is_form_post = false;
				}
			}
		}

		handle_http_request(s, s->req_method, s->req_uri);
		return;
	}

	if (s->is_upload && s->body_rcvd < s->content_len) {
		u32 take = min_t(u32, len, s->content_len - s->body_rcvd);

		memcpy((u8 *)ZWRT_UPLOAD_BUF_ADDR + s->body_rcvd, data, take);
		s->body_rcvd += take;
		if (s->body_rcvd >= s->content_len)
			finalize_upload_slot(s);
		return;
	}

	if (s->is_form_post && s->body_rcvd < s->content_len) {
		u32 take = min_t(u32, len, s->content_len - s->body_rcvd);

		memcpy(s->post_body + s->body_rcvd, data, take);
		s->body_rcvd += take;
		s->post_body[s->body_rcvd] = '\0';
		if (s->body_rcvd >= s->content_len) {
			s->is_form_post = false;
			handle_http_request(s, s->req_method, s->req_uri);
		}
	}
}

/* Built-in ARP Responder */
static void handle_arp_rx(const u8 *pkt, u32 len)
{
	u8 reply[42];

	if (len < 42)
		return;
	if (pkt[14] != 0x00 || pkt[15] != 0x01 || pkt[16] != 0x08 || pkt[17] != 0x00 ||
	    pkt[18] != 6 || pkt[19] != 4 || pkt[20] != 0x00 || pkt[21] != 0x01)
		return;
	if (memcmp(pkt + 38, &g_our_ip_be, 4))
		return;

	memcpy(reply, pkt + 22, 6);
	memcpy(reply + 6, g_our_mac, 6);
	reply[12] = 0x08; reply[13] = 0x06;
	reply[14] = 0x00; reply[15] = 0x01;
	reply[16] = 0x08; reply[17] = 0x00;
	reply[18] = 6;    reply[19] = 4;
	reply[20] = 0x00; reply[21] = 0x02;
	memcpy(reply + 22, g_our_mac, 6);
	memcpy(reply + 28, &g_our_ip_be, 4);
	memcpy(reply + 32, pkt + 22, 6);
	memcpy(reply + 38, pkt + 28, 4);

	eth_tx_raw(reply, sizeof(reply));
	g_stat_arp++;
}

/* RFC 2131 8-Lease MAC-Tracked UDP DHCP Server (.100..107/.108, OFFER/ACK/NAK/INFORM + Opt 1/3/6/15/28/51/53/54) */
static bool dhcp_ip_leased_to_other(u8 host_oct, const u8 mac[6])
{
	int i;

	for (i = 0; i < (int)ARRAY_SIZE(g_leases); i++) {
		if (g_leases[i].used && g_leases[i].host_octet == host_oct &&
		    memcmp(g_leases[i].mac, mac, 6) != 0)
			return true;
	}
	return false;
}

static void dhcp_bind_lease(const u8 mac[6], u8 host_oct)
{
	int i, free_slot = -1;

	for (i = 0; i < (int)ARRAY_SIZE(g_leases); i++) {
		if (g_leases[i].used && !memcmp(g_leases[i].mac, mac, 6)) {
			g_leases[i].host_octet = host_oct;
			return;
		}
		if (!g_leases[i].used && free_slot < 0)
			free_slot = i;
	}
	if (free_slot >= 0) {
		g_leases[free_slot].used = true;
		memcpy(g_leases[free_slot].mac, mac, 6);
		g_leases[free_slot].host_octet = host_oct;
	}
}

static void dhcp_free_lease(const u8 mac[6])
{
	int i;

	for (i = 0; i < (int)ARRAY_SIZE(g_leases); i++) {
		if (g_leases[i].used && !memcmp(g_leases[i].mac, mac, 6))
			g_leases[i].used = false;
	}
}

static u8 alloc_dhcp_host_octet(const u8 mac[6], u8 our_host)
{
	int i;

	for (i = 0; i < (int)ARRAY_SIZE(g_leases); i++) {
		if (g_leases[i].used && !memcmp(g_leases[i].mac, mac, 6))
			return g_leases[i].host_octet;
	}
	for (i = 0; i < (int)ARRAY_SIZE(g_leases); i++) {
		u8 cand = (u8)(100 + i);

		if (cand == our_host)
			cand = 108;
		if (!dhcp_ip_leased_to_other(cand, mac)) {
			dhcp_bind_lease(mac, cand);
			return cand;
		}
	}
	return (our_host == 108) ? 109 : 108;
}

static void handle_dhcp_rx(const u8 *eth_src, const u8 *udp, u32 udp_len)
{
	const u8 *bootp = udp + 8;
	u32 bootp_len, idx, dst_ip_be = 0xffffffffU;
	u8 msg_type = 0, reply_type = 0;
	u8 req_ip[4] = { 0 }, srv_id[4] = { 0 }, offer_ip[4] = { 0 };
	const u8 *our = (const u8 *)&g_our_ip_be;
	static const u8 bcast_mac[6] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
	const u8 *dst_mac = bcast_mac;
	bool has_req_ip = false, has_srv_id = false, req_valid = false;
	static u8 bootp_rep[312];
	u8 *opt;
	u32 rep_len;

	if (!g_dhcpd_enabled || udp_len < 8U + 240U)
		return;
	if (((udp[0] << 8) | udp[1]) != 68 || ((udp[2] << 8) | udp[3]) != 67)
		return;
	if (bootp[0] != 1 || bootp[1] != 1 || bootp[2] != 6)
		return;
	if (bootp[236] != 0x63 || bootp[237] != 0x82 || bootp[238] != 0x53 || bootp[239] != 0x63)
		return;

	bootp_len = udp_len - 8U;
	idx = 240U;
	while (idx < bootp_len) {
		u8 code = bootp[idx++];
		u8 olen;

		if (code == 0)
			continue;
		if (code == 0xff || idx >= bootp_len)
			break;
		olen = bootp[idx++];
		if (idx + olen > bootp_len)
			break;
		if (code == 53 && olen >= 1) {
			msg_type = bootp[idx];
		} else if (code == 50 && olen == 4) {
			memcpy(req_ip, bootp + idx, 4);
			has_req_ip = true;
		} else if (code == 54 && olen == 4) {
			memcpy(srv_id, bootp + idx, 4);
			has_srv_id = true;
		}
		idx += olen;
	}

	if (msg_type == 4 || msg_type == 7) { /* DECLINE or RELEASE */
		dhcp_free_lease(bootp + 28);
		return;
	}

	if (!has_req_ip && (bootp[12] | bootp[13] | bootp[14] | bootp[15])) {
		memcpy(req_ip, bootp + 12, 4);
		has_req_ip = true;
	}
	if (has_req_ip && req_ip[0] == our[0] && req_ip[1] == our[1] && req_ip[2] == our[2] &&
	    req_ip[3] >= 2 && req_ip[3] <= 253 && req_ip[3] != our[3] &&
	    !dhcp_ip_leased_to_other(req_ip[3], bootp + 28))
		req_valid = true;

	if (msg_type == 1) { /* DHCPDISCOVER -> DHCPOFFER */
		reply_type = 2;
		if (req_valid) {
			memcpy(offer_ip, req_ip, 4);
		} else {
			memcpy(offer_ip, our, 3);
			offer_ip[3] = alloc_dhcp_host_octet(bootp + 28, our[3]);
		}
	} else if (msg_type == 3) { /* DHCPREQUEST -> DHCPACK or DHCPNAK */
		if (has_srv_id && memcmp(srv_id, our, 4) != 0)
			return; /* Client selected a different DHCP server */
		if (has_req_ip && !req_valid) {
			reply_type = 6; /* DHCPNAK forces client back to DISCOVER */
		} else {
			reply_type = 5; /* DHCPACK */
			if (req_valid) {
				memcpy(offer_ip, req_ip, 4);
				dhcp_bind_lease(bootp + 28, offer_ip[3]);
			} else {
				memcpy(offer_ip, our, 3);
				offer_ip[3] = alloc_dhcp_host_octet(bootp + 28, our[3]);
			}
		}
	} else if (msg_type == 8) { /* DHCPINFORM -> DHCPACK (yiaddr = 0, no lease time) */
		reply_type = 5;
	} else {
		return;
	}

	memset(bootp_rep, 0, sizeof(bootp_rep));
	bootp_rep[0] = 2;
	bootp_rep[1] = 1;
	bootp_rep[2] = 6;
	memcpy(bootp_rep + 4, bootp + 4, 6); /* xid (4B) + secs (2B) */
	if (reply_type != 6 && !(bootp[10] & 0x80U) &&
	    bootp[12] == our[0] && bootp[13] == our[1] && bootp[14] == our[2] &&
	    bootp[15] >= 2 && bootp[15] <= 253) {
		memcpy(bootp_rep + 10, bootp + 10, 2);
		memcpy(&dst_ip_be, bootp + 12, 4);
		if (eth_src && !(eth_src[0] & 1U))
			dst_mac = eth_src;
	} else {
		bootp_rep[10] = 0x80U; /* Broadcast flag matching L2/L3 broadcast */
	}
	if (reply_type != 6 && msg_type != 8) {
		memcpy(bootp_rep + 16, offer_ip, 4);
		memcpy(bootp_rep + 20, &g_our_ip_be, 4);
	}
	memcpy(bootp_rep + 28, bootp + 28, 16);
	bootp_rep[236] = 0x63;
	bootp_rep[237] = 0x82;
	bootp_rep[238] = 0x53;
	bootp_rep[239] = 0x63;

	opt = bootp_rep + 240;
	*opt++ = 53; *opt++ = 1; *opt++ = reply_type;
	*opt++ = 54; *opt++ = 4; memcpy(opt, &g_our_ip_be, 4); opt += 4;
	if (reply_type != 6) {
		if (msg_type != 8) {
			*opt++ = 51; *opt++ = 4;
			*opt++ = 0; *opt++ = 0; *opt++ = 0x0e; *opt++ = 0x10; /* 3600s */
		}
		*opt++ = 1;  *opt++ = 4; *opt++ = 255; *opt++ = 255; *opt++ = 255; *opt++ = 0;
		*opt++ = 28; *opt++ = 4; *opt++ = our[0]; *opt++ = our[1]; *opt++ = our[2]; *opt++ = 255;
		*opt++ = 3;  *opt++ = 4; memcpy(opt, &g_our_ip_be, 4); opt += 4;
		*opt++ = 6;  *opt++ = 4; memcpy(opt, &g_our_ip_be, 4); opt += 4;
		*opt++ = 15; *opt++ = 3; *opt++ = 'l'; *opt++ = 'a'; *opt++ = 'n';
	}
	*opt++ = 0xff;

	rep_len = (u32)(opt - bootp_rep);
	if (rep_len < 300U)
		rep_len = 300U;
	udp_send_pkt(dst_mac, dst_ip_be, 67, 68, bootp_rep, rep_len);
	g_stat_dhcp++;
	oplog_add("DHCP", "%s %02x:%02x:%02x:%02x:%02x:%02x -> %u.%u.%u.%u",
		  reply_type == 2 ? "OFFER" : (reply_type == 6 ? "NAK" : "ACK"),
		  bootp[28], bootp[29], bootp[30], bootp[31], bootp[32], bootp[33],
		  offer_ip[0], offer_ip[1], offer_ip[2], offer_ip[3]);
}

/* Authoritative UDP :53 DNS Server (Yuzhii mtk_dnsd.c compatible: failsafe.lan / uboot.lan / custom) */
static void handle_dns_rx(const u8 *pkt, u32 ip_hdr_len, const u8 *udp, u32 udp_len)
{
	const u8 *dns = udp + 8;
	u32 dns_len, pos = 12, dpos = 0, qend;
	u16 req_flags, qdcount, qtype, qclass, rflags, ancount = 0;
	u16 src_port;
	u32 peer_ip_be;
	char qname[128];
	bool domain_match;
	u8 resp[512];
	u32 rlen;

	if (!g_dnsd_enabled || udp_len < 8U + 17U)
		return;
	src_port = ((u16)udp[0] << 8) | udp[1];
	dns_len  = udp_len - 8U;
	req_flags = ((u16)dns[2] << 8) | dns[3];
	qdcount   = ((u16)dns[4] << 8) | dns[5];
	if ((req_flags & 0x8000U) || qdcount == 0 || (req_flags & 0x7800U) != 0)
		return;

	while (pos < dns_len) {
		u8 lbl = dns[pos++];
		if (lbl == 0)
			break;
		if (lbl >= 64U || pos + lbl > dns_len || dpos + lbl + 2U >= sizeof(qname))
			return;
		if (dpos > 0)
			qname[dpos++] = '.';
		memcpy(qname + dpos, dns + pos, lbl);
		dpos += lbl;
		pos += lbl;
	}
	qname[dpos] = '\0';
	if (pos + 4U > dns_len)
		return;
	qtype  = ((u16)dns[pos] << 8) | dns[pos + 1];
	qclass = ((u16)dns[pos + 2] << 8) | dns[pos + 3];
	qend   = pos + 4U;
	if (qend > 260U)
		return;

	domain_match = (!strcasecmp(qname, g_dns_domain) ||
			!strcasecmp(qname, "failsafe.lan") ||
			!strcasecmp(qname, "uboot.lan"));

	rflags = 0x8400U | (req_flags & 0x0100U); /* QR=1, AA=1, copy RD */
	if (!domain_match)
		rflags |= 0x0003U; /* NXDOMAIN for external domains */
	else if ((qtype == 1U || qtype == 255U) && (qclass == 1U || qclass == 255U))
		ancount = 1U;

	memset(resp, 0, sizeof(resp));
	resp[0] = dns[0]; resp[1] = dns[1];
	resp[2] = (u8)(rflags >> 8);
	resp[3] = (u8)(rflags & 0xff);
	resp[4] = 0; resp[5] = 1; /* QDCOUNT = 1 */
	resp[6] = 0; resp[7] = (u8)ancount;
	memcpy(resp + 12, dns + 12, qend - 12U);
	rlen = qend;

	if (ancount == 1U) {
		resp[rlen++] = 0xc0U; resp[rlen++] = 0x0cU; /* pointer to QNAME @ +12 */
		resp[rlen++] = 0x00U; resp[rlen++] = 0x01U; /* TYPE A */
		resp[rlen++] = 0x00U; resp[rlen++] = 0x01U; /* CLASS IN */
		resp[rlen++] = 0x00U; resp[rlen++] = 0x00U;
		resp[rlen++] = 0x00U; resp[rlen++] = 60U;   /* TTL 60s */
		resp[rlen++] = 0x00U; resp[rlen++] = 0x04U; /* RDLENGTH 4 */
		memcpy(resp + rlen, &g_our_ip_be, 4);
		rlen += 4U;
	}

	(void)ip_hdr_len;
	memcpy(&peer_ip_be, pkt + 26, 4);
	udp_send_pkt(pkt + 6, peer_ip_be, ZX_DNS_PORT, src_port, resp, rlen);
	g_stat_dns++;
}

/* Live UDP :37541 Net-Abort Responder inside httpd so uBootEnter/BreedEnter detects live Web UI */
static void handle_net_abort_rx(const u8 *pkt, const u8 *udp, u32 udp_len)
{
	static const u8 bcast_mac[6] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
	const char *pay = (const char *)(udp + 8);
	const char *rep = NULL;
	u32 peer_ip_be;

	if (udp_len < 8U + 11U)
		return;
	if (!memcmp(pay, "UBOOT:ABORT", 11))
		rep = "UBOOT:ABORTED";
	else if (!memcmp(pay, "BREED:ABORT", 11))
		rep = "BREED:ABORTED";
	if (!rep)
		return;

	{
		u16 sport = ((u16)udp[0] << 8) | udp[1];

		memcpy(&peer_ip_be, pkt + 26, 4);
		udp_send_pkt(pkt + 6, peer_ip_be, ZX_NET_ABORT_LISTEN_PORT,
			     sport ? sport : ZX_NET_ABORT_REPLY_PORT,
			     (const u8 *)rep, (u32)strlen(rep));
		udp_send_pkt(bcast_mac, 0xffffffffU, ZX_NET_ABORT_LISTEN_PORT,
			     ZX_NET_ABORT_REPLY_PORT, (const u8 *)rep, (u32)strlen(rep));
		if (sport != ZX_NET_ABORT_REPLY_PORT)
			udp_send_pkt(pkt + 6, peer_ip_be, ZX_NET_ABORT_LISTEN_PORT,
				     ZX_NET_ABORT_REPLY_PORT, (const u8 *)rep, (u32)strlen(rep));
	}
	g_stat_net_abort++;
}

/* Built-in ICMP Echo Responder */
static void handle_icmp_rx(const u8 *pkt, u32 ip_hdr_len, u32 icmp_len)
{
	static u8 reply[1536];
	u8 *ip, *ic;
	u16 csum;
	u32 tot_ip = 20U + icmp_len;

	if (icmp_len < 8 || icmp_len > 1480 || 14U + tot_ip > sizeof(reply))
		return;
	const u8 *ric = pkt + 14 + ip_hdr_len;
	if (ric[0] != 8 || ric[1] != 0)
		return;

	{
		u32 sip_be;
		memcpy(&sip_be, pkt + 14 + 12, 4);
		fill_eth_ipv4(reply, pkt + 6, sip_be, 1, tot_ip);
	}
	ip = reply + 14;

	ic = ip + 20;
	memcpy(ic, ric, icmp_len);
	ic[0] = 0;
	ic[2] = 0; ic[3] = 0;
	csum = csum_finish(csum_part(0, ic, icmp_len));
	ic[2] = (u8)(csum >> 8);
	ic[3] = (u8)(csum & 0xff);

	eth_tx_raw(reply, 14U + tot_ip);
	g_stat_icmp++;
}

/* Multi-Slot TCP (:80 HTTP + :23 Telnet) Input State Machine */
static void handle_tcp_rx(const u8 *pkt, u32 ip_hdr_len, u32 tcp_total_len)
{
	const u8 *tc = pkt + 14 + ip_hdr_len;
	u16 src_port, dst_port;
	u32 seq, ack, tcp_hdr_len, plen, peer_ip_be;
	u8 flags;
	struct tcp_slot *s = NULL;
	int i;

	if (tcp_total_len < 20)
		return;
	src_port = ((u16)tc[0] << 8) | tc[1];
	dst_port = ((u16)tc[2] << 8) | tc[3];
	if (!(g_httpd_enabled && dst_port == HTTP_PORT) &&
	    !(g_telnetd_enabled && dst_port == ZX_TELNET_PORT))
		return;

	tcp_hdr_len = ((u32)(tc[12] >> 4)) * 4U;
	if (tcp_hdr_len < 20 || tcp_total_len < tcp_hdr_len)
		return;

	seq   = ((u32)tc[4] << 24) | ((u32)tc[5] << 16) | ((u32)tc[6] << 8) | tc[7];
	ack   = ((u32)tc[8] << 24) | ((u32)tc[9] << 16) | ((u32)tc[10] << 8) | tc[11];
	flags = tc[13];
	plen  = tcp_total_len - tcp_hdr_len;
	memcpy(&peer_ip_be, pkt + 14 + 12, 4);

	for (i = 0; i < TCP_MAX_SLOTS; i++) {
		if (g_slots[i].state != TCP_CLOSED &&
		    g_slots[i].local_port == dst_port &&
		    g_slots[i].peer_ip == peer_ip_be &&
		    g_slots[i].peer_port == src_port) {
			s = &g_slots[i];
			break;
		}
	}

	if (flags & TCP_RST) {
		if (s)
			tcp_close_slot(s, "rst");
		return;
	}

	if (s && s->state == TCP_FIN_WAIT && (flags & TCP_SYN) && !(flags & TCP_ACK)) {
		tcp_close_slot(s, "syn_reuse");
		s = NULL;
	}
	if (!s) {
		if (!(flags & TCP_SYN) || (flags & TCP_ACK))
			return;
		if (dst_port == ZX_TELNET_PORT) {
			/* Reserve slots 0..1 for up to 2 concurrent Telnet sessions */
			for (i = 0; i < TELNET_MAX_CONNS; i++) {
				if (g_slots[i].state == TCP_CLOSED) {
					s = &g_slots[i];
					break;
				}
			}
			if (!s)
				return;
			g_stat_telnet++;
			oplog_add("TELNET", "session connected from :%u", src_port);
		} else {
			for (i = TELNET_MAX_CONNS; i < TCP_MAX_SLOTS; i++) {
				if (g_slots[i].state == TCP_CLOSED) {
					s = &g_slots[i];
					break;
				}
			}
			if (!s) {
				ulong oldest = ~0UL;
				for (i = TELNET_MAX_CONNS; i < TCP_MAX_SLOTS; i++) {
					if (!g_slots[i].is_upload && !g_slots[i].is_nand_stream && g_slots[i].last_rx_ms <= oldest) {
						oldest = g_slots[i].last_rx_ms;
						s = &g_slots[i];
					}
				}
				if (!s)
					return;
				tcp_close_slot(s, "evict");
			}
		}
		memset(s, 0, sizeof(*s));
		s->state      = TCP_SYN_RCVD;
		s->local_port = dst_port;
		memcpy(s->peer_mac, pkt + 6, 6);
		s->peer_ip    = peer_ip_be;
		s->peer_port  = src_port;
		s->rcv_nxt    = seq + 1;
		g_ip_id_seq  += 0x1000U;
		s->snd_una    = g_ip_id_seq << 8;
		s->snd_nxt    = s->snd_una + 1;
		s->last_rx_ms = s->last_tx_ms = get_timer(0);
		tcp_slot_ctl(s, s->snd_una, TCP_SYN | TCP_ACK);
		return;
	}

	s->last_rx_ms = get_timer(0);
	if (s->state == TCP_SYN_RCVD && (flags & TCP_SYN)) {
		tcp_slot_ctl(s, s->snd_una, TCP_SYN | TCP_ACK);
		return;
	}

	if (flags & TCP_ACK) {
		if (s->state == TCP_SYN_RCVD && ack == s->snd_nxt) {
			s->state = TCP_ESTABLISHED;
			s->snd_una = ack;
			if (s->local_port == ZX_TELNET_PORT)
				telnet_send_banner(s);
		} else if (s->state == TCP_ESTABLISHED || s->state == TCP_FIN_WAIT) {
			s32 newly_acked = (s32)(ack - s->snd_una);
			if (newly_acked > 0) {
				s->snd_una = ack;
				if (s->tx_total > 0)
					s->tx_acked = min_t(u32, s->tx_total, s->tx_acked + (u32)newly_acked);
			}
			if (s->state == TCP_FIN_WAIT && s->snd_una == s->snd_nxt) {
				tcp_close_slot(s, "fin_acked");
				return;
			}
		}
	}

	if (plen > 0 && s->state == TCP_ESTABLISHED) {
		s32 delta = (s32)(seq - s->rcv_nxt);
		if (delta <= 0 && (u32)(-delta) < plen) {
			u32 skip = (u32)(-delta);
			u32 new_bytes = plen - skip;

			s->rcv_nxt += new_bytes;
			s->ack_pending++;
			/* Send immediate TCP ACK for non-upload HTTP segments before running
			 * synchronous handlers so slow operations never trigger client TCP RTO/RST. */
			if (!s->is_upload && s->local_port == HTTP_PORT) {
				tcp_slot_ctl(s, s->snd_nxt, TCP_ACK);
				s->ack_pending = 0;
			}
			tcp_on_payload(s, tc + tcp_hdr_len + skip, new_bytes);
			if (s->state != TCP_CLOSED)
				s->last_rx_ms = get_timer(0);
			if (s->state == TCP_ESTABLISHED && s->tx_total == 0 && s->ack_pending &&
			    (!s->is_upload || s->ack_pending >= 2 || (flags & TCP_PSH))) {
				tcp_slot_ctl(s, s->snd_nxt, TCP_ACK);
				s->ack_pending = 0;
			}
		} else {
			tcp_slot_ctl(s, s->snd_nxt, TCP_ACK);
		}
	}

	if (s->state == TCP_ESTABLISHED && s->tx_total > 0)
		tcp_pump_tx(s);

	if (flags & TCP_FIN) {
		if (seq + plen == s->rcv_nxt)
			s->rcv_nxt += 1;
		if (s->state == TCP_FIN_WAIT) {
			tcp_slot_ctl(s, s->snd_nxt, TCP_ACK);
			tcp_close_slot(s, "fin_wait");
		} else if (s->state == TCP_ESTABLISHED && s->tx_total == 0) {
			tcp_slot_ctl(s, s->snd_nxt, TCP_FIN | TCP_ACK);
			tcp_close_slot(s, "peer_fin");
		}
	}
}

static noinline void close_slots_by_port(u16 port)
{
	int i;

	for (i = 0; i < TCP_MAX_SLOTS; i++) {
		if (g_slots[i].state != TCP_CLOSED && (!port || g_slots[i].local_port == port))
			tcp_close_slot(&g_slots[i], "off");
	}
}

static noinline bool bg_abort_enabled(void)
{
	const char *d = env_get("disable_net_abort");
	return !(d && (d[0] == '1' || !strcasecmp(d, "true")));
}

static noinline void zwrt_print_svc_status(void)
{
	const u8 *ipb = (const u8 *)&g_our_ip_be;
	struct zx_lan1_diag l1;

	zx279201_lan1_get_diag(&l1);
	printf("[BG-SVC] %s @ %u.%u.%u.%u | http=%s(%u) dhcp=%s(%u) telnet=%s(%u) dns=%s(%u) abort=%s(%u) lan1=%s\n",
	       g_bg_running ? "RUNNING" : "STOPPED",
	       ipb[0] ?: 192, ipb[1] ?: 168, ipb[0] ? ipb[2] : 1, ipb[3] ?: 1,
	       g_httpd_enabled ? "ON" : "off", g_stat_http,
	       g_dhcpd_enabled ? "ON" : "off", g_stat_dhcp,
	       g_telnetd_enabled ? "ON" : "off", g_stat_telnet,
	       g_dnsd_enabled ? "ON" : "off", g_stat_dns,
	       bg_abort_enabled() ? "ON" : "off", g_stat_net_abort,
	       l1.enabled ? "ON" : "off");
}

static noinline int zwrt_bg_ensure_eth(bool first_start)
{
	const char *ip_str;

	g_net_dev = eth_get_dev();
	if (!g_net_dev && uclass_first_device_err(UCLASS_ETH, &g_net_dev))
		return -ENODEV;
	if (!eth_is_active(g_net_dev) && eth_init() < 0)
		return -EIO;

	memcpy(g_our_mac, ((struct eth_pdata *)dev_get_plat(g_net_dev))->enetaddr, 6);
	ip_str = env_get("ipaddr");
	if (!ip_str || !*ip_str)
		ip_str = "192.168.1.1";
	zwrt_sync_net_ip_vars(ip_str, env_get("serverip"));
	g_our_ip_be = string_to_ip(ip_str).s_addr;

	memset(g_slots, 0, sizeof(g_slots));
	g_upload_active = false;
	if (first_start) {
		memset(g_leases, 0, sizeof(g_leases));
		g_defer_reboot = g_defer_boot_ram = g_defer_boot_flash = g_defer_ip_switch = g_defer_phy_reset = false;
	}
	g_bg_prev_link_mask = zx_eth_get_active_mask();
	send_garp();
	g_bg_last_wdt_ms = g_bg_last_led_ms = get_timer(0);
	return 0;
}

static noinline int zwrt_bg_start(void)
{
	const u8 *ipb = (const u8 *)&g_our_ip_be;
	const char *dom = env_get("dnsd_domain");

	if (dom && *dom)
		strlcpy(g_dns_domain, dom, sizeof(g_dns_domain));
	if (g_bg_running && g_net_dev && eth_is_active(g_net_dev)) {
		zwrt_print_svc_status();
		return 0;
	}
	eth_halt();
	if (zwrt_bg_ensure_eth(!g_bg_running)) {
		printf("httpd: eth init failed\n");
		return -EIO;
	}
	g_bg_running = true;
	oplog_add("BOOT", "httpd bg @ %u.%u.%u.%u (%s)",
		  ipb[0], ipb[1], ipb[2], ipb[3], zwbm_get_reason());
	printf(BOARD_BANNER_NAME " httpd [BACKGROUND] @ http://%u.%u.%u.%u:%u & http://%s/\n",
	       ipb[0], ipb[1], ipb[2], ipb[3], HTTP_PORT, g_dns_domain);
	printf("  Services: HTTP(:80 %s) | DHCP(:67 %s .100..107) | Telnet(:23 %s) | DNS(:53 %s) | UDP(:37541)\n",
	       g_httpd_enabled ? "ON" : "off", g_dhcpd_enabled ? "ON" : "off",
	       g_telnetd_enabled ? "ON" : "off", g_dnsd_enabled ? "ON" : "off");
	return 0;
}

noinline void zwrt_bg_quiesce_for_linux(void)
{
	g_bg_running = g_upload_active = g_bg_led_on = false;
	g_zwrt_cli_idle = false;
}

static noinline void zwrt_bg_stop(void)
{
	close_slots_by_port(0);
	zwrt_bg_quiesce_for_linux();
	zx_board_led_set_role(ZX_LED_WPS, false);
	zwrt_set_los_failsafe_led(false);
	eth_halt();
}

/* Non-blocking background service pump invoked while foreground TTL CLI waits for keystrokes */
noinline void zwrt_bg_idle_poll(void)
{
	const u8 *ipb = (const u8 *)&g_our_ip_be;
	int budget, i;
	ulong now;

	if (!g_bg_running || g_bg_poll_busy)
		return;
	g_bg_poll_busy = true;

	if (!g_net_dev || !eth_is_active(g_net_dev)) {
		if (zwrt_bg_ensure_eth(false)) {
			g_bg_running = g_bg_poll_busy = false;
			return;
		}
	}

	for (budget = 64; budget > 0; budget--) {
		uchar *pkt = NULL;
		int plen = eth_get_ops(g_net_dev)->recv(g_net_dev, 0, &pkt);

		if (plen <= 0)
			break;
		if (plen > 14 && pkt) {
			uchar *fp = pkt;
			u32 flen = (u32)plen;
			u16 eth_type = ((u16)fp[12] << 8) | fp[13];

			if (eth_type == 0x8100U && flen >= 18U &&
			    ((((u16)fp[14] << 8) | fp[15]) & 0x0fffU) == 0U) {
				memmove(fp + 4, fp, 12);
				fp += 4;
				flen -= 4U;
				eth_type = ((u16)fp[12] << 8) | fp[13];
			}
			if (eth_type == 0x0806) {
				handle_arp_rx(fp, flen);
			} else if (eth_type == 0x0800 && flen >= 34U && (fp[14] >> 4) == 4) {
				u32 ihl = (u32)(fp[14] & 0x0f) * 4U;
				u32 tot = ((u32)fp[16] << 8) | fp[17];
				u8 proto = fp[23];
				u32 dst_ip;

				memcpy(&dst_ip, fp + 30, 4);
				if (ihl >= 20U && tot >= ihl && 14U + tot <= flen) {
					bool is_bcast = (dst_ip == 0xffffffffU ||
							 (fp[30] == ipb[0] && fp[31] == ipb[1] &&
							  fp[32] == ipb[2] && fp[33] == 255U));
					if (proto == 17 && tot >= ihl + 8U) {
						const u8 *uh = fp + 14 + ihl;
						u16 sport = ((u16)uh[0] << 8) | uh[1];
						u16 dport = ((u16)uh[2] << 8) | uh[3];
						u32 uh_len = ((u32)uh[4] << 8) | uh[5];
						u32 ulen = (uh_len >= 8U && uh_len <= tot - ihl) ?
							   uh_len : (tot - ihl);
						if (dport == 67U && sport == 68U)
							handle_dhcp_rx(fp + 6, uh, ulen);
						else if (dport == ZX_DNS_PORT && dst_ip == g_our_ip_be)
							handle_dns_rx(fp, ihl, uh, ulen);
						else if (dport == ZX_NET_ABORT_LISTEN_PORT &&
							 (is_bcast || dst_ip == g_our_ip_be) && bg_abort_enabled())
							handle_net_abort_rx(fp, uh, ulen);
					} else if (proto == 1 && dst_ip == g_our_ip_be) {
						handle_icmp_rx(fp, ihl, tot - ihl);
					} else if (proto == 6 && dst_ip == g_our_ip_be) {
						handle_tcp_rx(fp, ihl, tot - ihl);
					}
				}
			}
		}
		if (eth_get_ops(g_net_dev)->free_pkt)
			eth_get_ops(g_net_dev)->free_pkt(g_net_dev, pkt, plen);
	}

	now = get_timer(0);

	for (i = 0; i < TCP_MAX_SLOTS; i++) {
		struct tcp_slot *s = &g_slots[i];
		ulong idle_lim;

		if (s->state == TCP_CLOSED)
			continue;
		if (s->ack_pending && (now - s->last_rx_ms) > 10) {
			tcp_slot_ctl(s, s->snd_nxt, TCP_ACK);
			s->ack_pending = 0;
		}
		if (s->tx_total > 0 && (now - s->last_tx_ms) > 250) {
			if (s->tx_acked < s->tx_total) {
				s->tx_sent = s->tx_acked;
				s->snd_nxt = s->snd_una;
				if (s->state == TCP_FIN_WAIT)
					s->state = TCP_ESTABLISHED;
				tcp_pump_tx(s);
			} else if (s->state == TCP_FIN_WAIT && s->snd_una != s->snd_nxt) {
				tcp_slot_ctl(s, s->snd_una, TCP_FIN | TCP_ACK);
				s->last_tx_ms = now;
			}
		}
		idle_lim = (s->local_port == ZX_TELNET_PORT) ? 300000UL :
			   (s->is_nand_stream ? 180000UL :
			   ((s->is_upload || s->tx_total) ? 45000UL : 15000UL));
		if ((now - s->last_rx_ms) > idle_lim)
			tcp_close_slot(s, "idle_timeout");
	}

	if ((now - g_bg_last_wdt_ms) >= 250) {
		zx_wdt_pet_all();
		if (!g_upload_active && !g_flash_job.active) {
			u32 cur_m;
			zx_eth_poll_link_changes();
			cur_m = zx_eth_get_active_mask();
			if (cur_m & ~g_bg_prev_link_mask)
				send_garp();
			g_bg_prev_link_mask = cur_m;
		}
		g_bg_last_wdt_ms = now;
	}

	if ((now - g_bg_last_led_ms) >= ((g_upload_active || g_flash_job.active) ? 100UL : 500UL)) {
		g_bg_led_on = !g_bg_led_on;
		zx_board_led_set_role(ZX_LED_WPS, g_bg_led_on);
		zx_board_led_set_role(ZX_LED_LOS, g_bg_led_on);
		g_bg_last_led_ms = now;
	}

#if !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION)
	if (g_flash_job.active) {
		flash_job_tick();
		g_bg_poll_busy = false;
		return;
	}
#endif

	if ((g_defer_boot_flash && now >= g_defer_boot_flash_ms) ||
	    (g_defer_boot_ram && now >= g_defer_boot_ram_ms)) {
		bool is_fl = g_defer_boot_flash;
		g_defer_boot_flash = g_defer_boot_ram = false;
		zx_board_led_set_role(ZX_LED_WPS, false);
		zwrt_set_los_failsafe_led(false);
		printf("\nhttpd: %s Direct-Boot!\n", is_fl ? "Flash" : "RAM");
		if (is_fl)
			(void)zwrt_boot_flash_now();
		else
			(void)zwrt_boot_ram_image((const u8 *)ZWRT_UPLOAD_BUF_ADDR, g_up.size,
						  !IS_ENABLED(CONFIG_ZWRT_PROBE_EDITION));
		if (!zwrt_bg_ensure_eth(false))
			g_bg_running = true;
		printf("httpd: boot err; bg restored\n" BOARD_PROMPT);
	}
	if (g_defer_phy_reset && now >= g_defer_phy_reset_ms) {
		u32 m;
		g_defer_phy_reset = false;
		zx_eth_reset_phys(false);
		m = zx_eth_get_active_mask();
		g_bg_prev_link_mask = m;
		if (m)
			send_garp();
		oplog_add("NET", "PHY reset done (mask=0x%x)", m);
		printf("\nhttpd: PHY reset done (mask=0x%x)\n" BOARD_PROMPT, m);
	}
	if (g_defer_ip_switch && now >= g_defer_ip_ms) {
		g_defer_ip_switch = false;
		g_our_ip_be = g_defer_new_ip_be;
		(void)zwrt_bg_ensure_eth(true);
		printf("\nhttpd: IP -> %u.%u.%u.%u\n" BOARD_PROMPT, ipb[0], ipb[1], ipb[2], ipb[3]);
	}
	if (g_defer_reboot && now >= g_defer_reboot_ms) {
		zx_board_led_set_role(ZX_LED_WPS, false);
		zwrt_set_los_failsafe_led(false);
		udelay(50000);
		do_reset(NULL, 0, 0, NULL);
	}

	g_bg_poll_busy = false;
}

static int do_httpd(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	bool is_svc = (argc >= 1 && argv[0][0] == 'z');

	(void)cmdtp;
	(void)flag;
	if (argc < 2) {
		if (is_svc) {
			zwrt_print_svc_status();
			return CMD_RET_SUCCESS;
		}
		g_httpd_enabled = true;
		return zwrt_bg_start() ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
	}
	if (!strcasecmp(argv[1], "status")) {
		zwrt_print_svc_status();
		return CMD_RET_SUCCESS;
	}
	if (!strcasecmp(argv[1], "start") || !strcasecmp(argv[1], "on")) {
		if (!is_svc)
			g_httpd_enabled = true;
		return zwrt_bg_start() ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
	}
	if (!strcasecmp(argv[1], "stop") || !strcasecmp(argv[1], "off")) {
		zwrt_bg_stop();
		zwrt_print_svc_status();
		return CMD_RET_SUCCESS;
	}
	if (argc >= 3) {
		const char *svc = argv[1], *v = argv[2];
		bool en = (!strcasecmp(v, "on") || v[0] == '1' || !strcasecmp(v, "start"));
		bool off = (!strcasecmp(v, "off") || v[0] == '0' || !strcasecmp(v, "stop"));

		if (!en && !off)
			return CMD_RET_USAGE;
		if (!strncasecmp(svc, "http", 4) || !strcasecmp(svc, "web")) {
			g_httpd_enabled = en;
			if (!en)
				close_slots_by_port(HTTP_PORT);
		} else if (!strncasecmp(svc, "dhcp", 4)) {
			g_dhcpd_enabled = en;
		} else if (!strncasecmp(svc, "telnet", 6)) {
			g_telnetd_enabled = en;
			if (!en)
				close_slots_by_port(ZX_TELNET_PORT);
		} else if (!strncasecmp(svc, "dns", 3)) {
			g_dnsd_enabled = en;
		} else if (!strcasecmp(svc, "abort") || !strcasecmp(svc, "udp")) {
			env_set("disable_net_abort", en ? NULL : "1");
		} else if (!strcasecmp(svc, "lan1")) {
			zx279201_lan1_set_enabled(en);
			zx_eth_poll_link_changes();
		} else if (!strcasecmp(svc, "all")) {
			g_httpd_enabled = g_dhcpd_enabled = g_telnetd_enabled = g_dnsd_enabled = en;
			env_set("disable_net_abort", en ? NULL : "1");
			if (!en) {
				zwrt_bg_stop();
				zwrt_print_svc_status();
				return CMD_RET_SUCCESS;
			}
		} else {
			return CMD_RET_USAGE;
		}
		if (en && !g_bg_running && zwrt_bg_start())
			return CMD_RET_FAILURE;
		zwrt_print_svc_status();
		return CMD_RET_SUCCESS;
	}
	return CMD_RET_USAGE;
}

U_BOOT_CMD(httpd, 3, 0, do_httpd,
	   "bg Failsafe services",
	   "[start|stop|status|<svc> <on|off>]");

U_BOOT_CMD(zwrtsvc, 3, 0, do_httpd,
	   "bg service switch",
	   "[status|start|stop|<svc> <on|off>]");
