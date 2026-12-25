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

#include <wiiuse/wpad.h>
#include <ogc/console.h>
#include <ogc/lwp_watchdog.h>
#include <unistd.h>
#include <string.h>
#include "ui.h"
#include "bgm.h"
#include "net.h"

extern const u8 g_font_terminus[4096];
static ConsoleFont s_font_modern = { (u8 *)g_font_terminus, 0, 256 };
static ConsoleFont s_font_classic;
static bool s_has_classic = false;
static int s_current_font = FONT_MODERN;

typedef struct {
	const char *name;
	int fg, bg, bold;
	int accent, accent_bold;
	int dim, dim_bold;
	int good, bad;
	int hl_fg, hl_bg, hl_bold;
	u32 yuv;
	int all_tag;
} Theme;

static const Theme themes[] = { // dark theme best theme, trust me
	{ "Dark",          37, 40, 1, 36, 1, 37, 0, 32, 31, 37, 44, 1, COLOR_BLACK,  36 },
	{ "bsod",     37, 44, 1, 36, 1, 36, 0, 32, 31, 34, 47, 0, COLOR_BLUE,   37 },
	{ "opsec hacker mode",32, 40, 0, 32, 1, 32, 0, 32, 31, 30, 42, 0, COLOR_BLACK,  32 },
	{ "Amber",         33, 40, 0, 33, 1, 33, 0, 32, 31, 30, 43, 0, COLOR_BLACK,  33 },
	{ "Light",         30, 47, 0, 34, 0, 30, 1, 32, 31, 37, 44, 1, COLOR_WHITE,  30 },
};
#define NTHEMES ((int)(sizeof(themes) / sizeof(themes[0])))

static GXRModeObj *rmode;
static void *xfb;
static int cols = 80, rows = 30;
static const Theme *th = &themes[0];
static int g_row = 4;

int ui_theme_count(void) { return NTHEMES; }
const char *ui_theme_name(int i) { return themes[(i % NTHEMES + NTHEMES) % NTHEMES].name; }
int ui_cols(void) { return cols; }
int ui_rows(void) { return rows; }

void ui_set_font(int font_type)
{
	PrintConsole *con = consoleGetDefault();
	if (!s_has_classic && con) {
		s_font_classic = con->font;
		s_has_classic = true;
	}
	s_current_font = font_type;
	if (font_type == FONT_MODERN) {
		consoleSetFont(NULL, &s_font_modern);
	} else if (s_has_classic) {
		consoleSetFont(NULL, &s_font_classic);
	}
}

int ui_get_font(void)
{
	return s_current_font;
}

static void sgr(int fg, int bg, int bold)
{
	printf("\x1b[0m\x1b[%dm\x1b[%dm", fg, bg);
	if (bold) printf("\x1b[1m");
}

void ui_color(int which)
{
	switch (which) {
		case C_ACCENT: sgr(th->accent, th->bg, th->accent_bold); break;
		case C_DIM: sgr(th->dim, th->bg, th->dim_bold); break;
		case C_GOOD: sgr(th->good, th->bg, 1); break;
		case C_BAD: sgr(th->bad, th->bg, 1); break;
		case C_HL: sgr(th->hl_fg, th->hl_bg, th->hl_bold); break;
		default: sgr(th->fg, th->bg, th->bold); break;
	}
}

void ui_at(int row, int col) { printf("\x1b[%d;%dH", row, col); }

void ui_apply_theme(int idx)
{
	th = &themes[(idx % NTHEMES + NTHEMES) % NTHEMES];
	VIDEO_ClearFrameBuffer(rmode, xfb, th->yuv);
	ui_clear();
}

void ui_clear(void)
{
	char line[200];
	int w = cols - 1 < 199 ? cols - 1 : 199;
	memset(line, ' ', w);
	line[w] = 0;
	ui_color(C_TEXT);
	for (int r = 1; r <= rows; r++) {
		ui_at(r, 1);
		fputs(line, stdout);
	}
	ui_at(1, 1);
	fflush(stdout);
}

void ui_init(void)
{
	VIDEO_Init();
	rmode = VIDEO_GetPreferredMode(NULL);
	xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
	VIDEO_Configure(rmode);
	VIDEO_SetNextFramebuffer(xfb);
	VIDEO_SetBlack(FALSE);
	VIDEO_Flush();
	VIDEO_WaitVSync();
	if (rmode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
	console_init(xfb, 24, 24, rmode->fbWidth - 48, rmode->xfbHeight - 48, rmode->fbWidth * VI_DISPLAY_PIX_SZ);
	CON_GetMetrics(&cols, &rows);

	PrintConsole *con = consoleGetDefault();
	if (con) {
		s_font_classic = con->font;
		s_has_classic = true;
	}
	ui_set_font(FONT_MODERN);

	WPAD_Init();
	PAD_Init();
}

void ui_exit(void)
{
	bgm_shutdown();
	ui_clear();
	ui_print_at(3, 2, C_TEXT, "Exiting NUScracker...");
	fflush(stdout);
	VIDEO_WaitVSync();
	exit(0);
}

static u32 s_held_dir = 0;
static int s_hold_count = 0;

u32 ui_scan(void)
{
	WPAD_ScanPads();
	PAD_ScanPads();
	u32 w = WPAD_ButtonsDown(0);
	u32 p = PAD_ButtonsDown(0);
	u32 wh = WPAD_ButtonsHeld(0);
	u32 ph = PAD_ButtonsHeld(0);

	u32 r = 0;
	if ((w & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP)) || (p & PAD_BUTTON_UP)) r |= UI_UP;
	if ((w & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN)) || (p & PAD_BUTTON_DOWN)) r |= UI_DOWN;
	if ((w & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT)) || (p & PAD_BUTTON_LEFT)) r |= UI_LEFT;
	if ((w & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT)) || (p & PAD_BUTTON_RIGHT)) r |= UI_RIGHT;
	if ((w & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)) || (p & PAD_BUTTON_A)) r |= UI_A;
	if ((w & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) || (p & PAD_BUTTON_B)) r |= UI_B;
	if ((w & (WPAD_BUTTON_HOME | WPAD_CLASSIC_BUTTON_HOME)) || (p & PAD_BUTTON_START)) r |= UI_HOME;
	if ((w & (WPAD_BUTTON_PLUS | WPAD_CLASSIC_BUTTON_PLUS)) || (p & PAD_TRIGGER_R)) r |= UI_PLUS;
	if ((w & (WPAD_BUTTON_MINUS | WPAD_CLASSIC_BUTTON_MINUS)) || (p & PAD_TRIGGER_L)) r |= UI_MINUS;
	if ((w & (WPAD_BUTTON_1 | WPAD_CLASSIC_BUTTON_X)) || (p & PAD_BUTTON_X)) r |= UI_1;
	if ((w & (WPAD_BUTTON_2 | WPAD_CLASSIC_BUTTON_Y)) || (p & PAD_BUTTON_Y)) r |= UI_2;

	u32 dir_held = 0;
	if ((wh & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP)) || (ph & PAD_BUTTON_UP)) dir_held = UI_UP;
	else if ((wh & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN)) || (ph & PAD_BUTTON_DOWN)) dir_held = UI_DOWN;
	else if ((wh & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT)) || (ph & PAD_BUTTON_LEFT)) dir_held = UI_LEFT;
	else if ((wh & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT)) || (ph & PAD_BUTTON_RIGHT)) dir_held = UI_RIGHT;

	if (dir_held) {
		if (dir_held == s_held_dir) {
			s_hold_count++;
			if (s_hold_count >= 14) {
				int repeat_rate = 4;
				if (s_hold_count > 60) repeat_rate = 1;
				else if (s_hold_count > 28) repeat_rate = 2;
				if ((s_hold_count - 14) % repeat_rate == 0) {
					r |= dir_held;
				}
			}
		} else {
			s_held_dir = dir_held;
			s_hold_count = 0;
		}
	} else {
		s_held_dir = 0;
		s_hold_count = 0;
	}

	return r;
}

u32 ui_wait(void)
{
	for (;;) {
		u32 r = ui_scan();
		if (r & UI_HOME) ui_exit();
		if (r) return r;
		VIDEO_WaitVSync();
	}
}

void ui_print_at(int row, int col, int color, const char *fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	ui_color(color);
	ui_at(row, col);
	fputs(buf, stdout);
}

static void fill_row(int row, int color)
{
	char line[200];
	int w = cols - 1 < 199 ? cols - 1 : 199;
	memset(line, ' ', w);
	line[w] = 0;
	ui_color(color);
	ui_at(row, 1);
	fputs(line, stdout);
}

void ui_header(const char *subtitle)
{
	fill_row(1, C_TEXT);
	ui_print_at(1, 2, C_ACCENT, "NUScracker");
	ui_print_at(1, 13, C_DIM, "v%s", NC_VERSION);
	if (subtitle && *subtitle) ui_print_at(1, 20, C_TEXT, "| %.*s", cols - 24, subtitle);
	ui_color(C_DIM);
	ui_at(2, 1);
	for (int i = 0; i < cols - 1; i++) putchar('-');
}

void ui_footer(const char *text)
{
	ui_color(C_DIM);
	ui_at(rows - 1, 1);
	for (int i = 0; i < cols - 1; i++) putchar('-');
	fill_row(rows, C_DIM);
	if (text) ui_print_at(rows, 2, C_DIM, "%.*s", cols - 3, text);
	fflush(stdout);
}

int ui_wrap(int row, int col, int color, const char *text)
{
	int width = cols - col - 1;
	const char *p = text;
	ui_color(color);
	while (*p && row < rows - 1) {
		int len = 0, last_space = -1;
		while (p[len] && p[len] != '\n' && len < width) {
			if (p[len] == ' ') last_space = len;
			len++;
		}
		int cut = len;
		if (p[len] && p[len] != '\n' && last_space > 0) cut = last_space;
		ui_at(row++, col);
		printf("%.*s", cut, p);
		p += cut;
		if (*p == '\n' || *p == ' ') p++;
	}
	return row;
}

int ui_list(const char *subtitle, const char *info, int count, ui_item_fn fn, void *ctx,
			int *sel, const char *footer, bool lr, u32 *key)
{
	int s = sel ? *sel : 0;
	if (s >= count) s = count - 1;
	if (s < 0) s = 0;
	int top = 0;
	int first = info ? 4 : 3;
	int vis = rows - 2 - first;
	if (vis < 3) vis = 3;
	bool full_redraw = true;

	for (;;) {
		if (s < top) top = s;
		if (s >= top + vis) top = s - vis + 1;

		if (full_redraw) {
			ui_clear();
			ui_header(subtitle);
			if (info) ui_print_at(3, 2, C_DIM, "%.*s", cols - 4, info);
			ui_footer(footer);
			full_redraw = false;
		}

		for (int i = 0; i < vis; i++) {
			int idx = top + i;
			int row = first + i;
			if (idx >= count) {
				fill_row(row, C_TEXT);
				continue;
			}
			UiItem it;
			memset(&it, 0, sizeof(it));
			fn(ctx, idx, &it);
			bool on = (idx == s);
			fill_row(row, on ? C_HL : C_TEXT);
			ui_color(on ? C_HL : C_TEXT);
			ui_at(row, 2);
			printf("%s", on ? "> " : "  ");
			int x = 4;
			if (it.tag[0]) {
				if (on) ui_color(C_HL);
				else sgr(it.tag_color, th->bg, 1);
				ui_at(row, x);
				printf("[%s]", it.tag);
				x += (int)strlen(it.tag) + 3;
				ui_color(on ? C_HL : C_TEXT);
			}
			int rlen = (int)strlen(it.right);
			int room = cols - x - 2 - (rlen ? rlen + 1 : 0);
			if (room < 4) room = 4;
			ui_at(row, x);
			printf("%.*s", room, it.text);
			if (rlen) {
				ui_color(on ? C_HL : C_DIM);
				ui_at(row, cols - 1 - rlen);
				printf("%s", it.right);
			}
		}

		if (count > 0) {
			ui_print_at(rows - 2, cols - 15, C_DIM, "%4d / %-4d", s + 1, count);
		} else {
			ui_print_at(rows - 2, cols - 15, C_DIM, "   0 / 0   ");
		}
		fflush(stdout);

		u32 k = ui_wait();
		if (k & UI_UP) { if (s > 0) s--; else s = count ? count - 1 : 0; }
		else if (k & UI_DOWN) { if (s < count - 1) s++; else s = 0; }
		else if ((k & UI_LEFT) && !lr) { s -= vis; if (s < 0) s = 0; }
		else if ((k & UI_RIGHT) && !lr) { s += vis; if (s > count - 1) s = count ? count - 1 : 0; }
		else if (k & UI_MINUS) { s -= 10; if (s < 0) s = 0; }
		else if (k & UI_PLUS) { s += 10; if (s > count - 1) s = count ? count - 1 : 0; }
		else if (k & (UI_1 | UI_2)) {
			if (sel) *sel = s;
			if (key) *key = (k & (UI_1 | UI_2));
			return s;
		}
		else if (k & UI_A) {
			if (sel) *sel = s;
			if (key) *key = UI_A;
			return s;
		}
		else if (lr && (k & (UI_LEFT | UI_RIGHT))) {
			if (sel) *sel = s;
			if (key) *key = k & (UI_LEFT | UI_RIGHT);
			return s;
		}
		else if (k & UI_B) {
			if (sel) *sel = s;
			return -1;
		}
	}
}

typedef struct { const char **items; } MenuCtx;
static void menu_item(void *c, int i, UiItem *o)
{
	snprintf(o->text, sizeof(o->text), "%s", ((MenuCtx *)c)->items[i]);
}

int ui_menu(const char *subtitle, const char *info, const char **items, int n, int *sel, const char *footer)
{
	MenuCtx c = { items };
	return ui_list(subtitle, info, n, menu_item, &c, sel, footer ? footer : "A: select   B: back   HOME: exit", false, NULL);
}

void ui_message(const char *subtitle, int color, const char *fmt, ...)
{
	char buf[700];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	ui_clear();
	ui_header(subtitle);
	ui_wrap(4, 3, color, buf);
	ui_footer("Press A to continue");
	fflush(stdout);
	for (;;) {
		u32 k = ui_wait();
		if (k & (UI_A | UI_B)) break;
	}
}

bool ui_confirm(const char *subtitle, const char *fmt, ...)
{
	char buf[700];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	ui_clear();
	ui_header(subtitle);
	ui_wrap(4, 3, C_TEXT, buf);
	ui_footer("A: yes   B: no");
	fflush(stdout);
	for (;;) {
		u32 k = ui_wait();
		if (k & UI_A) return true;
		if (k & UI_B) return false;
	}
}

bool ui_search_input(const char *title, char *out, size_t maxlen)
{
	char buf[64];
	if (out && out[0]) snprintf(buf, sizeof(buf), "%s", out);
	else buf[0] = 0;

	static const char *keys[5][9] = { // worst keyboard ever but it works
		{ "A", "B", "C", "D", "E", "F", "G", "H", "I" },
		{ "J", "K", "L", "M", "N", "O", "P", "Q", "R" },
		{ "S", "T", "U", "V", "W", "X", "Y", "Z", "0" },
		{ "1", "2", "3", "4", "5", "6", "7", "8", "9" },
		{ "SPACE", "BACK", "CLEAR", "-", "_", ".", ":", "SEARCH", "CANCEL" }
	};

	int cur_r = 0, cur_c = 0;
	bool redraw = true;

	for (;;) {
		if (redraw) {
			ui_clear();
			ui_header(title);

			int box_y = 4;
			ui_print_at(box_y, 4, C_ACCENT, "Search query:");
			fill_row(box_y + 1, C_TEXT);
			ui_color(C_HL);
			ui_at(box_y + 1, 4);
			printf(" [ %-44s ] ", buf);

			int kbd_y = 8;
			int kbd_x = (cols - 9 * 8) / 2;
			if (kbd_x < 0) kbd_x = 0;
			for (int r = 0; r < 5; r++) {
				int col_x = kbd_x;
				for (int c = 0; c < 9; c++) {
					bool sel = (r == cur_r && c == cur_c);
					const char *k = keys[r][c];
					ui_at(kbd_y + r * 2, col_x);
					if (sel) {
						ui_color(C_HL);
						printf(">%-6s<", k);
					} else {
						ui_color(C_TEXT);
						printf("[%-6s]", k);
					}
					col_x += 8;
				}
			}

			ui_footer("D-Pad: Move   A: Type   B: Backspace   +: Search   HOME: Exit");
			fflush(stdout);
			redraw = false;
		}

		u32 k = ui_wait();
		if (k & UI_UP) {
			cur_r = (cur_r > 0) ? cur_r - 1 : 4;
			redraw = true;
		} else if (k & UI_DOWN) {
			cur_r = (cur_r < 4) ? cur_r + 1 : 0;
			redraw = true;
		} else if (k & UI_LEFT) {
			cur_c = (cur_c > 0) ? cur_c - 1 : 8;
			redraw = true;
		} else if (k & UI_RIGHT) {
			cur_c = (cur_c < 8) ? cur_c + 1 : 0;
			redraw = true;
		} else if (k & UI_PLUS) {
			snprintf(out, maxlen, "%s", buf);
			return true;
		} else if (k & UI_MINUS) {
			buf[0] = 0;
			redraw = true;
		} else if (k & UI_B) {
			size_t l = strlen(buf);
			if (l > 0) {
				buf[l - 1] = 0;
				redraw = true;
			} else {
				return false;
			}
		} else if (k & UI_A) {
			const char *key = keys[cur_r][cur_c];
			if (!strcmp(key, "SEARCH")) {
				snprintf(out, maxlen, "%s", buf);
				return true;
			} else if (!strcmp(key, "CANCEL")) {
				return false;
			} else if (!strcmp(key, "CLEAR")) {
				buf[0] = 0;
				redraw = true;
			} else if (!strcmp(key, "BACK")) {
				size_t l = strlen(buf);
				if (l > 0) {
					buf[l - 1] = 0;
					redraw = true;
				}
			} else if (!strcmp(key, "SPACE")) {
				size_t l = strlen(buf);
				if (l + 1 < sizeof(buf) - 1 && l + 1 < maxlen) {
					buf[l] = ' ';
					buf[l + 1] = 0;
					redraw = true;
				}
			} else {
				size_t l = strlen(buf);
				if (l + strlen(key) < sizeof(buf) - 1 && l + strlen(key) < maxlen) {
					strcat(buf, key);
					redraw = true;
				}
			}
		}
	}
}

static void ui_retry_notice(int attempt, int max, const char *reason)
{
	fill_row(rows - 5, C_TEXT);
	ui_print_at(rows - 5, 2, C_BAD, "%.*s", cols - 4, reason && reason[0] ? reason : "download failed");
	fill_row(rows - 4, C_TEXT);
	ui_print_at(rows - 4, 2, C_ACCENT, "Retrying (%d/%d) ...", attempt, max);
	fflush(stdout);
}

void ui_begin(const char *subtitle)
{
	net_set_retry_notify(ui_retry_notice);
	ui_clear();
	ui_header(subtitle);
	ui_footer("Hold B to cancel a download");
	g_row = 4;
	ui_progress_reset();
}

void ui_step(int color, const char *fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (g_row > rows - 6) {
		for (int r = 4; r <= rows - 6; r++) fill_row(r, C_TEXT);
		g_row = 4;
	}
	ui_print_at(g_row++, 2, color, "%.*s", cols - 4, buf);
	fflush(stdout);
}

static u64 pr_last = 0, pr_start = 0;
void ui_progress_reset(void) { pr_last = 0; pr_start = gettime(); }

bool ui_progress(const char *label, u64 done, u64 total)
{
	u64 now = gettime();
	bool final = (total && done >= total);
	if (done == 0) pr_start = now;
	if (final || ticks_to_millisecs(now - pr_last) > 150) {
		pr_last = now;
		int barw = cols - 20;
		if (barw > 60) barw = 60;
		int pct = total ? (int)((done * 100) / total) : 0;
		int fillw = total ? (int)((done * barw) / total) : 0;
		u64 ms = ticks_to_millisecs(now - pr_start);
		u32 kbps = ms ? (u32)((done * 1000ULL) / (ms * 1024ULL)) : 0;

		fill_row(rows - 4, C_TEXT);
		fill_row(rows - 3, C_TEXT);
		ui_print_at(rows - 4, 2, C_ACCENT, "%.*s", cols - 4, label);
		ui_color(C_TEXT);
		ui_at(rows - 3, 2);
		putchar('[');
		ui_color(C_GOOD);
		for (int i = 0; i < barw; i++) putchar(i < fillw ? '#' : ' ');
		ui_color(C_TEXT);
		putchar(']');
		if (total) printf(" %3d%%", pct);
		else printf(" %u KB", (u32)(done / 1024));
		ui_color(C_DIM);
		printf(" %u KB/s", kbps);
		fflush(stdout);
	}
	WPAD_ScanPads();
	PAD_ScanPads();
	if ((WPAD_ButtonsHeld(0) & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) || (PAD_ButtonsHeld(0) & PAD_BUTTON_B)) return false;
	return true;
}
