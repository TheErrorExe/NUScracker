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

#include "config.h"
#include "json.h"
#include "fsutil.h"
#include "log.h"

Config g_cfg;

void cfg_defaults(void)
{
	memset(&g_cfg, 0, sizeof(g_cfg));
	g_cfg.theme = 0;
	g_cfg.font = 0;
	strcpy(g_cfg.nus_url, "http://nus.cdn.shop.wii.com/ccs/download/");
	strcpy(g_cfg.ticket_server, "https://nuscrackerstatic.errexe.xyz/tickets");
}

static void get_bool(const JNode *o, const char *k, bool *dst)
{
	const JNode *n = json_get(o, k);
	if (n && n->type == J_BOOL) *dst = n->b != 0;
}

static void get_str(const JNode *o, const char *k, char *dst, size_t cap)
{
	const JNode *n = json_get(o, k);
	if (n && n->type == J_STR) snprintf(dst, cap, "%s", n->str);
}

void cfg_load(void)
{
	cfg_defaults();
	if (!g_have_storage) return;
	char path[160];
	fs_path(path, sizeof(path), "config.json");
	u32 sz;
	u8 *buf = fs_readfile(path, &sz);
	if (!buf) return;
	JNode *root = json_parse((const char *)buf);
	free(buf);
	if (!root) { LOG("config.json is invalid, using defaults"); return; }
	get_bool(root, "region_bypass", &g_cfg.region_bypass);
	get_bool(root, "logs", &g_cfg.logs);
	get_bool(root, "background_music", &g_cfg.bgm);
	get_bool(root, "create_wad_on_install", &g_cfg.create_wad);
	const JNode *t = json_get(root, "theme");
	if (t && t->type == J_NUM) g_cfg.theme = (int)t->num;
	const JNode *fn = json_get(root, "font");
	if (fn && fn->type == J_NUM) g_cfg.font = (int)fn->num;
	get_str(root, "nus_url", g_cfg.nus_url, sizeof(g_cfg.nus_url));
	get_str(root, "ticket_server", g_cfg.ticket_server, sizeof(g_cfg.ticket_server));
	json_free(root);
	free(root);

	size_t l = strlen(g_cfg.nus_url);
	if (l && g_cfg.nus_url[l - 1] != '/' && l + 1 < sizeof(g_cfg.nus_url)) strcat(g_cfg.nus_url, "/");
	l = strlen(g_cfg.ticket_server);
	while (l && g_cfg.ticket_server[l - 1] == '/') g_cfg.ticket_server[--l] = 0;
	if (!g_cfg.ticket_server[0]) strcpy(g_cfg.ticket_server, "https://nuscrackerstatic.errexe.xyz/tickets");
}

static void esc(FILE *f, const char *s)
{
	fputc('"', f);
	for (; *s; s++) {
		if (*s == '"' || *s == '\\') fputc('\\', f);
		fputc(*s, f);
	}
	fputc('"', f);
}

void cfg_save(void)
{
	if (!g_have_storage) return;
	char path[160];
	fs_path(path, sizeof(path), "config.json");
	FILE *f = fopen(path, "wb");
	if (!f) { LOG("cannot write config.json"); return; }
	fprintf(f, "{\n");
	fprintf(f, "  \"region_bypass\": %s,\n", g_cfg.region_bypass ? "true" : "false");
	fprintf(f, "  \"logs\": %s,\n", g_cfg.logs ? "true" : "false");
	fprintf(f, "  \"theme\": %d,\n", g_cfg.theme);
	fprintf(f, "  \"font\": %d,\n", g_cfg.font);
	fprintf(f, "  \"background_music\": %s,\n", g_cfg.bgm ? "true" : "false");
	fprintf(f, "  \"create_wad_on_install\": %s,\n", g_cfg.create_wad ? "true" : "false");
	fprintf(f, "  \"nus_url\": "); esc(f, g_cfg.nus_url); fprintf(f, ",\n");
	fprintf(f, "  \"ticket_server\": "); esc(f, g_cfg.ticket_server); fprintf(f, "\n");
	fprintf(f, "}\n");
	fclose(f);
}
