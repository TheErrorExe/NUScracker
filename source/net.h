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

#ifndef NC_NET_H
#define NC_NET_H
#include "common.h"

typedef bool (*net_progress_fn)(u64 done, u64 total, void *ctx);

#define NET_MAX_RETRIES 3

typedef void (*net_retry_fn)(int attempt, int max, const char *reason);
void net_set_retry_notify(net_retry_fn fn);

bool net_ensure(void);
const char *net_error(void);
int http_get_mem(const char *url, u8 **out, u32 *len, net_progress_fn cb, void *ctx);
int http_get_file(const char *url, const char *path, net_progress_fn cb, void *ctx);
#endif
