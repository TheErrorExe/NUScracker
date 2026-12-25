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

#include <ogc/es.h>
#include <ogc/conf.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ctype.h>
#include "inst.h"
#include "nus.h"
#include "fsutil.h"
#include "config.h"
#include "ui.h"
#include "log.h"
#include "iospatch.h"

#define BLOCK 0x8000

static char g_err[240] = "";
static bool g_sig_ok = false;
static int g_ios = 0;
const char *inst_error(void) { return g_err; }
static int fail(int code, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(g_err, sizeof(g_err), fmt, ap);
	va_end(ap);
	LOG("error %d: %s", code, g_err);
	return code ? code : -1;
}

static bool ios_is_stub(int ios)
{
	u32 sz = 0;
	u64 tid = 0x0000000100000000ULL | (u32)ios;
	if (ES_GetTMDViewSize(tid, &sz) < 0 || !sz) return true;
	tmd_view *v = (tmd_view *)abuf(sz);
	if (!v) return true;
	bool stub = true;
	if (ES_GetTMDView(tid, v, sz) >= 0) {
		u8 ver = (u8)v->title_version;
		if (ios == 249 || ios == 250) stub = ver < 18;
		else stub = (ver == 0 && v->num_contents == 3);
	}
	free(v);
	return stub;
}

void inst_select_ios(void)
{
	if (AHBPROT_DISABLED) { g_ios = IOS_GetVersion(); return; }
	static const int cand[] = { 249, 36 };
	for (unsigned i = 0; i < sizeof(cand) / sizeof(cand[0]); i++) {
		if (ios_is_stub(cand[i])) continue;
		if (IOS_ReloadIOS(cand[i]) >= 0) break;
	}
	g_ios = IOS_GetVersion();
	LOG("running on IOS%d", g_ios);
}

bool inst_sig_ok(void) { return g_sig_ok; }
int inst_ios(void) { return g_ios; }

bool inst_apply_iospatches(void)
{
	g_ios = IOS_GetVersion();
	if (!AHBPROT_DISABLED) {
		LOG("AHBPROT still enabled, IOS patches not applied!!");
		g_sig_ok = (g_ios == 36 || g_ios == 249 || g_ios == 250);
		return false;
	}
	u32 r = IOSPATCH_Apply();
	LOG("IOSPATCH_Apply -> %u (signature patches: %u)", r, IOSPATCH_SigPatched);
	g_sig_ok = IOSPATCH_SigPatched > 0;
	return r > 0;
}

bool inst_is_blocked(u64 tid, const char **why)
{
	u32 hi = (u32)(tid >> 32), lo = (u32)tid;
	if ((hi == 0x00000001 || hi == 0x00000007) && lo <= 0x00000101) {
		*why = "This title is blocked in NUScracker because modifying them can brick the console!";
		return true;
	}
	return false;
}

static int console_region(void)
{
	switch (CONF_GetRegion()) {
	case CONF_REGION_JP: return REG_JP;
	case CONF_REGION_US: return REG_US;
	case CONF_REGION_EU: return REG_EU;
	case CONF_REGION_KR: return REG_KR;
	default: return REG_ALL;
	}
}

bool inst_region_allowed(int tr, const char **why)
{
	if (tr == REG_ALL || tr == console_region() || g_cfg.region_bypass) return true;
	*why = "Region mismatch: this title doesn't have the same region as your console. Enable \"Region bypass\" in Options to bypass this warning.";
	return false;
}

static const char *sig_hint(void)
{
	static char b[200];
	snprintf(b, sizeof(b), " (signature not accepted because \"no trucha bug\": running on IOS%d without signature patch. Start from a Homebrew Channel with AHBPROT (shoudl be your normal Homebrew Channel), or use IOS36/249)", g_ios);
	return b;
}

static const char *es_hint(int r)
{
	switch (r) {
	case -1017: return " (signature check failed because IOS patches (AHBPROT/fakesign) are needed for this ticket/TMD)";
	case -1022: return " (content hash mismatch because the downloaded data is corrupt or does not match the TMD)";
	case -2011: return sig_hint();
	case -1035: return " (a newer version of this title is already installed)";
	default: return "";
	}
}


typedef struct { u64 tid; u16 ncont; char (*paths)[192]; } ContentSet;

static bool prog_cb(u64 d, u64 t, void *ctx) { return ui_progress((const char *)ctx, d, t); }

static int es_install_title(const u8 *tik, const u8 *tmd, u32 tmdl, const u8 *certs, u32 certl, char (*paths)[192])
{
	int r;
	u64 tid = tmd_tid(tmd);
	int n = tmd_ncontents(tmd);

	if (tik) {
		ui_step(C_TEXT, "Installing ticket...");
		r = ES_AddTicket((const signed_blob *)tik, TIK_SIZE, (const signed_blob *)certs, certl, NULL, 0);
		if (r < 0) return fail(r, "ES_AddTicket failed: %d%s", r, es_hint(r));
	}

	ui_step(C_TEXT, "Installing title (%d contents)...", n);
	r = ES_AddTitleStart((const signed_blob *)tmd, tmdl, (const signed_blob *)certs, certl, NULL, 0);
	if (r < 0) return fail(r, "ES_AddTitleStart failed: %d%s", r, es_hint(r));

	u8 *buf = abuf(BLOCK);
	if (!buf) { ES_AddTitleCancel(); return fail(-21, "out of memory"); }

	for (int i = 0; i < n; i++) {
		u32 cid = tmd_cid(tmd, i);
		u64 size = tmd_csize(tmd, i);
		u64 total = ROUNDUP(size, 64);
		char label[64];
		snprintf(label, sizeof(label), "Installing content %d/%d (%08X)", i + 1, n, (unsigned)cid);

		FILE *f = fopen(paths[i], "rb");
		if (!f) { free(buf); ES_AddTitleCancel(); return fail(-40, "cannot open %s", paths[i]); }

		s32 cfd = ES_AddContentStart(tid, cid);
		if (cfd < 0) { fclose(f); free(buf); ES_AddTitleCancel(); return fail(cfd, "ES_AddContentStart failed: %d%s", cfd, es_hint(cfd)); }

		u64 done = 0;
		ui_progress(label, 0, total);
		while (done < total) {
			u32 chunk = (total - done > BLOCK) ? BLOCK : (u32)(total - done);
			memset(buf, 0, chunk);
			size_t got = fread(buf, 1, chunk, f);
			(void)got;
			r = ES_AddContentData(cfd, buf, chunk);
			if (r < 0) {
				fclose(f); free(buf);
				ES_AddContentFinish(cfd);
				ES_AddTitleCancel();
				return fail(r, "ES_AddContentData failed (content %08X): %d%s", (unsigned)cid, r, es_hint(r));
			}
			done += chunk;
			ui_progress(label, done, total);
		}
		fclose(f);
		r = ES_AddContentFinish(cfd);
		if (r < 0) { free(buf); ES_AddTitleCancel(); return fail(r, "ES_AddContentFinish failed (content %08X): %d%s", (unsigned)cid, r, es_hint(r)); }
	}
	free(buf);

	ui_step(C_TEXT, "Finishing installation...");
	r = ES_AddTitleFinish();
	if (r < 0) { ES_AddTitleCancel(); return fail(r, "ES_AddTitleFinish failed: %d%s", r, es_hint(r)); }
	return 0;
}


static void pad64(FILE *f, u32 written)
{
	static const u8 z[64] = { 0 };
	u32 p = ROUNDUP(written, 64) - written;
	if (p) fwrite(z, 1, p, f);
}

static void safe_name(const char *in, char *out, size_t n)
{
	size_t j = 0;
	for (; *in && j + 1 < n; in++)
		out[j++] = (isalnum((unsigned char)*in) || *in == '-' || *in == '_') ? *in : '_';
	out[j] = 0;
}

static int build_wad(const u8 *tik, const u8 *tmd, u32 tmdl, const u8 *certs, u32 certl,
                     char (*paths)[192], const char *outpath)
{
	int n = tmd_ncontents(tmd);
	u32 datalen = 0;
	for (int i = 0; i < n; i++) datalen += ROUNDUP((u32)tmd_csize(tmd, i), 64);

	FILE *f = fopen(outpath, "wb");
	if (!f) return fail(-41, "cannot create %s", outpath);

	u8 hdr[0x20];
	memset(hdr, 0, sizeof(hdr));
	wbe32(hdr + 0x00, 0x20);
	wbe16(hdr + 0x04, 0x4973);
	wbe16(hdr + 0x06, 0);
	wbe32(hdr + 0x08, certl);
	wbe32(hdr + 0x0C, 0);
	wbe32(hdr + 0x10, TIK_SIZE);
	wbe32(hdr + 0x14, tmdl);
	wbe32(hdr + 0x18, datalen);
	wbe32(hdr + 0x1C, 0);
	fwrite(hdr, 1, sizeof(hdr), f);
	pad64(f, sizeof(hdr));
	fwrite(certs, 1, certl, f); pad64(f, certl);
	fwrite(tik, 1, TIK_SIZE, f); pad64(f, TIK_SIZE);
	fwrite(tmd, 1, tmdl, f);     pad64(f, tmdl);

	u8 *buf = malloc(BLOCK);
	if (!buf) { fclose(f); return fail(-21, "out of memory"); }
	for (int i = 0; i < n; i++) {
		u32 size = (u32)tmd_csize(tmd, i);
		u32 total = ROUNDUP(size, 64);
		FILE *in = fopen(paths[i], "rb");
		if (!in) { free(buf); fclose(f); remove(outpath); return fail(-40, "cannot open %s", paths[i]); }
		u32 done = 0;
		char label[64];
		snprintf(label, sizeof(label), "Writing WAD: content %d/%d", i + 1, n);
		while (done < total) {
			u32 chunk = (total - done > BLOCK) ? BLOCK : total - done;
			memset(buf, 0, chunk);
			fread(buf, 1, chunk, in);
			if (fwrite(buf, 1, chunk, f) != chunk) {
				fclose(in); free(buf); fclose(f); remove(outpath);
				return fail(-8, "write error while building WAD (disk full??!?!?!?)");
			}
			done += chunk;
			ui_progress(label, done, total);
		}
		fclose(in);
	}
	free(buf);
	fclose(f);
	return 0;
}


static void content_name_variants(const char *dir, u32 cid, int v, char *out, size_t n)
{
	switch (v) {
	case 0: snprintf(out, n, "%s/%08x.app", dir, (unsigned)cid); break;
	case 1: snprintf(out, n, "%s/%08X.app", dir, (unsigned)cid); break;
	case 2: snprintf(out, n, "%s/%08X", dir, (unsigned)cid); break;
	default: snprintf(out, n, "%s/%08x", dir, (unsigned)cid); break;
	}
}

static int resolve_paths(const u8 *tmd, const char *dir, char (*paths)[192])
{
	int n = tmd_ncontents(tmd);
	for (int i = 0; i < n; i++) {
		bool found = false;
		for (int v = 0; v < 4 && !found; v++) {
			content_name_variants(dir, tmd_cid(tmd, i), v, paths[i], 192);
			found = fs_exists(paths[i]);
		}
		if (!found) return fail(-42, "content %08X.app is missing in %s", (unsigned)tmd_cid(tmd, i), dir);
		long sz = fs_size(paths[i]);
		if (sz < (long)tmd_csize(tmd, i)) return fail(-43, "content %08X.app is too small (%ld < %u bytes)", (unsigned)tmd_cid(tmd, i), sz, (unsigned)tmd_csize(tmd, i));
	}
	return 0;
}

static void rm_contents(const u8 *tmd, const char *dir)
{
	char p[192];
	for (int i = 0; i < tmd_ncontents(tmd); i++)
		for (int v = 0; v < 4; v++) { content_name_variants(dir, tmd_cid(tmd, i), v, p, sizeof(p)); remove(p); }
	rmdir(dir);
}


int flow_nus_title(const TitleEntry *t, FlowMode mode, bool also_wad)
{
	const char *why = NULL;
	u8 *tmd = NULL, *tik = NULL, *certs = NULL;
	char (*paths)[192] = NULL;
	u32 tmdl = 0, certl = 0;
	int r = 0;
	char tids[17], src[64] = "";
	tid_str(t->tid, tids);

	const char *what = mode == MODE_TICKET_ONLY ? "Ticket" : mode == MODE_WAD_ONLY ? "WAD" : "Install";
	char sub[100];
	snprintf(sub, sizeof(sub), "%s: %s", what, t->name);
	ui_begin(sub);

	if (inst_is_blocked(t->tid, &why)) return fail(-50, "%s", why);
	if (mode != MODE_WAD_ONLY && !inst_region_allowed(t->region, &why)) return fail(-51, "%s", why);

	ui_step(C_TEXT, "Title %s  (%s, v%d)", tids, region_tag(t->region), t->version);
	ui_step(C_TEXT, "Connecting to network...");
	if (!net_ensure()) return fail(-60, "%s", net_error());

	if (mode != MODE_TICKET_ONLY) {
		ui_step(C_TEXT, "Downloading TMD...");
		r = nus_get_tmd(t->tid, -1, &tmd, &tmdl);
		if (r < 0) return fail(r, "%s", nus_last_error());
		if (tmd_tid(tmd) != t->tid) { free(tmd); return fail(-52, "server returned a TMD for a different title"); }
		ui_step(C_GOOD, "TMD OK: version %u, %u contents", tmd_version(tmd), tmd_ncontents(tmd));
	}

	ui_step(C_TEXT, "Looking for a ticket...");
	r = ticket_find(t->tid, &tik, src, sizeof(src));
	if (r < 0) { free(tmd); return fail(r, "%s", nus_last_error()); }
	ui_step(C_GOOD, "Ticket found: %s", src);

	ui_step(C_TEXT, "Getting certificate chain...");
	r = nus_get_certs(&certs, &certl);
	if (r < 0) { free(tmd); free(tik); return fail(r, "%s", nus_last_error()); }

	if (mode == MODE_TICKET_ONLY) {
		ui_step(C_TEXT, "Installing ticket...");
		r = ES_AddTicket((const signed_blob *)tik, TIK_SIZE, (const signed_blob *)certs, certl, NULL, 0);
		free(tik); free(certs);
		if (r < 0) return fail(r, "ES_AddTicket failed: %d%s", r, es_hint(r));
		return 0;
	}

	char dir[300];
	snprintf(dir, sizeof(dir), "%s/tmp/%s", g_base, tids);
	fs_mkdirs(dir);
	int n = tmd_ncontents(tmd);
	paths = malloc(sizeof(*paths) * n);
	if (!paths) { r = fail(-21, "out of memory"); goto out; }

	for (int i = 0; i < n; i++) {
		u32 cid = tmd_cid(tmd, i);
		snprintf(paths[i], 192, "%.150s/%08x.app", dir, (unsigned)cid);
		long have = fs_size(paths[i]);
		if (have >= (long)tmd_csize(tmd, i)) {
			ui_step(C_DIM, "Content %d/%d already downloaded, skipping", i + 1, n);
			continue;
		}
		char label[64];
		snprintf(label, sizeof(label), "Downloading content %d/%d (%08X)", i + 1, n, (unsigned)cid);
		ui_progress_reset();
		r = nus_get_content(t->tid, cid, paths[i], prog_cb, label);
		if (r < 0) { r = fail(r, "%s", nus_last_error()); goto out; }
		if (fs_size(paths[i]) < (long)tmd_csize(tmd, i)) { r = fail(-44, "content %08X is shorter than the TMD says", (unsigned)cid); goto out; }
	}
	ui_step(C_GOOD, "All %d contents downloaded", n);

	if (mode == MODE_WAD_ONLY || also_wad) {
		char nm[72], wp[256];
		safe_name(t->name, nm, sizeof(nm));
		snprintf(wp, sizeof(wp), "%s/wad/%s_%s_v%u.wad", g_base, nm, tids, tmd_version(tmd));
		ui_step(C_TEXT, "Building WAD...");
		r = build_wad(tik, tmd, tmdl, certs, certl, paths, wp);
		if (r < 0) goto out;
		ui_step(C_GOOD, "WAD saved: wad/%s_%s_v%u.wad", nm, tids, tmd_version(tmd));
	}

	if (mode == MODE_INSTALL) {
		r = es_install_title(tik, tmd, tmdl, certs, certl, paths);
		if (r < 0) goto out;
		ui_step(C_GOOD, "Installation finished");
	}
	rm_contents(tmd, dir);

out:
	free(paths);
	free(tmd); free(tik); free(certs);
	return r;
}


static bool has_ext(const char *name, const char *ext)
{
	size_t a = strlen(name), b = strlen(ext);
	return a >= b && !strcasecmp(name + a - b, ext);
}

static bool find_in_dir(const char *dir, bool (*match)(const char *), char *out, size_t n)
{
	DIR *d = opendir(dir);
	if (!d) return false;
	struct dirent *e;
	bool found = false;
	while ((e = readdir(d))) {
		if (match(e->d_name)) { snprintf(out, n, "%s/%s", dir, e->d_name); found = true; break; }
	}
	closedir(d);
	return found;
}

static bool m_tmd(const char *n) { return !strcasecmp(n, "tmd") || has_ext(n, ".tmd") || !strncasecmp(n, "tmd.", 4); }
static bool m_tik(const char *n) { return !strcasecmp(n, "cetk") || has_ext(n, ".tik") || has_ext(n, ".tick") || !strcasecmp(n, "ticket"); }

int flow_local_title(const char *dir)
{
	char tmdp[256], tikp[256], src[64] = "";
	u8 *tmd = NULL, *tik = NULL, *certs = NULL, *raw = NULL;
	u32 rl = 0, tmdl = 0, certl = 0;
	char (*paths)[192] = NULL;
	int r = 0;
	const char *why = NULL;

	ui_begin("Install local content");
	ui_step(C_TEXT, "Folder: %s", dir);

	if (!find_in_dir(dir, m_tmd, tmdp, sizeof(tmdp))) return fail(-45, "no TMD found in folder");
	raw = fs_readfile(tmdp, &rl);
	if (!raw) return fail(-46, "cannot read %s", tmdp);
	tmdl = tmd_size_from(raw, rl);
	if (!tmdl) { free(raw); return fail(-47, "%s is not a valid TMD", tmdp); }
	tmd = abuf(tmdl);
	if (!tmd) { free(raw); return fail(-21, "out of memory"); }
	memcpy(tmd, raw, tmdl);
	free(raw);

	u64 tid = tmd_tid(tmd);
	char tids[17];
	tid_str(tid, tids);
	const TitleEntry *known = titledb_find(tid);
	ui_step(C_GOOD, "TMD: %s v%u, %u contents%s%s", tids, tmd_version(tmd), tmd_ncontents(tmd), known ? " - " : "", known ? known->name : "");

	if (inst_is_blocked(tid, &why)) { free(tmd); return fail(-50, "%s", why); }
	int reg = (tmd_region(tmd) == 0) ? REG_JP : (tmd_region(tmd) == 1) ? REG_US : (tmd_region(tmd) == 2) ? REG_EU :
	          (tmd_region(tmd) == 4) ? REG_KR : REG_ALL;
	if (!inst_region_allowed(reg, &why)) { free(tmd); return fail(-51, "%s", why); }

	if (find_in_dir(dir, m_tik, tikp, sizeof(tikp)) && ticket_load_file(tikp, tid, &tik) == 0) {
		snprintf(src, sizeof(src), "folder (%s)", strrchr(tikp, '/') + 1);
	} else {
		ui_step(C_TEXT, "No usable ticket in folder, searching...");
		r = ticket_find(tid, &tik, src, sizeof(src));
		if (r < 0) { free(tmd); return fail(r, "%s", nus_last_error()); }
	}
	ui_step(C_GOOD, "Ticket: %s", src);

	r = nus_get_certs(&certs, &certl);
	if (r < 0) { free(tmd); free(tik); return fail(r, "%s", nus_last_error()); }

	int n = tmd_ncontents(tmd);
	paths = malloc(sizeof(*paths) * n);
	if (!paths) { r = fail(-21, "out of memory"); goto out; }
	r = resolve_paths(tmd, dir, paths);
	if (r < 0) goto out;
	ui_step(C_GOOD, "All content files found");

	r = es_install_title(tik, tmd, tmdl, certs, certl, paths);
	if (r == 0) ui_step(C_GOOD, "Installation finished");
out:
	free(paths);
	free(tmd); free(tik); free(certs);
	return r;
}


int flow_ticket_file(const char *path)
{
	u8 *tik = NULL, *certs = NULL;
	u32 certl = 0;
	ui_begin("Install ticket");
	ui_step(C_TEXT, "File: %s", path);
	int r = ticket_load_file(path, 0, &tik);
	if (r < 0) return fail(r, "%s", nus_last_error()[0] ? nus_last_error() : "cannot read ticket file");
	u64 tid = tik_tid(tik);
	char t[17];
	tid_str(tid, t);
	const char *why;
	if (inst_is_blocked(tid, &why)) { free(tik); return fail(-50, "%s", why); }
	ui_step(C_GOOD, "Ticket is for title %s", t);
	r = nus_get_certs(&certs, &certl);
	if (r < 0) { free(tik); return fail(r, "%s", nus_last_error()); }
	ui_step(C_TEXT, "Installing ticket...");
	r = ES_AddTicket((const signed_blob *)tik, TIK_SIZE, (const signed_blob *)certs, certl, NULL, 0);
	free(tik); free(certs);
	if (r < 0) return fail(r, "ES_AddTicket failed: %d%s", r, es_hint(r));
	return 0;
}


static int cmp_u64(const void *a, const void *b)
{
	u64 x = *(const u64 *)a, y = *(const u64 *)b;
	return x < y ? -1 : x > y;
}

int inst_list_installed(u64 **out)
{
	u32 cnt = 0;
	if (ES_GetNumTitles(&cnt) < 0 || cnt == 0) return 0;
	u64 *all = (u64 *)abuf(cnt * sizeof(u64));
	if (!all) return 0;
	if (ES_GetTitles(all, cnt) < 0) { free(all); return 0; }
	u64 *res = malloc(cnt * sizeof(u64));
	int n = 0;
	for (u32 i = 0; i < cnt && res; i++) {
		u32 hi = (u32)(all[i] >> 32);
		if (hi == 0x00010001 || hi == 0x00010004 || hi == 0x00010005) res[n++] = all[i];
	}
	free(all);
	if (res) qsort(res, n, sizeof(u64), cmp_u64);
	*out = res;
	return n;
}

int flow_uninstall(u64 tid, bool delete_ticket)
{
	const char *why;
	ui_begin("Uninstall");
	if (inst_is_blocked(tid, &why)) return fail(-50, "%s", why);
	char t[17];
	tid_str(tid, t);
	ui_step(C_TEXT, "Title %s", t);

	int r;
	if (delete_ticket) {
		u32 vc = 0;
		ui_step(C_TEXT, "Deleting tickets...");
		r = ES_GetNumTicketViews(tid, &vc);
		if (r >= 0 && vc) {
			tikview *views = (tikview *)abuf(vc * sizeof(tikview));
			if (views && ES_GetTicketViews(tid, views, vc) >= 0) {
				for (u32 i = 0; i < vc; i++) {
					static tikview v ATTRIBUTE_ALIGN(32);
					memcpy(&v, &views[i], sizeof(tikview));
					ES_DeleteTicket(&v);
				}
			}
			free(views);
		}
	}
	ui_step(C_TEXT, "Deleting title contents...");
	r = ES_DeleteTitleContent(tid);
	if (r < 0) LOG("ES_DeleteTitleContent: %d", r);
	ui_step(C_TEXT, "Deleting title...");
	r = ES_DeleteTitle(tid);
	if (r < 0) return fail(r, "ES_DeleteTitle failed: %d", r);
	return 0;
}
