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

#include <ctype.h>
#include "titledb.h"
#include "json.h"
#include "fsutil.h"
#include "log.h"
#include "net.h"
#include "ui.h"

static TitleEntry *g_list = NULL;
static int g_n = 0, g_cap = 0;
static char **g_cats = NULL;
static int g_ncats = 0;
static bool g_loaded = false;
static bool g_vwii = false;
static char g_err[256] = "";

const char *titledb_error(void) { return g_err; }
int titledb_count(void) { return g_n; }
const TitleEntry *titledb_get(int i) { return (i >= 0 && i < g_n) ? &g_list[i] : NULL; }
const char *titledb_category(int i) { return (i >= 0 && i < g_ncats) ? g_cats[i] : ""; }
bool titledb_is_vwii(void) { return g_vwii; }

static bool detect_vwii(void)
{
	return ((*(vu32 *)0xCD8005A0) >> 16) == 0xCAFE;
}

static int add_cat(const char *name)
{
	for (int i = 0; i < g_ncats; i++) if (!strcmp(g_cats[i], name)) return i;
	char **t = realloc(g_cats, sizeof(char *) * (g_ncats + 1));
	if (!t) return 0;
	g_cats = t;
	g_cats[g_ncats] = strdup(name);
	return g_ncats++;
}

static bool region_from_name(const char *k, int *reg, char *letter)
{
	if (!strcmp(k, "USA/NTSC")) { *reg = REG_US; *letter = 'E'; return true; }
	if (!strcmp(k, "Europe/PAL")) { *reg = REG_EU; *letter = 'P'; return true; }
	if (!strcmp(k, "Japan")) { *reg = REG_JP; *letter = 'J'; return true; }
	if (!strcmp(k, "Korea")) { *reg = REG_KR; *letter = 'K'; return true; }
	if (!strcmp(k, "World")) { *reg = REG_ALL; *letter = 'A'; return true; }
	return false;
}

static void push(const TitleEntry *e)
{
	if (g_n == g_cap) {
		int nc = g_cap ? g_cap * 2 : 512;
		TitleEntry *t = realloc(g_list, sizeof(TitleEntry) * nc);
		if (!t) return;
		g_list = t;
		g_cap = nc;
	}
	g_list[g_n++] = *e;
}

static u64 parse_tid(const char *s)
{
	u64 v = 0;
	for (int i = 0; i < 16; i++) {
		if (!isxdigit((unsigned char)s[i])) return 0;
		char c = s[i];
		v = (v << 4) | (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
	}
	return v;
}

static bool db_dl_cb(u64 done, u64 total, void *ctx)
{
	return ui_progress((const char *)ctx, done, total);
}

static void load_file(const char *file, bool vwii_db)
{
	char label[96];
	snprintf(label, sizeof(label), "Downloading %s ...", file);
	ui_step(C_TEXT, "Loading %s ...", file);
	char path[200];
	fs_find(file, path, sizeof(path));
	u32 sz;
	u8 *buf = fs_readfile(path, &sz);
	JNode *root = NULL;
	if (buf) {
		root = json_parse((const char *)buf);
		free(buf);
	} else {
		LOG("missing %s", path);
	}
	if (!root || root->type != J_OBJ) {
		char url[160];
		snprintf(url, sizeof(url), "https://nuscrackerstatic.errexe.xyz/%s", file);
		u8 *raw = NULL;
		u32 rl = 0;
		ui_step(C_DIM, "%s not found locally, downloading ...", file);
		ui_step(C_DIM, "Hold B to cancel");
		ui_progress_reset();
		if (net_ensure() && http_get_mem(url, &raw, &rl, db_dl_cb, label) == 0 && raw) {
			ui_step(C_TEXT, "Parsing %s ...", file);
			u8 *z = realloc(raw, rl + 1);
			if (z) {
				raw = z;
				raw[rl] = 0;
				root = json_parse((const char *)raw);
				LOG("%s loaded from %s", file, url);
				if (root && root->type == J_OBJ) {
					char tmp[sizeof(path) + 8];
					snprintf(tmp, sizeof(tmp), "%s.tmp", path);
					fs_mkdirs(g_base);
					if (fs_writefile(tmp, raw, rl)) {
						remove(path);
						if (rename(tmp, path) == 0) {
							LOG("%s saved to %s", file, path);
							ui_step(C_GOOD, "Saved %s", file);
						} else {
							remove(tmp);
							LOG("%s: rename to %s failed", file, path);
							ui_step(C_BAD, "Could not save %s", file);
						}
					} else {
						remove(tmp);
						LOG("%s: write to %s failed", file, tmp);
						ui_step(C_BAD, "Could not save %s", file);
					}
				}
			}
		}
		free(raw);
		if (!root || root->type != J_OBJ) { LOG("%s is not valid JSON", file); return; }
	}

	int before = g_n;
	for (int c = 0; c < root->n; c++) {
		const JNode *cat = &root->kids[c];
		if (cat->type != J_ARR) continue;
		int ci = add_cat(cat->key ? cat->key : "?");
		for (int i = 0; i < cat->n; i++) {
			const JNode *e = &cat->kids[i];
			const JNode *name = json_get(e, "Name");
			const JNode *tid = json_get(e, "TID");
			const JNode *vers = json_get(e, "Versions");
			const JNode *tik = json_get(e, "Ticket");
			const JNode *dng = json_get(e, "Danger");
			if (!name || !tid || !vers || name->type != J_STR || tid->type != J_STR || vers->type != J_OBJ) continue;
			if (strlen(tid->str) != 16) continue;
			for (int v = 0; v < vers->n; v++) {
				const JNode *vn = &vers->kids[v];
				int reg;
				char letter;
				if (!vn->key || vn->type != J_ARR || vn->n == 0 || !region_from_name(vn->key, &reg, &letter)) continue;
				TitleEntry te;
				memset(&te, 0, sizeof(te));
				snprintf(te.name, sizeof(te.name), "%s", name->str);
				char t[17];
				strcpy(t, tid->str);
				char *xx = strstr(t, "XX");
				if (xx) sprintf(xx, "%02X", (unsigned char)letter);
				te.tid = parse_tid(t);
				if (!te.tid) continue;
				te.region = reg;
				int maxv = 0;
				for (int k = 0; k < vn->n; k++)
					if (vn->kids[k].type == J_NUM && (int)vn->kids[k].num > maxv) maxv = (int)vn->kids[k].num;
					te.version = maxv;
				te.nus_ticket = tik && tik->type == J_BOOL && tik->b;
				te.category = ci;
				te.danger = (dng && dng->type == J_STR) ? dng->str : NULL;
				push(&te);
			}
		}
	}
	LOG("%s: %d entries", file, g_n - before);
	ui_step(C_GOOD, "%s: %d entries", file, g_n - before);
	(void)vwii_db;
}

static int cmp(const void *a, const void *b)
{
	const TitleEntry *x = a, *y = b;
	int r = strcasecmp(x->name, y->name);
	if (r) return r;
	return x->region - y->region;
}

bool titledb_load(void)
{
	if (g_loaded) return g_n > 0;
	g_loaded = true;
	g_vwii = detect_vwii();
	ui_begin("Loading title database");
	load_file("wii-database.json", false);
	if (g_vwii) load_file("vwii-database.json", true);   // loads vwii list on top of wii list
	if (g_n == 0) {
		snprintf(g_err, sizeof(g_err), "%s not found/empty in %s%s%s", g_vwii ? "vwii-database.json" : "wii-database.json", g_base, g_alt[0] ? " or " : "", g_alt);
		return false;
	}
	qsort(g_list, g_n, sizeof(TitleEntry), cmp);
	return true;
}

const TitleEntry *titledb_find(u64 tid)
{
	for (int i = 0; i < g_n; i++) if (g_list[i].tid == tid) return &g_list[i];
	return NULL;
}
