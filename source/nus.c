/*
 * NUScracker - A homebrew app for downloading content from NUS
 * Copyright (C) 2026  TheErrorExe
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <ogc/isfs.h>
#include <ctype.h>
#include "nus.h"
#include "config.h"
#include "fsutil.h"
#include "log.h"

static char g_err[200] = "";
const char *nus_last_error(void) { return g_err; }
static void seterr(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(g_err, sizeof(g_err), fmt, ap);
	va_end(ap);
	LOG("nus: %s", g_err);
}

void tid_str(u64 tid, char *out)
{
	sprintf(out, "%08X%08X", (unsigned)(tid >> 32), (unsigned)tid);
}

static void make_url(char *out, size_t n, u64 tid, const char *leaf)
{
	char t[17];
	tid_str(tid, t);
	snprintf(out, n, "%s%s/%s", g_cfg.nus_url, t, leaf);
}

static u8 *dup_aligned(const u8 *src, u32 len)
{
	u8 *p = abuf(len);
	if (p) memcpy(p, src, len);
	return p;
}

int nus_get_tmd(u64 tid, int version, u8 **tmd, u32 *len)
{
	char leaf[24], url[300];
	if (version >= 0) snprintf(leaf, sizeof(leaf), "tmd.%d", version);
	else strcpy(leaf, "tmd");
	make_url(url, sizeof(url), tid, leaf);
	u8 *raw = NULL;
	u32 rl = 0;
	int r = http_get_mem(url, &raw, &rl, NULL, NULL);
	if (r < 0) { seterr("TMD download failed: %s", net_error()); return r; }
	u32 sz = tmd_size_from(raw, rl);
	if (!sz) { free(raw); seterr("server returned an invalid TMD"); return -20; }
	*tmd = dup_aligned(raw, sz);
	*len = sz;
	free(raw);
	return *tmd ? 0 : -21;
}

int nus_get_cetk(u64 tid, u8 **tik)
{
	char url[300];
	make_url(url, sizeof(url), tid, "cetk");
	u8 *raw = NULL;
	u32 rl = 0;
	int r = http_get_mem(url, &raw, &rl, NULL, NULL);
	if (r < 0) return r;
	if (!tik_valid(raw, rl)) { free(raw); return -22; }
	*tik = dup_aligned(raw, TIK_SIZE);
	free(raw);
	return *tik ? 0 : -21;
}

static int certs_from_nus(u8 *out)
{
	u8 *tmd = NULL, *cetk = NULL;
	u32 tl = 0, cl = 0;
	char url[300];
	// System Menu 4.3U (v513) TMD + cetk carry the CA / CP / XS certificates
	make_url(url, sizeof(url), 0x0000000100000002ULL, "tmd.513");
	int r = http_get_mem(url, &tmd, &tl, NULL, NULL);
	if (r < 0) return r;
	make_url(url, sizeof(url), 0x0000000100000002ULL, "cetk");
	r = http_get_mem(url, &cetk, &cl, NULL, NULL);
	if (r < 0) { free(tmd); return r; }
	if (tl < 0x328 + 0x300 || cl < TIK_SIZE + 0x300 + 0x400) { free(tmd); free(cetk); return -23; }
	memcpy(out, cetk + TIK_SIZE + 0x300, 0x400);
	memcpy(out + 0x400, tmd + 0x328, 0x300);
	memcpy(out + 0x700, cetk + TIK_SIZE, 0x300);
	free(tmd);
	free(cetk);
	return 0;
}

static int certs_from_nand(u8 *out)
{
	static u8 st[0x40] ATTRIBUTE_ALIGN(32);
	if (ISFS_Initialize() < 0) return -1;
	s32 fd = ISFS_Open("/sys/cert.sys", ISFS_OPEN_READ);
	if (fd < 0) return -1;
	(void)st;
	u8 *tmp = abuf(CERT_CHAIN_SIZE);
	s32 n = tmp ? ISFS_Read(fd, tmp, CERT_CHAIN_SIZE) : -1;
	ISFS_Close(fd);
	if (n == CERT_CHAIN_SIZE) memcpy(out, tmp, CERT_CHAIN_SIZE);
	free(tmp);
	return n == CERT_CHAIN_SIZE ? 0 : -1;
}

static bool certs_ok(const u8 *c)
{
	return be32(c) == 0x00010000 && be32(c + 0x400) == 0x00010001 && be32(c + 0x700) == 0x00010001
	    && !memcmp(c + 0x400 + 0x140, "Root-CA00000001", 15)
	    && !memcmp(c + 0x700 + 0x140, "Root-CA00000001", 15);
}

int nus_get_certs(u8 **certs, u32 *len)
{
	char path[160];
	fs_path(path, sizeof(path), "certs.bin");
	u8 *c = abuf(CERT_CHAIN_SIZE);
	if (!c) return -21;

	if (certs_from_nand(c) == 0) {
		LOG("using certificate chain from /sys/cert.sys");
		*certs = c; *len = CERT_CHAIN_SIZE; return 0;
	}

	if (fs_size(path) == CERT_CHAIN_SIZE) {
		FILE *f = fopen(path, "rb");
		if (f) {
			size_t n = fread(c, 1, CERT_CHAIN_SIZE, f);
			fclose(f);
			if (n == CERT_CHAIN_SIZE && certs_ok(c)) { *certs = c; *len = CERT_CHAIN_SIZE; return 0; }
			LOG("certs.bin is invalid, ignoring it");
		}
	}

	int r = certs_from_nus(c);
	if (r == 0 && certs_ok(c)) {
		fs_writefile(path, c, CERT_CHAIN_SIZE);
		LOG("certificate chain downloaded and cached");
		*certs = c; *len = CERT_CHAIN_SIZE; return 0;
	}
	LOG("cert download failed or invalid (%d)", r);
	free(c);
	seterr("could not obtain a valid certificate chain (/sys/cert.sys unreadable, NUS unavailable)");
	return -24;
}

int nus_get_content(u64 tid, u32 cid, const char *dest, net_progress_fn cb, void *ctx)
{
	char leaf[16], url[300];
	snprintf(leaf, sizeof(leaf), "%08X", (unsigned)cid);
	make_url(url, sizeof(url), tid, leaf);
	int r = http_get_file(url, dest, cb, ctx);
	if (r < 0) seterr("content %08X download failed: %s", (unsigned)cid, net_error());
	return r;
}

int ticket_load_file(const char *path, u64 expect_tid, u8 **tik)
{
	u32 sz = 0;
	u8 *raw = fs_readfile(path, &sz);
	if (!raw) return -1;
	if (!tik_valid(raw, sz)) { free(raw); seterr("%s is not a valid ticket", path); return -2; }
	if (expect_tid && tik_tid(raw) != expect_tid) { free(raw); seterr("%s is for a different title", path); return -3; }
	*tik = dup_aligned(raw, TIK_SIZE);
	free(raw);
	return *tik ? 0 : -21;
}

int ticket_find(u64 tid, u8 **tik, char *src, size_t srclen)
{
	char t[17], path[200];
	tid_str(tid, t);

	// only free titles have a cetk
	if (nus_get_cetk(tid, tik) == 0) {
		snprintf(src, srclen, "NUS");
		return 0;
	}
	LOG("no cetk on NUS for %s", t);

	char t_low[17];
	for (int i = 0; i < 16; i++) t_low[i] = tolower((unsigned char)t[i]);
	t_low[16] = 0;

	char s_up[9], s_low[9];
	snprintf(s_up, sizeof(s_up), "%08X", (unsigned)tid);
	snprintf(s_low, sizeof(s_low), "%08x", (unsigned)tid);

	const char *names[] = { t, t_low, s_low, s_up };
	static const char *exts[] = { ".tik", ".tick", "", "/cetk" };

	for (unsigned n = 0; n < sizeof(names) / sizeof(names[0]); n++) {
		for (unsigned e = 0; e < sizeof(exts) / sizeof(exts[0]); e++) {
			char rel[120];
			snprintf(rel, sizeof(rel), "tickets/%s%s", names[n], exts[e]);
			if (fs_find(rel, path, sizeof(path)) && ticket_load_file(path, tid, tik) == 0) {
				snprintf(src, srclen, "local file (%s)", rel);
				return 0;
			}
		}
	}

	if (g_cfg.ticket_server[0]) {
		char url[300];
		snprintf(url, sizeof(url), "%s/%s.tik", g_cfg.ticket_server, t);
		u8 *raw = NULL;
		u32 rl = 0;
		if (http_get_mem(url, &raw, &rl, NULL, NULL) == 0) {
			if (tik_valid(raw, rl) && tik_tid(raw) == tid) {
				*tik = dup_aligned(raw, TIK_SIZE);
				free(raw);
				if (*tik) {
					snprintf(src, srclen, "ticket server");
					char cp[200];
					snprintf(cp, sizeof(cp), "%s/tickets/%s.tik", g_base, t);
					fs_writefile(cp, *tik, TIK_SIZE);
					return 0;
				}
			}
			free(raw);
		}
	}
	seterr("No ticket found for %s. If you have the <TID>.tik file for this title, you can put it into the tickets folder.", t);
	return -30;
}
