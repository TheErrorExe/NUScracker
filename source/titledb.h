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

#ifndef NC_TITLEDB_H
#define NC_TITLEDB_H
#include "common.h"

typedef struct {
	char name[72];
	u64 tid;
	int region;
	int version;
	bool nus_ticket;
	int category;
	const char *danger;
} TitleEntry;

bool titledb_load(void);
int titledb_count(void);
const TitleEntry *titledb_get(int i);
const char *titledb_category(int i);
const TitleEntry *titledb_find(u64 tid);
bool titledb_is_vwii(void);
const char *titledb_error(void);
#endif
