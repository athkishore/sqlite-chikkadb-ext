#include "chikkadb.h"
#include <stddef.h>

int cdb_match_eval(const char *doc, const char *filter) {
  (void)doc;
  (void)filter;
  return 1;
}

void cdb_match_sql(
  sqlite3_context *ctx,
  int argc,
  sqlite3_value **argv
) {
  const char *doc = NULL;
  const char *filter = NULL;

  if (argc != 2) {
    sqlite3_result_error(ctx, "chikkadb_match expects 2 arguments", -1);
    return;
  }

  if (sqlite3_value_type(argv[0]) != SQLITE_NULL) {
    doc = (const char *)sqlite3_value_text(argv[0]);
  }

  if (sqlite3_value_type(argv[1]) != SQLITE_NULL) {
    filter = (const char *)sqlite3_value_text(argv[1]);
  }

  sqlite3_result_int(ctx, cdb_match_eval(doc, filter));
}