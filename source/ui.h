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

#ifndef NC_UI_H
#define NC_UI_H
#include "common.h"

enum {
	UI_UP    = 1,
	UI_DOWN  = 2,
	UI_LEFT  = 4,
	UI_RIGHT = 8,
	UI_A     = 16,
	UI_B     = 32,
	UI_HOME  = 64,
	UI_PLUS  = 128,
	UI_MINUS = 256,
	UI_1     = 512,
	UI_2     = 1024,
};
enum { C_TEXT, C_ACCENT, C_DIM, C_GOOD, C_BAD, C_HL };

enum {
	FONT_MODERN  = 0,
	FONT_CLASSIC = 1,
};

typedef struct {
	char text[100];
	char tag[8];
	int tag_color;
	char right[28];
} UiItem;

typedef void (*ui_item_fn)(void *ctx, int idx, UiItem *out);

int ui_theme_count(void);
const char *ui_theme_name(int i);

void ui_init(void);
void ui_apply_theme(int idx);
void ui_set_font(int font_type);
int ui_get_font(void);
int ui_cols(void);
int ui_rows(void);

u32 ui_scan(void);
u32 ui_wait(void);
void ui_exit(void);

void ui_color(int which);
void ui_at(int row, int col);
void ui_clear(void);
void ui_header(const char *subtitle);
void ui_footer(const char *text);
void ui_print_at(int row, int col, int color, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
int ui_wrap(int row, int col, int color, const char *text);

int ui_list(const char *subtitle, const char *info, int count, ui_item_fn fn, void *ctx,
            int *sel, const char *footer, bool lr, u32 *key);

int ui_menu(const char *subtitle, const char *info, const char **items, int n, int *sel, const char *footer);

void ui_message(const char *subtitle, int color, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
bool ui_confirm(const char *subtitle, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
bool ui_search_input(const char *title, char *out, size_t maxlen);

void ui_begin(const char *subtitle);
void ui_step(int color, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
bool ui_progress(const char *label, u64 done, u64 total);
void ui_progress_reset(void);
#endif
