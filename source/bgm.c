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

#include <asndlib.h>
#include "common.h"
#include "bgm.h"
#include "fsutil.h"
#include "log.h"
#include "net.h"
#include "ui.h"

#define BGM_MAX (24 * 1024 * 1024)
static u8 *g_buf = NULL;
static u32 g_len = 0;
static bool g_init = false, g_playing = false;
static char g_err[96] = "";

const char *bgm_error(void) { return g_err; }

static void loop_cb(s32 voice)
{
	if (g_playing) ASND_AddVoice(voice, g_buf, g_len);
}

#define BGM_URL "https://nuscrackerstatic.errexe.xyz/bgm.raw"

static bool bgm_dl_cb(u64 done, u64 total, void *ctx)
{
	(void)ctx;
	return ui_progress("Downloading bgm.raw ...", done, total);
}

static bool bgm_download(const char *path)
{
	char tmp[170];
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	ui_begin("Background music");
	ui_step(C_TEXT, "bgm.raw not found. downloading it from");
	ui_step(C_ACCENT, "%s", BGM_URL);
	ui_step(C_DIM, "Hold B to cancel");
	int r = http_get_file(BGM_URL, tmp, bgm_dl_cb, NULL);
	if (r != 0) {
		snprintf(g_err, sizeof(g_err), "bgm.raw download failed: %s", net_error());
		remove(tmp);
		return false;
	}
	remove(path);
	if (rename(tmp, path) != 0) {
		snprintf(g_err, sizeof(g_err), "cannot save bgm.raw");
		remove(tmp);
		return false;
	}
	return true;
}

bool bgm_set(bool on)
{
	g_err[0] = 0;
	if (!on) {
		if (g_playing) { g_playing = false; ASND_StopVoice(0); }
		return true;
	}
	if (g_playing) return true;
	if (!g_buf) {
		char path[160];
		fs_path(path, sizeof(path), "bgm.raw");
		long sz = fs_size(path);
		if (sz <= 0) {
			if (!g_have_storage) { snprintf(g_err, sizeof(g_err), "no storage to save bgm.raw"); return false; }
			if (!bgm_download(path)) return false;
			sz = fs_size(path);
			if (sz <= 0) { snprintf(g_err, sizeof(g_err), "bgm.raw is empty"); return false; }
		}
		ui_begin("Background music");
		ui_footer("");
		ui_step(C_TEXT, "Loading background music ...");
		if (sz > BGM_MAX) sz = BGM_MAX;
		sz &= ~31L;
		FILE *f = fopen(path, "rb");
		if (!f) { snprintf(g_err, sizeof(g_err), "cannot open bgm.raw"); return false; }
		g_buf = abuf((u32)sz);
		if (!g_buf) { fclose(f); snprintf(g_err, sizeof(g_err), "out of memory"); return false; }
		g_len = (u32)fread(g_buf, 1, (size_t)sz, f);
		fclose(f);
		g_len &= ~31u;
		DCFlushRange(g_buf, g_len);
	}
	if (!g_init) { ASND_Init(); g_init = true; }
	ASND_Pause(0);
	g_playing = true;
	ASND_SetVoice(0, VOICE_STEREO_16BIT, 32000, 0, g_buf, g_len, 160, 160, loop_cb);
	LOG("bgm started (%u bytes)", g_len);
	return true;
}

void bgm_shutdown(void)
{
	if (g_init) {
		g_playing = false;
		ASND_StopVoice(0);
		ASND_End();
		g_init = false;
	}
}
