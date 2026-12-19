#include "chikkadb.h"
#include <stddef.h>
#include <ctype.h>
#include <bson/bson.h>

static bool is_numeric(bson_type_t t) {
  return t == BSON_TYPE_DOUBLE || t == BSON_TYPE_INT32 || t == BSON_TYPE_INT64;
}

static double as_double(const bson_value_t *v) {
  switch (v->value_type) {
    case BSON_TYPE_DOUBLE:  return v->value.v_double;
    case BSON_TYPE_INT32:   return (double)v->value.v_int32;
    case BSON_TYPE_INT64:   return (double)v->value.v_int64;
    default:                return 0.0;
  }
}

static bool num_equal(const bson_value_t *a, const bson_value_t *b) {
  if (!is_numeric(a->value_type) || !is_numeric(b->value_type)) {
    return false;
  }

  if (a->value_type == BSON_TYPE_INT64 && b->value_type == BSON_TYPE_INT64) {
    return a->value.v_int64 == b->value.v_int64;
  }
  if (a->value_type == BSON_TYPE_INT32 && b->value_type == BSON_TYPE_INT32) {
    return a->value.v_int32 == b->value.v_int32;
  }
  return as_double(a) == as_double(b);
}

static bool val_equal(const bson_value_t *a, const bson_value_t *b) {
  if (!a || !b) return false;
  
  if (is_numeric(a->value_type) && is_numeric(b->value_type)) {
    return num_equal(a, b);
  }

  if (a->value_type != b->value_type) return false;

  switch (a->value_type) {
    case BSON_TYPE_NULL:
      return true;

    case BSON_TYPE_BOOL:
      return a->value.v_bool == b->value.v_bool;

    case BSON_TYPE_UTF8:
      return a->value.v_utf8.len == b->value.v_utf8.len &&
        memcmp(a->value.v_utf8.str, b->value.v_utf8.str, a->value.v_utf8.len) == 0;

    case BSON_TYPE_OID:
      return bson_oid_equal(&a->value.v_oid, &b->value.v_oid);

    default:
      return false;
    
  }
}

static int eval_match(const bson_t *doc, const bson_t *flt) {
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

    const bson_value_t *expected = bson_iter_value(&f_iter);
    const bson_value_t *actual = bson_iter_value(&d_iter);

    int matched = val_equal(actual, expected);
    if (!matched) {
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

  bson_error_t doc_err, flt_err;
  bson_t *bdoc = bson_new_from_json((const uint8_t *)doc, -1, &doc_err);
  bson_t *bflt = bson_new_from_json((const uint8_t *)filter, -1, &flt_err);

  int res;
  if (!bdoc || !bflt) {
    res = -1;
    goto end;
  }

  res = eval_match(bdoc, bflt);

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