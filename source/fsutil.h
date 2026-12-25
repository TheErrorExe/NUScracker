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

#ifndef NC_FSUTIL_H
#define NC_FSUTIL_H
#include "common.h"

extern char g_base[96];
extern char g_alt[96];
extern bool g_have_storage;

bool fs_init(const char *argv0);
bool fs_find(const char *rel, char *out, size_t n);
void fs_path(char *out, size_t n, const char *rel);
bool fs_mkdirs(const char *path);
bool fs_exists(const char *path);
long fs_size(const char *path);
u8 *fs_readfile(const char *path, u32 *size);
bool fs_writefile(const char *path, const void *data, u32 size);
#endif
