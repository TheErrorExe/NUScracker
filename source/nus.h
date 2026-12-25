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

#ifndef NC_NUS_H
#define NC_NUS_H
#include "common.h"
#include "net.h"

void tid_str(u64 tid, char *out17);

int nus_get_tmd(u64 tid, int version, u8 **tmd, u32 *len);
int nus_get_cetk(u64 tid, u8 **tik);
int nus_get_certs(u8 **certs, u32 *len);
int nus_get_content(u64 tid, u32 cid, const char *dest, net_progress_fn cb, void *ctx);

int ticket_find(u64 tid, u8 **tik, char *src, size_t srclen);
int ticket_load_file(const char *path, u64 expect_tid, u8 **tik);
const char *nus_last_error(void);
#endif
