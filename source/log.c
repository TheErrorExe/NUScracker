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

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "log.h"
#include "fsutil.h"

static char g_lines[LOG_LINES][LOG_LEN];
static int g_head = 0, g_cnt = 0;
static bool g_file = false;

void log_set_file_enabled(bool on) { g_file = on; }

void nlog(const char *fmt, ...)
{
	char *dst = g_lines[g_head];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(dst, LOG_LEN, fmt, ap);
	va_end(ap);
	g_head = (g_head + 1) % LOG_LINES;
	if (g_cnt < LOG_LINES) g_cnt++;

	if (g_file && g_have_storage) {
		char path[160];
		fs_path(path, sizeof(path), "logs.txt");
		FILE *f = fopen(path, "ab");
		if (f) {
			fprintf(f, "%s\n", dst);
			fclose(f);
		}
	}
}

int log_count(void) { return g_cnt; }

const char *log_line(int i)
{
	int start = (g_head - g_cnt + LOG_LINES) % LOG_LINES;
	return g_lines[(start + i) % LOG_LINES];
}
