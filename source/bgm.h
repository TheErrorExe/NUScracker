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

#ifndef NC_BGM_H
#define NC_BGM_H
#include <stdbool.h>
bool bgm_set(bool on);
const char *bgm_error(void);
void bgm_shutdown(void);
#endif
