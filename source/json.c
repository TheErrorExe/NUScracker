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

#include <stdlib.h>
#include <string.h>
#include "json.h"

typedef struct { const char *s; int depth; int err; } P;

static void ws(P *p)
{
	while (*p->s == ' ' || *p->s == '\n' || *p->s == '\r' || *p->s == '\t') p->s++;
	if ((unsigned char)p->s[0] == 0xEF && (unsigned char)p->s[1] == 0xBB && (unsigned char)p->s[2] == 0xBF) p->s += 3;
}

static char *parse_str(P *p)
{
	size_t cap = 32, n = 0;
	char *o = malloc(cap);
	if (!o) { p->err = 1; return NULL; }
	p->s++;
	while (*p->s && *p->s != '"') {
		char c = *p->s++;
		if (c == '\\' && *p->s) {
			c = *p->s++;
			switch (c) {
			case 'n': c = '\n'; break;
			case 't': c = '\t'; break;
			case 'r': c = '\r'; break;
			case 'b': case 'f': c = ' '; break;
			case 'u': {
				unsigned v = 0;
				for (int i = 0; i < 4 && *p->s; i++) {
					char h = *p->s++;
					v = v * 16 + (h <= '9' ? h - '0' : (h | 32) - 'a' + 10);
				}
				c = v < 128 ? (char)v : '?';
				break;
			}
			default: break;
			}
		}
		if (n + 2 > cap) {
			cap *= 2;
			char *t = realloc(o, cap);
			if (!t) { free(o); p->err = 1; return NULL; }
			o = t;
		}
		o[n++] = c;
	}
	if (*p->s == '"') p->s++;
	o[n] = 0;
	return o;
}

static int parse_value(P *p, JNode *out);

static int append(JNode *parent, JNode *child)
{
	JNode *t = realloc(parent->kids, sizeof(JNode) * (parent->n + 1));
	if (!t) return 0;
	parent->kids = t;
	parent->kids[parent->n++] = *child;
	return 1;
}

static int parse_value(P *p, JNode *out)
{
	memset(out, 0, sizeof(*out));
	ws(p);
	if (p->depth > 32) return 0;
	char c = *p->s;
	if (c == '{' || c == '[') {
		int obj = (c == '{');
		out->type = obj ? J_OBJ : J_ARR;
		p->s++;
		p->depth++;
		ws(p);
		if (*p->s == (obj ? '}' : ']')) { p->s++; p->depth--; return 1; }
		for (;;) {
			JNode kid;
			char *key = NULL;
			ws(p);
			if (obj) {
				if (*p->s != '"') return 0;
				key = parse_str(p);
				if (!key) return 0;
				ws(p);
				if (*p->s != ':') { free(key); return 0; }
				p->s++;
			}
			if (!parse_value(p, &kid)) { free(key); return 0; }
			kid.key = key;
			if (!append(out, &kid)) { json_free(&kid); return 0; }
			ws(p);
			if (*p->s == ',') { p->s++; continue; }
			if (*p->s == (obj ? '}' : ']')) { p->s++; break; }
			return 0;
		}
		p->depth--;
		return 1;
	}
	if (c == '"') {
		out->type = J_STR;
		out->str = parse_str(p);
		return out->str != NULL;
	}
	if (!strncmp(p->s, "true", 4)) { out->type = J_BOOL; out->b = 1; p->s += 4; return 1; }
	if (!strncmp(p->s, "false", 5)) { out->type = J_BOOL; out->b = 0; p->s += 5; return 1; }
	if (!strncmp(p->s, "null", 4)) { out->type = J_NULL; p->s += 4; return 1; }
	if (c == '-' || (c >= '0' && c <= '9')) {
		char *end;
		out->type = J_NUM;
		out->num = strtod(p->s, &end);
		if (end == p->s) return 0;
		p->s = end;
		return 1;
	}
	return 0;
}

JNode *json_parse(const char *text)
{
	P p = { text, 0, 0 };
	JNode *root = malloc(sizeof(JNode));
	if (!root) return NULL;
	if (!parse_value(&p, root) || p.err) {
		json_free(root);
		free(root);
		return NULL;
	}
	return root;
}

static void free_inner(JNode *n)
{
	free(n->key);
	free(n->str);
	for (int i = 0; i < n->n; i++) free_inner(&n->kids[i]);
	free(n->kids);
}

void json_free(JNode *n)
{
	if (!n) return;
	free_inner(n);
	n->key = NULL; n->str = NULL; n->kids = NULL; n->n = 0;
}

const JNode *json_get(const JNode *obj, const char *key)
{
	if (!obj || obj->type != J_OBJ) return NULL;
	for (int i = 0; i < obj->n; i++)
		if (obj->kids[i].key && !strcmp(obj->kids[i].key, key)) return &obj->kids[i];
	return NULL;
}
