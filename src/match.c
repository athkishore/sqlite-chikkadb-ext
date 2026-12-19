#include "chikkadb.h"
#include <stddef.h>
#include <bson/bson.h>

static int eval_expr(const bson_t *doc, const bson_t *flt) {
  int res;
  
  bson_iter_t f_iter;
  if (!bson_iter_init(&f_iter, flt)) {
    res = -1;
    goto end;
  }
  while (bson_iter_next(&f_iter)) {
    const char *key = bson_iter_key(&f_iter);
    bson_iter_t d_iter;
    bool found = bson_iter_init_find(&d_iter, doc, key);
    if (!found) {
      res = 0;
      goto end;
    }
  }

  res = 1;

end:
  return res;
}

static bool starts_with_object_brace(const char *s) {
  if (!s) return false;
  while (*s && isspace((unsigned char)*s)) s++;
  return *s == '{';
}

int cdb_match_eval(const char *doc, const char *filter) {
  if (!doc || !filter) return -1;

  if (!starts_with_object_brace(doc) || !starts_with_object_brace(filter)) {
    return -1;
  }

  bson_error_t err;
  bson_t *bdoc = bson_new_from_json((const uint8_t *)doc, -1, &err);
  bson_t *bflt = bson_new_from_json((const uint8_t *)filter, -1, &err);

  int res;
  if (!bdoc || !bflt) {
    res = -1;
    goto end;
  }

  res = eval_expr(bdoc, bflt);

end:
  bson_destroy(bdoc);
  bson_destroy(bflt);
  return res;
}

#ifndef CHIKKADB_NO_SQLITE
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

  int matched = cdb_match_eval(doc, filter);
  if (matched < 0) {
    sqlite3_result_error(ctx, "invalid document or filter", -1);
    return;
  }

  sqlite3_result_int(ctx, matched ? 1 : 0);
}
#endif /* CHIKKADB_NO_SQLITE */