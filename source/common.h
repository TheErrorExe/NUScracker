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

#ifndef NC_COMMON_H
#define NC_COMMON_H

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>
#include <malloc.h>

#define NC_VERSION "1.0"

static inline u16 be16(const u8 *p) { return (u16)((p[0] << 8) | p[1]); }
static inline u32 be32(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }
static inline u64 be64(const u8 *p) { return ((u64)be32(p) << 32) | be32(p + 4); }
static inline void wbe16(u8 *p, u16 v) { p[0] = v >> 8; p[1] = v; }
static inline void wbe32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
#define ROUNDUP(x, a) (((x) + ((a) - 1)) & ~((a) - 1))

static inline u8 *abuf(u32 n)
{
	u32 sz = ROUNDUP(n ? n : 1, 32);
	u8 *p = (u8 *)memalign(32, sz);
	if (p) memset(p, 0, sz);
	return p;
}

enum { REG_JP = 0, REG_US, REG_EU, REG_KR, REG_ALL };

static inline const char *region_tag(int r)
{
	switch (r) {
	case REG_JP: return "JP";
	case REG_US: return "US";
	case REG_EU: return "EU";
	case REG_KR: return "KR";
	default: return "ALL";
	}
}

static inline int region_from_letter(char c)
{
	switch (c) {
	case 'E': return REG_US;
	case 'P': return REG_EU;
	case 'J': return REG_JP;
	case 'K': return REG_KR;
	default: return REG_ALL;
	}
}

#define TIK_SIZE 0x2A4
#define CERT_CHAIN_SIZE 0xA00

static inline u32 tmd_size_from(const u8 *b, u32 len)
{
	if (len < 0x1E4 || be32(b) != 0x00010001) return 0;
	u32 n = be16(b + 0x1DE);
	u32 sz = 0x1E4 + 36 * n;
	return (n == 0 || sz > len) ? 0 : sz;
}
static inline u64 tmd_tid(const u8 *t) { return be64(t + 0x18C); }
static inline u16 tmd_version(const u8 *t) { return be16(t + 0x1DC); }
static inline u16 tmd_ncontents(const u8 *t) { return be16(t + 0x1DE); }
static inline u16 tmd_region(const u8 *t) { return be16(t + 0x19C); }
static inline u32 tmd_cid(const u8 *t, int i) { return be32(t + 0x1E4 + 36 * i); }
static inline u64 tmd_csize(const u8 *t, int i) { return be64(t + 0x1E4 + 36 * i + 8); }

static inline bool tik_valid(const u8 *t, u32 len) { return len >= TIK_SIZE && be32(t) == 0x00010001; }
static inline u64 tik_tid(const u8 *t) { return be64(t + 0x1DC); }

#endif
