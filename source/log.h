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

#ifndef NC_LOG_H
#define NC_LOG_H
#include <stdbool.h>

#define LOG_LINES 200
#define LOG_LEN 140

void nlog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#define LOG(...) nlog(__VA_ARGS__)
int log_count(void);
const char *log_line(int i);
void log_set_file_enabled(bool on);
#endif
