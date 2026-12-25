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

#include <fat.h>
#include <sdcard/wiisd_io.h>
#include <ogc/usbstorage.h>
#include <sys/stat.h>
#include <unistd.h>
#include <strings.h>
#include "fsutil.h"
#include "log.h"

char g_base[96] = "sd:/apps/NUScracker";
bool g_have_storage = false;

bool fs_exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

long fs_size(const char *path)
{
	struct stat st;
	if (stat(path, &st) != 0) return -1;
	return (long)st.st_size;
}

bool fs_mkdirs(const char *path)
{
	char tmp[256];
	strncpy(tmp, path, sizeof(tmp) - 1);
	tmp[sizeof(tmp) - 1] = 0;
	char *p = strchr(tmp, '/');
	if (!p) return false;
	for (p++; *p; p++) {
		if (*p == '/') {
			*p = 0;
			mkdir(tmp, 0777);
			*p = '/';
		}
	}
	mkdir(tmp, 0777);
	return fs_exists(path);
}

void fs_path(char *out, size_t n, const char *rel)
{
	snprintf(out, n, "%s/%s", g_base, rel);
}

char g_alt[96] = "";

bool fs_find(const char *rel, char *out, size_t n)
{
	snprintf(out, n, "%s/%s", g_base, rel);
	if (fs_exists(out)) return true;
	if (g_alt[0]) {
		snprintf(out, n, "%s/%s", g_alt, rel);
		if (fs_exists(out)) return true;
	}
	snprintf(out, n, "%s/%s", g_base, rel);
	return false;
}

static void add_cand(char cand[][96], int *nc, const char *dir)
{
	if (!dir[0] || *nc >= 4) return;
	for (int i = 0; i < *nc; i++) if (!strcasecmp(cand[i], dir)) return;
	if (!fs_exists(dir)) return;
	snprintf(cand[*nc], 96, "%s", dir);
	(*nc)++;
}

static bool dev_mounted(const char *path, bool sd, bool usb)
{
	if (!strncmp(path, "sd:", 3)) return sd;
	if (!strncmp(path, "usb:", 4)) return usb;
	return false;
}

bool fs_init(const char *argv0)
{
	bool sd = fatMountSimple("sd", &__io_wiisd);
	bool usb = fatMountSimple("usb", &__io_usbstorage);
	bool want_usb = argv0 && !strncmp(argv0, "usb:", 4);
	for (int t = 0; !usb && (want_usb || !sd) && t < 4; t++) {
		usleep(800000);
		usb = fatMountSimple("usb", &__io_usbstorage);
	}
	g_have_storage = sd || usb;
	g_alt[0] = 0;
	if (!g_have_storage) return false;

	char cand[4][96];
	int nc = 0;
	if (argv0 && dev_mounted(argv0, sd, usb)) {
		char dir[96];
		snprintf(dir, sizeof(dir), "%s", argv0);
		char *sl = strrchr(dir, '/');
		if (sl && sl > strchr(dir, ':') + 1) { *sl = 0; add_cand(cand, &nc, dir); }
	}
	if (sd) add_cand(cand, &nc, "sd:/apps/NUScracker");
	if (usb) add_cand(cand, &nc, "usb:/apps/NUScracker");

	int base = -1;
	for (int i = 0; i < nc && base < 0; i++) {
		char p[160];
		snprintf(p, sizeof(p), "%s/wii-database.json", cand[i]);
		if (fs_exists(p)) base = i;
	}
	if (base < 0 && nc > 0) base = 0;
	if (base >= 0) {
		strcpy(g_base, cand[base]);
		for (int i = 0; i < nc; i++) if (i != base) { strcpy(g_alt, cand[i]); break; }
	} else {
		strcpy(g_base, sd ? "sd:/apps/NUScracker" : "usb:/apps/NUScracker");
	}

	static const char *sub[] = { "", "tickets", "content", "wad", "tmp" };
	for (unsigned i = 0; i < sizeof(sub) / sizeof(sub[0]); i++) {
		char p[160];
		if (sub[i][0]) fs_path(p, sizeof(p), sub[i]);
		else snprintf(p, sizeof(p), "%s", g_base);
		fs_mkdirs(p);
	}
	LOG("storage base: %s alt: %s (sd=%d usb=%d)", g_base, g_alt[0] ? g_alt : "-", sd, usb);
	return true;
}

u8 *fs_readfile(const char *path, u32 *size)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (n < 0) { fclose(f); return NULL; }
	u8 *b = malloc((size_t)n + 1);
	if (!b) { fclose(f); return NULL; }
	if (fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
	fclose(f);
	b[n] = 0;
	if (size) *size = (u32)n;
	return b;
}

bool fs_writefile(const char *path, const void *data, u32 size)
{
	FILE *f = fopen(path, "wb");
	if (!f) return false;
	bool ok = fwrite(data, 1, size, f) == size;
	fclose(f);
	return ok;
}
