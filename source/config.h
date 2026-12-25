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

#ifndef NC_CONFIG_H
#define NC_CONFIG_H
#include "common.h"

typedef struct {
	bool region_bypass;
	bool logs;
	bool bgm;
	bool create_wad;
	int theme;
	int font;
	char nus_url[128];
	char ticket_server[128];
} Config;

extern Config g_cfg;

void cfg_defaults(void);
void cfg_load(void);
void cfg_save(void);
#endif
