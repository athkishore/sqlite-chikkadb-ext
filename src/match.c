#include "chikkadb.h"
#include <stddef.h>
#include <ctype.h>
#include <bson/bson.h>

typedef enum {
  FILTER_EXPR_FIELD,
  FILTER_EXPR_AND,
  FILTER_EXPR_OR,
  FILTER_EXPR_NOT
} FilterExprKind;

typedef struct FilterExpr FilterExpr;

typedef enum {
  FILTER_OP_EQ,
  FILTER_OP_EXISTS
} FilterOp;

typedef struct {
  FilterOp op;
  bson_value_t operand;
} FilterCond;

struct FilterExpr {
  FilterExprKind kind;
  union {
    struct {
      char *path;
      FilterCond *cond;
    } field;
    struct {
      FilterExpr **items;
      size_t count;
    } list;
    struct {
      FilterExpr *child;
    } not_expr;
  } as;
};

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

static void ir_expr_free(FilterExpr *e) {
  if (!e) return;
  if (e->kind == FILTER_EXPR_FIELD) {
    bson_free(e->as.field.path);
    
    if (e->as.field.cond) {
      bson_value_destroy(&e->as.field.cond->operand);
      bson_free(e->as.field.cond);
    }
  } else if (e->kind == FILTER_EXPR_AND || e->kind == FILTER_EXPR_OR) {
    for (size_t i = 0; i < e->as.list.count; i++) {
      ir_expr_free(e->as.list.items[i]);
    }
    bson_free(e->as.list.items);
  } else if (e->kind == FILTER_EXPR_NOT) {
    ir_expr_free(e->as.not_expr.child);
  }
  bson_free(e);
}

static FilterExpr *compile_filter_expr(const bson_t *flt);

static FilterExpr *compile_filter_expr_list(const bson_iter_t *arr_it, FilterExprKind kind) {
  size_t cap = 4, count = 0;
  FilterExpr **items = bson_malloc(cap * sizeof(*items));

  if (!BSON_ITER_HOLDS_ARRAY(arr_it)) goto fail;
  
  bson_iter_t elem;
  if (!bson_iter_recurse(arr_it, &elem)) goto fail;

  while (bson_iter_next(&elem)) {
    if (!BSON_ITER_HOLDS_DOCUMENT(&elem)) goto fail;

    bson_t sub;
    const uint8_t *buf;
    uint32_t len;
    bson_iter_document(&elem, &len, &buf);
    bson_init_static(&sub, buf, len);
    
    FilterExpr *child = compile_filter_expr(&sub);
    bson_destroy(&sub);
    if (!child) goto fail;

    if (count == cap) {
      cap *= 2;
      items = bson_realloc(items, cap * sizeof(*items));
      if (!items) goto fail;
    }
    items[count++] = child;
  }
  FilterExpr *node = bson_malloc0(sizeof(*node));
  if (!node) goto fail;

  node->kind = kind;
  node->as.list.items = items;
  node->as.list.count = count;
  return node;

fail:
  for (size_t i = 0; i < count; i++) ir_expr_free(items[i]);
  bson_free(items);
  return NULL;
}

static FilterExpr *compile_filter_expr(const bson_t *flt) {
  bson_iter_t it;
  if (!bson_iter_init(&it, flt)) return NULL;

  size_t cap = 4, count = 0;
  FilterExpr **items = bson_malloc(cap * sizeof(*items));

  while (bson_iter_next(&it)) {
    const char *key = bson_iter_key(&it);
    FilterExpr *node = NULL;

    if (strcmp(key, "$and") == 0) {
      node = compile_filter_expr_list(&it, FILTER_EXPR_AND);
      if (!node) goto fail;
    } else if (strcmp(key, "$or") == 0) {
      node = compile_filter_expr_list(&it, FILTER_EXPR_OR);
      if (!node) goto fail;
    } else if (strcmp(key, "$not") == 0) {
      if (!BSON_ITER_HOLDS_DOCUMENT(&it)) {
        goto fail;
      }
      bson_t sub;
      const uint8_t *buf;
      uint32_t len;
      bson_iter_document(&it, &len, &buf);
      if (!bson_init_static(&sub, buf, len)) goto fail;
      FilterExpr *child = compile_filter_expr(&sub);
      if (!child) {
        goto fail;
      }
      bson_destroy(&sub);

      node = bson_malloc0(sizeof(*node));
      if (!node) goto fail;

      node->kind = FILTER_EXPR_NOT;
      node->as.not_expr.child = child;
    } else {
      node = bson_malloc0(sizeof(*node));
      if (!node) goto fail;

      node->kind = FILTER_EXPR_FIELD;
      node->as.field.path = bson_strdup(key);

      FilterCond *cond = bson_malloc0(sizeof (*cond));
      if (!cond) goto fail;

      if (BSON_ITER_HOLDS_DOCUMENT(&it)) {
        bson_iter_t doc;
        if (!bson_iter_recurse(&it, &doc)) goto fail;
        if (!bson_iter_next(&doc)) goto fail;
        const char *op = bson_iter_key(&doc);
        if (strcmp(op, "$exists") == 0) {
          if (!BSON_ITER_HOLDS_BOOL(&doc)) goto fail;
          cond->op = FILTER_OP_EXISTS;
          bson_value_copy(bson_iter_value(&doc), &cond->operand);
        } else if (strcmp(op, "$eq") == 0) {
          cond->op = FILTER_OP_EQ;
          bson_value_copy(bson_iter_value(&doc), &cond->operand);
        } else {
          // Currently all object values are interpreted as operator docs
          goto fail;
        }
      } else {
        cond->op = FILTER_OP_EQ;
        bson_value_copy(bson_iter_value(&it), &cond->operand);
      }
      node->as.field.cond = cond;
    }
    if (count == cap) {
      cap *= 2;
      items = bson_realloc(items, cap * sizeof(*items));
      if (!items) {
        goto fail;
      }
    }
    items[count++] = node;
  }
  FilterExpr *root = bson_malloc0(sizeof(*root));
  if (!root) goto fail;

  root->kind = FILTER_EXPR_AND;
  root->as.list.items = items;
  root->as.list.count = count;
  return root;

fail:
  for (size_t i = 0; i < count; i++) ir_expr_free(items[i]);
  bson_free(items);
  return NULL;
}

static int eval_ir_expr_match(const bson_t *doc, const FilterExpr *ir_expr) {
  if (!ir_expr) return -1;

  if (ir_expr->kind == FILTER_EXPR_FIELD) {
    bson_iter_t it;
    bool found = bson_iter_init_find(&it, doc, ir_expr->as.field.path);
    FilterCond *cond = ir_expr->as.field.cond;

    if (cond->op == FILTER_OP_EQ) {
      if (!found) return 0;
      return val_equal(bson_iter_value(&it), &cond->operand) ? 1 : 0;
    } else if (cond->op == FILTER_OP_EXISTS) {
      return found == cond->operand.value.v_bool ? 1 : 0;
    }
  }
  if (ir_expr->kind == FILTER_EXPR_AND) {
    for (size_t i = 0; i < ir_expr->as.list.count; i++) {
      int r = eval_ir_expr_match(doc, ir_expr->as.list.items[i]);
      if (r <= 0) return r;
    }
    return 1;
  }
  if (ir_expr->kind == FILTER_EXPR_OR) {
    for (size_t i = 0; i < ir_expr->as.list.count; i++) {
      int r = eval_ir_expr_match(doc, ir_expr->as.list.items[i]);
      if (r < 0) return -1;
      if (r == 1) return 1;
    }
    return 0;
  }
  if (ir_expr->kind == FILTER_EXPR_NOT) {
    int r = eval_ir_expr_match(doc, ir_expr->as.not_expr.child);
    return (r < 0) ? -1 : (r ? 0 : 1);
  }
  return -1;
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

  FilterExpr *ir = compile_filter_expr(bflt);
  res = ir ? eval_ir_expr_match(bdoc, ir) : -1;
  ir_expr_free(ir);

end:
  if (bdoc) bson_destroy(bdoc);
  if (bflt) bson_destroy(bflt);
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