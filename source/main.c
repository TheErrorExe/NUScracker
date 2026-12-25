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

#include <ogc/conf.h>
#include <ogc/lwp_watchdog.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include "common.h"
#include "ui.h"
#include "config.h"
#include "fsutil.h"
#include "log.h"
#include "titledb.h"
#include "inst.h"
#include "nus.h"
#include "bgm.h"

static bool g_patched = false;

static void show_warning(void)
{
	ui_clear();
	ui_header("Important notice");
	int r = 4;
	r = ui_wrap(r, 3, C_BAD, "READ THIS BEFORE CONTINUING") + 1;
	r = ui_wrap(r, 3, C_TEXT,
				"NUScracker downloads channel data from the Nintendo Update Server (NUS) so that you can download channels you have LEGALLY obtained.") + 1;
				r = ui_wrap(r, 3, C_BAD,
							"Please don't use it to get content you do not own!") + 1;
							r = ui_wrap(r, 3, C_TEXT,
										"THE SOFTWARE IS PROVIDED AS IS, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.");
							(void)r;
							ui_footer("");

							u64 start = gettime();
							int last = -1;
							for (;;) {
								int left = 5 - (int)(ticks_to_millisecs(gettime() - start) / 1000);
								if (left < 0) left = 0;
								if (left != last) {
									last = left;
									ui_footer("");
									if (left) ui_print_at(ui_rows(), 2, C_DIM, "Please read... (%d)    HOME: exit", left);
									else ui_print_at(ui_rows(), 2, C_GOOD, "A: Continue   HOME: exit");
									fflush(stdout);
								}
								u32 k = ui_scan();
								if (k & UI_HOME) ui_exit();
								if ((k & UI_A) && !left) return;
								VIDEO_WaitVSync();
							}
}


static void result_screen(const char *sub, int r)
{
	if (r == 0) ui_message(sub, C_GOOD, "Done!");
	else ui_message(sub, C_BAD, "Failed (%d):\n\n%s", r, inst_error());
}

static bool ensure_storage(void)
{
	if (g_have_storage) return true;
	ui_message("Error", C_BAD, "No SD card or USB drive could be mounted. NUScracker needs one for settings, tickets and temporary files.");
	return false;
}

static bool ensure_db(void)
{
	if (titledb_load()) return true;
	ui_message("Title list", C_BAD, "Could not load the title database.\n\n%s\n\nPlease redownload NUScracker.", titledb_error());
	return false;
}


static void db_item(void *ctx, int i, UiItem *o)
{
	(void)ctx;
	const TitleEntry *t = titledb_get(i);
	snprintf(o->text, sizeof(o->text), "%s", t->name);
	snprintf(o->tag, sizeof(o->tag), "%s", region_tag(t->region));
	switch (t->region) {
		case REG_US: o->tag_color = 32; break;
		case REG_EU: o->tag_color = 36; break;
		case REG_JP: o->tag_color = 31; break;
		case REG_KR: o->tag_color = 33; break;
		default: o->tag_color = 37; break;
	}
	snprintf(o->right, sizeof(o->right), "%.20s", titledb_category(t->category));
}

typedef struct { const TitleEntry *t; } SubCtx;
static void sub_item(void *ctx, int i, UiItem *o)
{
	(void)ctx;
	switch (i) {
		case 0: strcpy(o->text, "Install this title"); break;
		case 1: strcpy(o->text, "Install ticket of this title"); break;
		case 2: strcpy(o->text, "Only create WAD"); break;
		default: snprintf(o->text, sizeof(o->text), "Create WAD of title when installing: [%s]", g_cfg.create_wad ? "yes" : "no"); break;
	}
}

static void title_menu(const TitleEntry *t)
{
	int sel = 0;
	char info[160], sub[100];
	snprintf(sub, sizeof(sub), "%s", t->name);
	snprintf(info, sizeof(info), "%016llX  v%d  [%s]  ticket on NUS: %s",
			 (unsigned long long)t->tid, t->version, region_tag(t->region), t->nus_ticket ? "yes" : "no");
	for (;;) {
		u32 key = 0;
		int c = ui_list(sub, info, 4, sub_item, NULL, &sel, "A: select   B: back", false, &key);
		if (c < 0) return;
		if (c == 3) { g_cfg.create_wad = !g_cfg.create_wad; cfg_save(); continue; }

		if (!ensure_storage()) continue;
		FlowMode mode = c == 0 ? MODE_INSTALL : c == 1 ? MODE_TICKET_ONLY : MODE_WAD_ONLY;

		if (t->danger && mode != MODE_WAD_ONLY) {
			if (!ui_confirm("WARNING", "%s\n\nContinue anyway?", t->danger)) continue;
		}
		if (mode == MODE_INSTALL) {
			if (!ui_confirm(sub, "Install \"%s\" (%s, v%d)?%s\n\nPress A to continue.", t->name, region_tag(t->region), t->version,
				g_cfg.create_wad ? "\nA WAD will also be saved to the wad folder." : ""))
				continue;
		}
		int r = flow_nus_title(t, mode, g_cfg.create_wad);
		result_screen(sub, r);
	}
}

static const char *nc_strcasestr(const char *h, const char *n)
{
	if (!*n) return h;
	for (; *h; h++) {
		const char *a = h, *b = n;
		while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
		if (!*b) return h;
	}
	return NULL;
}

typedef struct {
	const int *indices;
} FilterCtx;

static void filter_item(void *ctx, int idx, UiItem *o)
{
	FilterCtx *fc = (FilterCtx *)ctx;
	int real_idx = (fc && fc->indices) ? fc->indices[idx] : idx;
	db_item(NULL, real_idx, o);
}

static int apply_title_filter(const char *q, int *indices, int max)
{
	if (!q || !q[0]) return 0;
	int total = titledb_count();
	int count = 0;
	for (int i = 0; i < total; i++) {
		const TitleEntry *t = titledb_get(i);
		if (!t) continue;
		if (nc_strcasestr(t->name, q)) {
			if (count < max) indices[count++] = i;
		}
	}
	return count;
}

static void menu_nus_filtered(bool ticket_only, const char *initial_query)
{
	if (!ensure_storage() || !ensure_db()) return;
	int total = titledb_count();
	int *filtered = malloc(total * sizeof(int));
	if (!filtered) return;

	char query[64] = "";
	if (initial_query) snprintf(query, sizeof(query), "%s", initial_query);

	int count = 0;
	if (query[0]) {
		count = apply_title_filter(query, filtered, total);
	} else {
		count = total;
		for (int i = 0; i < total; i++) filtered[i] = i;
	}

	int sel = 0;
	for (;;) {
		char info[128];
		if (query[0]) {
			snprintf(info, sizeof(info), "Filter: \"%s\" (%d found)  [1/X: Edit, 2/Y: Reset]", query, count);
		} else {
			snprintf(info, sizeof(info), "%s  [1/X: Search]",
					 titledb_is_vwii() ? "hello vwii" : "hello normal wii");
		}

		FilterCtx fctx = { filtered };
		u32 key = 0;
		int c = ui_list(ticket_only ? "Install ticket" : "Install NUS content",
						info, count, filter_item, &fctx, &sel,
				  "A: select  B: back  1/X: Search  2/Y: Reset  +/-: jump 10", false, &key);

		if (key == UI_1) {
			char new_q[64];
			snprintf(new_q, sizeof(new_q), "%s", query);
			if (ui_search_input("Search Titles", new_q, sizeof(new_q))) {
				snprintf(query, sizeof(query), "%s", new_q);
				if (query[0]) {
					count = apply_title_filter(query, filtered, total);
				} else {
					count = total;
					for (int i = 0; i < total; i++) filtered[i] = i;
				}
				sel = 0;
			}
			continue;
		} else if (key == UI_2) {
			query[0] = 0;
			count = total;
			for (int i = 0; i < total; i++) filtered[i] = i;
			sel = 0;
			continue;
		}

		if (c < 0) break;
		if (count == 0) continue;

		int real_idx = filtered[c];
		const TitleEntry *t = titledb_get(real_idx);
		if (!t) continue;

		if (ticket_only) {
			if (t->danger && !ui_confirm("WARNING", "%s\n\nContinue anyway?", t->danger)) continue;
			int r = flow_nus_title(t, MODE_TICKET_ONLY, false);
			result_screen("Install ticket", r);
		} else {
			title_menu(t);
		}
	}

	free(filtered);
}

static void menu_nus(bool ticket_only)
{
	menu_nus_filtered(ticket_only, NULL);
}


typedef struct { char (*names)[64]; } NameCtx;
static void name_item(void *ctx, int i, UiItem *o) { snprintf(o->text, sizeof(o->text), "%s", ((NameCtx *)ctx)->names[i]); }

static int scan_dir(const char *dir, char (**out)[64], bool want_dirs, const char *ext)
{
	DIR *d = opendir(dir);
	if (!d) return 0;
	int cap = 16, n = 0;
	char (*names)[64] = malloc(sizeof(*names) * cap);
	struct dirent *e;
	while (names && (e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		char full[512];
		snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
		struct stat st;
		if (stat(full, &st) != 0) continue;
		bool isdir = S_ISDIR(st.st_mode);
		if (isdir != want_dirs) continue;
		if (ext) {
			size_t a = strlen(e->d_name), b = strlen(ext);
			if (a < b || strcasecmp(e->d_name + a - b, ext)) continue;
		}
		if (n == cap) {
			cap *= 2;
			char (*t)[64] = realloc(names, sizeof(*names) * cap);
			if (!t) break;
			names = t;
		}
		snprintf(names[n++], 64, "%s", e->d_name);
	}
	closedir(d);
	if (!n) { free(names); names = NULL; }
	*out = names;
	return n;
}

static void menu_local(void)
{
	if (!ensure_storage()) return;
	titledb_load();
	char dir[200];
	fs_path(dir, sizeof(dir), "content");
	char (*names)[64] = NULL;
	int n = scan_dir(dir, &names, true, NULL);
	if (!n && g_alt[0]) {
		free(names); names = NULL;
		snprintf(dir, sizeof(dir), "%s/content", g_alt);
		n = scan_dir(dir, &names, true, NULL);
		if (!n) fs_path(dir, sizeof(dir), "content");
	}
	if (!n) {
		ui_message("Install local content", C_TEXT,
				   "No title folders found with NUS content.", dir);
		return;
	}
	NameCtx c = { names };
	int sel = 0;
	for (;;) {
		int i = ui_list("Install local content", dir, n, name_item, &c, &sel, "A: install   B: back", false, NULL);
		if (i < 0) break;
		char full[512];
		snprintf(full, sizeof(full), "%s/%s", dir, names[i]);
		if (!ui_confirm("Install local content", "Install the title in folder \"%s\"?\n\nPress A to continue.", names[i])) continue;
		int r = flow_local_title(full);
		result_screen("Install local content", r);
	}
	free(names);
}


static const char *tk_items[] = { "Download ticket", "Install a local .tik file" };

static void menu_ticket(void)
{
	if (!ensure_storage()) return;
	int sel = 0;
	for (;;) {
		int c = ui_menu("Install ticket", NULL, tk_items, 2, &sel, NULL);
		if (c < 0) return;
		if (c == 0) { menu_nus(true); continue; }

		char dir[200];
		fs_path(dir, sizeof(dir), "tickets");
		char (*names)[64] = NULL;
		int n = scan_dir(dir, &names, false, ".tik");
		if (!n && g_alt[0]) {
			free(names); names = NULL;
			snprintf(dir, sizeof(dir), "%s/tickets", g_alt);
			n = scan_dir(dir, &names, false, ".tik");
			if (!n) fs_path(dir, sizeof(dir), "tickets");
		}
		if (!n) {
			ui_message("Install ticket", C_TEXT, "No .tik files found in:\n%s", dir);
			continue;
		}
		NameCtx nc = { names };
		int s2 = 0;
		for (;;) {
			int i = ui_list("Install ticket", dir, n, name_item, &nc, &s2, "A: install   B: back", false, NULL);
			if (i < 0) break;
			char full[512];
			snprintf(full, sizeof(full), "%s/%s", dir, names[i]);
			int r = flow_ticket_file(full);
			result_screen("Install ticket", r);
		}
		free(names);
	}
}


typedef struct { u64 *tids; } UninCtx;
static void unin_item(void *ctx, int i, UiItem *o)
{
	u64 tid = ((UninCtx *)ctx)->tids[i];
	const TitleEntry *t = titledb_find(tid);
	u32 lo = (u32)tid;
	char ascii[5] = { (char)(lo >> 24), (char)(lo >> 16), (char)(lo >> 8), (char)lo, 0 };
	for (int k = 0; k < 4; k++) if (ascii[k] < 32 || ascii[k] > 126) ascii[k] = '?';
	if (t) {
		snprintf(o->text, sizeof(o->text), "%s", t->name);
		snprintf(o->tag, sizeof(o->tag), "%s", region_tag(t->region));
		o->tag_color = 37;
	} else {
		snprintf(o->text, sizeof(o->text), "Unknown channel (%s)", ascii);
	}
	snprintf(o->right, sizeof(o->right), "%08X-%08X", (unsigned)(tid >> 32), (unsigned)tid);
}

static void menu_uninstall(void)
{
	titledb_load();
	for (;;) {
		u64 *tids = NULL;
		int n = inst_list_installed(&tids);
		if (n <= 0) { ui_message("Uninstall content", C_TEXT, "No removable channels found on this console."); free(tids); return; }
		UninCtx c = { tids };
		static int sel = 0;
		int i = ui_list("Uninstall content", "Channels, WiiWare, Virtual Console, DLC", n, unin_item, &c, &sel,
						"A: select   B: back", false, NULL);
		if (i < 0) { free(tids); return; }
		u64 tid = tids[i];
		UiItem it;
		memset(&it, 0, sizeof(it));
		unin_item(&c, i, &it);
		free(tids);

		if (!ui_confirm("Uninstall content", "Delete \"%s\" (%s) from this console?\n\nSave data is not touched.", it.text, it.right)) continue;
		bool tik = ui_confirm("Uninstall content", "Also delete the ticket?\n\nThe ticket is required for redownloading the title in the Wii Shop Channel'\n\nA: delete ticket too   B: keep ticket");
		int r = flow_uninstall(tid, tik);
		result_screen("Uninstall content", r);
	}
}


static void log_item(void *ctx, int i, UiItem *o) { (void)ctx; snprintf(o->text, sizeof(o->text), "%s", log_line(i)); }

static void view_logs(void)
{
	int n = log_count();
	if (!n) { ui_message("Logs", C_TEXT, "Log is empty."); return; }
	int sel = n - 1;
	ui_list("Logs (debug)", g_cfg.logs ? "Also written to logs.txt" : "Logging to file is OFF", n, log_item, NULL, &sel,
			"B: back   LEFT/RIGHT: page", false, NULL);
}

static void opt_item(void *ctx, int i, UiItem *o)
{
	(void)ctx;
	switch (i) {
		case 0: snprintf(o->text, sizeof(o->text), "Region bypass:      [%s]", g_cfg.region_bypass ? "ON " : "OFF"); break;
		case 1: snprintf(o->text, sizeof(o->text), "Logs (to file):     [%s]", g_cfg.logs ? "ON " : "OFF"); break;
		case 2: strcpy(o->text, "View logs"); break;
		case 3: snprintf(o->text, sizeof(o->text), "Theme:              < %s >", ui_theme_name(g_cfg.theme)); break;
		case 4: snprintf(o->text, sizeof(o->text), "Font:               < %s >", ui_get_font() == FONT_MODERN ? "Modern" : "Classic"); break;
		default: snprintf(o->text, sizeof(o->text), "Background music:  [%s]", g_cfg.bgm ? "ON " : "OFF"); break;
	}
}

static void menu_options(void)
{
	int sel = 0;
	for (;;) {
		u32 key = 0;
		char info[256];
		snprintf(info, sizeof(info), "Settings are saved to %s/config.json", g_base);
		int i = ui_list("Options", info, 6, opt_item, NULL, &sel, "A: toggle   LEFT/RIGHT: change theme/font   B: back", true, &key);
		if (i < 0) return;
		switch (i) {
			case 0:
				g_cfg.region_bypass = !g_cfg.region_bypass;
				if (g_cfg.region_bypass)
					ui_message("Region bypass", C_TEXT, "Region bypass lets you install channels from other regions. To actually LAUNCH them you need Priiloader with the region-free hack enabled (System Menu hacks).");
			break;
			case 1:
				g_cfg.logs = !g_cfg.logs;
				log_set_file_enabled(g_cfg.logs);
				LOG("file logging %s", g_cfg.logs ? "enabled" : "disabled");
				break;
			case 2: view_logs(); break;
			case 3: {
				int n = ui_theme_count();
				if (key == UI_LEFT) g_cfg.theme = (g_cfg.theme + n - 1) % n;
				else g_cfg.theme = (g_cfg.theme + 1) % n;
				ui_apply_theme(g_cfg.theme);
				break;
			}
			case 4: {
				g_cfg.font = (g_cfg.font == FONT_MODERN) ? FONT_CLASSIC : FONT_MODERN;
				ui_set_font(g_cfg.font);
				ui_apply_theme(g_cfg.theme);
				break;
			}
			case 5: {
				bool want = !g_cfg.bgm;
				if (want && !bgm_set(true)) {
					ui_message("Background music", C_BAD, "%s\n\nEnables the Wii Shop Channel theme. Create custom track (save as bgm.raw):\nffmpeg -i theme.mp3 -f s16be -ar 32000 -ac 2 bgm.raw", bgm_error());
					want = false;
				} else if (!want) {
					bgm_set(false);
				}
				g_cfg.bgm = want;
				break;
			}
		}
		cfg_save();
	}
}


static const char *main_items[] = {
	"Install NUS content",
	"Search titles",
	"Install local content",
	"Install ticket",
	"Uninstall content",
	"Options",
};

int main(int argc, char **argv)
{
	inst_select_ios();
	CONF_Init();
	fs_init(argc > 0 && argv && argv[0] ? argv[0] : NULL);
	cfg_load();
	log_set_file_enabled(g_cfg.logs);
	LOG("NUScracker %s started", NC_VERSION);

	ui_init();
	ui_set_font(g_cfg.font);
	ui_apply_theme(g_cfg.theme);

	show_warning();

	ui_begin("Loading");
	ui_footer("");
	ui_step(C_TEXT, "Please wait ...");
	g_patched = inst_apply_iospatches();
	if (g_cfg.bgm && !bgm_set(true)) {
		g_cfg.bgm = false;
		ui_message("Background music", C_BAD, "%s", bgm_error());
	}

	if (!g_have_storage) ui_message("Warning", C_BAD, "No SD card / USB drive found. Settings and downloads will not work. Restart the app after inserting it.");

	int sel = 0;
	for (;;) {
		char info[256];
		snprintf(info, sizeof(info), "Storage: %s", g_have_storage ? g_base : "none");
		int c = ui_menu("Home", info, main_items, 6, &sel, "A: select   HOME: exit");
		switch (c) {
			case 0: menu_nus(false); break;
			case 1: {
				char q[64] = "";
				if (ui_search_input("Search Titles", q, sizeof(q)) && q[0]) {
					menu_nus_filtered(false, q);
				}
				break;
			}
			case 2: menu_local(); break;
			case 3: menu_ticket(); break;
			case 4: menu_uninstall(); break;
			case 5: menu_options(); break;
			default: break;
		}
	}
	return 0;
}
