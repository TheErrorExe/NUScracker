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

#ifndef NC_INST_H
#define NC_INST_H
#include "common.h"
#include "titledb.h"

typedef enum { MODE_INSTALL, MODE_TICKET_ONLY, MODE_WAD_ONLY } FlowMode;

const char *inst_error(void);

bool inst_apply_iospatches(void);
void inst_select_ios(void);
bool inst_sig_ok(void);
int inst_ios(void);
bool inst_is_blocked(u64 tid, const char **why);
bool inst_region_allowed(int title_region, const char **why);

int flow_nus_title(const TitleEntry *t, FlowMode mode, bool also_wad);
int flow_local_title(const char *dir);
int flow_ticket_file(const char *path);
int flow_uninstall(u64 tid, bool delete_ticket);

int inst_list_installed(u64 **out);
#endif
