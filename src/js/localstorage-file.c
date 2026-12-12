/* The localstorage database helper, kept in a plain file (for systems
 * without sqlite, such as Mac OS).
 *
 * Same interface and behaviour as localstorage-db.c: each call reads the
 * whole file, and calls that change it write it back. The file is a list
 * of records "<key length> <value length>\n<key><value>\n", so keys and
 * values may hold any bytes but NUL. It is rewritten through a temporary
 * file and rename(), so an interrupted write leaves the old contents. */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "elinks.h"

#include "js/localstorage-db.h"
#include "util/memory.h"
#include "util/string.h"

struct ls_item {
	char *key;
	char *value;
};

struct ls_db {
	struct ls_item *items;
	int count;
};

static void
ls_free(struct ls_db *db)
{
	int i;

	for (i = 0; i < db->count; i++) {
		mem_free(db->items[i].key);
		mem_free(db->items[i].value);
	}
	mem_free_if(db->items);
	db->items = NULL;
	db->count = 0;
}

/* Reads up to @len bytes and NUL-terminates them. */
static char *
ls_read_string(FILE *f, unsigned long len)
{
	char *s = (char *)mem_alloc(len + 1);

	if (!s) return NULL;
	if (fread(s, 1, len, f) != len) {
		mem_free(s);
		return NULL;
	}
	s[len] = '\0';
	return s;
}

/* 0 on success, also for a missing file (an empty store); -1 if the file
 * cannot be read or is damaged. */
static int
ls_load(const char *db_name, struct ls_db *db)
{
	FILE *f = fopen(db_name, "rb");
	unsigned long klen, vlen;

	db->items = NULL;
	db->count = 0;
	if (!f) return 0;

	while (fscanf(f, "%lu %lu", &klen, &vlen) == 2) {
		struct ls_item *items;
		char *key, *value;

		if (fgetc(f) != '\n') goto bad;
		key = ls_read_string(f, klen);
		if (!key) goto bad;
		value = ls_read_string(f, vlen);
		if (!value) {
			mem_free(key);
			goto bad;
		}
		items = (struct ls_item *)mem_realloc(db->items,
			(db->count + 1) * sizeof(*items));
		if (!items || fgetc(f) != '\n') {
			mem_free(key);
			mem_free(value);
			if (items) db->items = items;
			goto bad;
		}
		db->items = items;
		db->items[db->count].key = key;
		db->items[db->count].value = value;
		db->count++;
	}
	if (!feof(f)) goto bad;
	fclose(f);
	return 0;

bad:
	fclose(f);
	ls_free(db);
	return -1;
}

static int
ls_save(const char *db_name, struct ls_db *db)
{
	char *tmp = straconcat(db_name, ".new", (char *)NULL);
	FILE *f;
	int i, ok;

	if (!tmp) return -1;
	f = fopen(tmp, "wb");
	if (!f) {
		mem_free(tmp);
		return -1;
	}
	ok = 1;
	for (i = 0; ok && i < db->count; i++) {
		size_t klen = strlen(db->items[i].key);
		size_t vlen = strlen(db->items[i].value);

		ok = fprintf(f, "%lu %lu\n", (unsigned long)klen,
			     (unsigned long)vlen) > 0
		     && fwrite(db->items[i].key, 1, klen, f) == klen
		     && fwrite(db->items[i].value, 1, vlen, f) == vlen
		     && fputc('\n', f) != EOF;
	}
	if (fclose(f) != 0) ok = 0;
	if (!ok || rename(tmp, db_name) != 0) {
		remove(tmp);
		ok = 0;
	}
	mem_free(tmp);
	return ok ? 0 : -1;
}

int
db_prepare_structure(char *db_name)
{
	ELOG
	struct ls_db db;

	if (ls_load(db_name, &db)) return -1;
	ls_free(&db);
	return 0;
}

int
db_delete_from(char *db_name, const char *key)
{
	ELOG
	struct ls_db db;
	int i, j, removed;

	if (ls_load(db_name, &db)) return -1;
	for (i = j = 0; i < db.count; i++) {
		if (!strcmp(db.items[i].key, key)) {
			mem_free(db.items[i].key);
			mem_free(db.items[i].value);
		} else {
			db.items[j++] = db.items[i];
		}
	}
	removed = db.count - j;
	db.count = j;
	if (removed && ls_save(db_name, &db)) removed = -1;
	ls_free(&db);
	return removed;
}

int
db_insert_into(char *db_name, const char *key, const char *value)
{
	ELOG
	struct ls_db db;
	struct ls_item *items;
	char *k, *v;
	int ret = -1;

	if (ls_load(db_name, &db)) return -1;
	k = stracpy(key);
	v = stracpy(value);
	items = (k && v) ? (struct ls_item *)mem_realloc(db.items,
		(db.count + 1) * sizeof(*items)) : NULL;
	if (items) {
		db.items = items;
		db.items[db.count].key = k;
		db.items[db.count].value = v;
		db.count++;
		ret = ls_save(db_name, &db) ? -1 : 1;
	} else {
		mem_free_if(k);
		mem_free_if(v);
	}
	ls_free(&db);
	return ret;
}

int
db_update_set(char *db_name, const char *key, const char *value)
{
	ELOG
	struct ls_db db;
	int i, changed = 0;

	if (ls_load(db_name, &db)) return -1;
	for (i = 0; i < db.count; i++) {
		char *v;

		if (strcmp(db.items[i].key, key)) continue;
		v = stracpy(value);
		if (!v) {
			ls_free(&db);
			return -1;
		}
		mem_free(db.items[i].value);
		db.items[i].value = v;
		changed++;
	}
	if (changed && ls_save(db_name, &db)) changed = -1;
	ls_free(&db);
	return changed;
}

char *
db_query_by_key(char *db_name, const char *key)
{
	ELOG
	struct ls_db db;
	char *result = NULL;
	int i;

	if (ls_load(db_name, &db)) return NULL;
	for (i = 0; i < db.count; i++) {
		if (!strcmp(db.items[i].key, key)) {
			result = stracpy(db.items[i].value);
			break;
		}
	}
	ls_free(&db);
	return result;
}
