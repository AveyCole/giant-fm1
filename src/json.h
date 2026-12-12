// Giant FM-1: a small JSON reader (for the Firmware Hub's catalog): the whole text into a tree of nodes.
#pragma once
#include <stdbool.h>
enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };
typedef struct Json {
	int type;
	char *key;               // in an object: its name
	char *str;               // J_STR: the text (UTF-8, unescaped)
	double num;              // J_NUM, J_BOOL (1/0)
	struct Json *child, *next;
} Json;
Json *json_parse(const char *text);            // NULL: not JSON
void json_free(Json *j);
Json *json_get(const Json *obj, const char *key);
const char *json_str(const Json *obj, const char *key, const char *dflt);   // a string member (or dflt)
double json_num(const Json *obj, const char *key, double dflt);
