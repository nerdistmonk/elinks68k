/* Tests of the plain-file localStorage store (js/localstorage-file.c). */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "elinks.h"

#include "js/localstorage-db.h"
#include "util/memory.h"

static int failures;

static void
check_value(char *db, const char *key, const char *want, int line)
{
	char *got = db_query_by_key(db, key);

	if (want ? !got || strcmp(got, want) : got != NULL) {
		fprintf(stderr, "line %d: key \"%s\": got %s%s%s, want %s%s%s\n",
			line, key, got ? "\"" : "", got ? got : "NULL", got ? "\"" : "",
			want ? "\"" : "", want ? want : "NULL", want ? "\"" : "");
		failures++;
	}
	mem_free_if(got);
}

static void
check_int(int got, int want, int line)
{
	if (got != want) {
		fprintf(stderr, "line %d: got %d, want %d\n", line, got, want);
		failures++;
	}
}

#define VALUE(k, v) check_value(db, k, v, __LINE__)
#define INT(g, w) check_int(g, w, __LINE__)

int
main(void)
{
	char db[] = "localstorage-test.db";
	FILE *f;

	remove(db);

	/* A missing file is an empty store. */
	INT(db_prepare_structure(db), 0);
	VALUE("a", NULL);
	INT(db_update_set(db, "a", "1"), 0);
	INT(db_delete_from(db, "a"), 0);

	/* setItem: update, else insert (as js/quickjs/localstorage.c does). */
	INT(db_insert_into(db, "a", "1"), 1);
	INT(db_insert_into(db, "multi line", "x\ny\n\n7 9\n"), 1);
	INT(db_insert_into(db, "", ""), 1);
	VALUE("a", "1");
	VALUE("multi line", "x\ny\n\n7 9\n");
	VALUE("", "");
	INT(db_update_set(db, "a", "two words"), 1);
	VALUE("a", "two words");
	VALUE("multi line", "x\ny\n\n7 9\n");

	/* removeItem. */
	INT(db_delete_from(db, "multi line"), 1);
	VALUE("multi line", NULL);
	VALUE("a", "two words");
	VALUE("", "");

	/* A damaged file reads as an error, not as partial data. */
	f = fopen(db, "ab");
	fputs("12 3\nshort", f);
	fclose(f);
	INT(db_prepare_structure(db), -1);
	VALUE("a", NULL);
	INT(db_insert_into(db, "b", "2"), -1);

	remove(db);
	if (failures) {
		fprintf(stderr, "%d failures\n", failures);
		return 1;
	}
	return 0;
}
