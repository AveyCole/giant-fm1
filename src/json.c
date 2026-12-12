// Giant FM-1: a small JSON reader (json.h).
#include "json.h"
#include <stdlib.h>
#include <string.h>

typedef struct { const char *p; int depth; } P;
static void ws(P *s) { while (*s->p == ' ' || *s->p == '\t' || *s->p == '\n' || *s->p == '\r') s->p++; }
static Json *node(int t) { Json *j = calloc(1, sizeof *j); if (j) j->type = t; return j; }
static void put_utf8(char **o, unsigned c) {
	char *q = *o;
	if (c < 0x80) *q++ = (char)c;
	else if (c < 0x800) { *q++ = (char)(0xc0 | c >> 6); *q++ = (char)(0x80 | (c & 63)); }
	else if (c < 0x10000) { *q++ = (char)(0xe0 | c >> 12); *q++ = (char)(0x80 | (c >> 6 & 63)); *q++ = (char)(0x80 | (c & 63)); }
	else { *q++ = (char)(0xf0 | c >> 18); *q++ = (char)(0x80 | (c >> 12 & 63)); *q++ = (char)(0x80 | (c >> 6 & 63)); *q++ = (char)(0x80 | (c & 63)); }
	*o = q;
}
static int hex4(const char *p) {
	int v = 0;
	for (int i = 0; i < 4; i++) {
		char c = p[i]; v <<= 4;
		if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
		else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else return -1;
	}
	return v;
}
static char *string(P *s) {   // at the opening quote
	const char *a = ++s->p;
	size_t n = 0;
	while (*s->p && *s->p != '"') { if (*s->p == '\\' && s->p[1]) s->p++; s->p++; n++; }
	if (*s->p != '"') return NULL;
	char *out = malloc(n * 4 + 1), *o = out;
	if (!out) return NULL;
	for (const char *q = a; q < s->p; q++) {
		if (*q != '\\') { *o++ = *q; continue; }
		q++;
		switch (*q) {
		case 'n': *o++ = '\n'; break; case 't': *o++ = '\t'; break; case 'r': *o++ = '\r'; break;
		case 'b': *o++ = '\b'; break; case 'f': *o++ = '\f'; break;
		case 'u': {
			int c = hex4(q + 1);
			if (c < 0) { *o++ = '?'; break; }
			q += 4;
			if (c >= 0xd800 && c < 0xdc00 && q[1] == '\\' && q[2] == 'u') {
				int lo = hex4(q + 3);
				if (lo >= 0xdc00 && lo < 0xe000) { c = 0x10000 + ((c - 0xd800) << 10) + (lo - 0xdc00); q += 6; }
			}
			put_utf8(&o, (unsigned)c);
			break;
		}
		default: *o++ = *q;
		}
	}
	*o = 0;
	s->p++;
	return out;
}
static Json *value(P *s) {
	ws(s);
	if (++s->depth > 64) return NULL;
	Json *j = NULL;
	char c = *s->p;
	if (c == '{' || c == '[') {
		bool obj = c == '{';
		j = node(obj ? J_OBJ : J_ARR);
		if (!j) return NULL;
		s->p++;
		Json **tail = &j->child;
		ws(s);
		if (*s->p == (obj ? '}' : ']')) s->p++;
		else for (;;) {
			char *key = NULL;
			if (obj) {
				ws(s);
				if (*s->p != '"' || !(key = string(s))) goto bad;
				ws(s);
				if (*s->p++ != ':') { free(key); goto bad; }
			}
			Json *v = value(s);
			if (!v) { free(key); goto bad; }
			v->key = key; *tail = v; tail = &v->next;
			ws(s);
			if (*s->p == ',') { s->p++; continue; }
			if (*s->p == (obj ? '}' : ']')) { s->p++; break; }
			goto bad;
		}
	} else if (c == '"') {
		j = node(J_STR);
		if (!j || !(j->str = string(s))) goto bad;
	} else if (!strncmp(s->p, "true", 4)) { j = node(J_BOOL); if (j) j->num = 1; s->p += 4; }
	else if (!strncmp(s->p, "false", 5)) { j = node(J_BOOL); s->p += 5; }
	else if (!strncmp(s->p, "null", 4)) { j = node(J_NULL); s->p += 4; }
	else if (c == '-' || (c >= '0' && c <= '9')) {
		char *e; double v = strtod(s->p, &e);
		if (e == s->p) return NULL;
		j = node(J_NUM); if (j) j->num = v; s->p = e;
	}
	s->depth--;
	return j;
bad:
	json_free(j);
	return NULL;
}
Json *json_parse(const char *text) { P s = { text, 0 }; return text ? value(&s) : NULL; }
void json_free(Json *j) {
	while (j) {
		Json *n = j->next;
		json_free(j->child);
		free(j->key); free(j->str); free(j);
		j = n;
	}
}
Json *json_get(const Json *o, const char *key) {
	if (!o || o->type != J_OBJ) return NULL;
	for (Json *c = o->child; c; c = c->next) if (c->key && !strcmp(c->key, key)) return c;
	return NULL;
}
const char *json_str(const Json *o, const char *key, const char *d) {
	Json *j = json_get(o, key);
	return j && j->type == J_STR ? j->str : d;
}
double json_num(const Json *o, const char *key, double d) {
	Json *j = json_get(o, key);
	return j && (j->type == J_NUM || j->type == J_BOOL) ? j->num : d;
}
