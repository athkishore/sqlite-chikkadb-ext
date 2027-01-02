#include "chikkadb.h"
#include <stddef.h>
#include <ctype.h>
#include <bson/bson.h>
#include <stdarg.h>
#include <math.h>

typedef enum {
  FILTER_EXPR_FIELD,
  FILTER_EXPR_AND,
  FILTER_EXPR_OR,
  FILTER_EXPR_NOT
} FilterExprKind;

typedef struct FilterExpr FilterExpr;

typedef enum {
  FILTER_OP_EQ,
  FILTER_OP_NE,
  FILTER_OP_GT,
  FILTER_OP_GTE,
  FILTER_OP_LT,
  FILTER_OP_LTE,
  FILTER_OP_IN,
  FILTER_OP_NIN,
  FILTER_OP_EXISTS
} FilterOp;

#define FILTER_OP_COUNT (FILTER_OP_EXISTS + 1)

#define VAL_TYPE_BIT(t) \
  (((unsigned)(t) < 64u) ? (UINT64_C(1) << (unsigned)(t)) : UINT64_C(0))

static const int FILTER_OP_DEFAULT_ALLOWED = 
  VAL_TYPE_BIT(BSON_TYPE_NULL)        |
  VAL_TYPE_BIT(BSON_TYPE_BOOL)        |
  VAL_TYPE_BIT(BSON_TYPE_UTF8)        |
  VAL_TYPE_BIT(BSON_TYPE_OID)         |
  VAL_TYPE_BIT(BSON_TYPE_DATE_TIME)   |
  VAL_TYPE_BIT(BSON_TYPE_INT32)       |
  VAL_TYPE_BIT(BSON_TYPE_INT64)       |
  VAL_TYPE_BIT(BSON_TYPE_DOUBLE)      |
  VAL_TYPE_BIT(BSON_TYPE_ARRAY)       |
  VAL_TYPE_BIT(BSON_TYPE_DOCUMENT);

static const uint64_t FILTER_OP_ALLOWED_TYPES[FILTER_OP_COUNT] = {
  [FILTER_OP_EQ] 
    = FILTER_OP_DEFAULT_ALLOWED,
  
  [FILTER_OP_NE] 
    = FILTER_OP_DEFAULT_ALLOWED,

  [FILTER_OP_GT]
    = FILTER_OP_DEFAULT_ALLOWED,

  [FILTER_OP_GTE]
    = FILTER_OP_DEFAULT_ALLOWED,

  [FILTER_OP_LT]
    = FILTER_OP_DEFAULT_ALLOWED,

  [FILTER_OP_LTE]
    = FILTER_OP_DEFAULT_ALLOWED,

  [FILTER_OP_IN]
    = VAL_TYPE_BIT(BSON_TYPE_ARRAY),

  [FILTER_OP_NIN]
    = VAL_TYPE_BIT(BSON_TYPE_ARRAY),
  
  [FILTER_OP_EXISTS] 
    = VAL_TYPE_BIT(BSON_TYPE_BOOL),
};

typedef struct {
  const char *name;
  FilterOp op;
} FilterOpNameEntry;

static const FilterOpNameEntry FILTER_OP_NAMES[] = {
  { "$eq",      FILTER_OP_EQ      },
  { "$ne",      FILTER_OP_NE      },
  { "$gt",      FILTER_OP_GT      },
  { "$gte",     FILTER_OP_GTE     },
  { "$lt",      FILTER_OP_LT      },
  { "$lte",     FILTER_OP_LTE     },
  { "$in",      FILTER_OP_IN      },
  { "$nin",     FILTER_OP_NIN     },
  { "$exists",  FILTER_OP_EXISTS  },
};

typedef struct {
  FilterOp op;
  bson_value_t operand;
} FilterCond;

struct FilterExpr {
  FilterExprKind kind;
  union {
    struct {
      char *path;
      FilterCond *conds;
      size_t cond_count;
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

static void cdb_err_clear(CdbError *err) {
  if (err) {
    err->code = CDB_ERR_OK;
    err->msg[0] = '\0';
  }
}

static void cdb_err_set(CdbError *err, int code, const char *fmt, ...) {
  if (!err) return;
  if (err->code != CDB_ERR_OK) return;

  err->code = code;
  va_list args;
  va_start(args, fmt);
  vsnprintf(err->msg, sizeof(err->msg), fmt, args);
  va_end(args);
}

static bool op_allows_type(FilterOp op, bson_type_t t) {
  if ((unsigned)op >= FILTER_OP_COUNT) return false;
  uint64_t bit = VAL_TYPE_BIT(t);
  return bit != 0 && (FILTER_OP_ALLOWED_TYPES[op] & bit) != 0;
}

static void cond_list_free(FilterCond *conds, size_t cond_count) {
  if (!conds) return;
  for (size_t i = 0; i < cond_count; i++) {
    bson_value_destroy(&conds[i].operand);
  }
  bson_free(conds);
}

static void ir_expr_free(FilterExpr *e) {
  if (!e) return;
  if (e->kind == FILTER_EXPR_FIELD) {
    bson_free(e->as.field.path);
    cond_list_free(e->as.field.conds, e->as.field.cond_count);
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

bool parse_op_name(const char *name, const bson_value_t *operand, FilterOp *out_op, CdbError *err) {
  if (!name || !operand) {
    cdb_err_set(err, CDB_ERR_BAD_VALUE, "missing operator or operand");
    return false;
  }
  if (!out_op) {
    cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "invalid pointer");
    return false;
  }

  size_t n = sizeof(FILTER_OP_NAMES) / sizeof(FILTER_OP_NAMES[0]);
  for (size_t i = 0; i < n; i++) {
    if (strcmp(FILTER_OP_NAMES[i].name, name) == 0) {
      FilterOp op = FILTER_OP_NAMES[i].op;
      if (!op_allows_type(op, operand->value_type)) {
        cdb_err_set(err, CDB_ERR_BAD_VALUE, "invalid operand type for %s", name);
        return false;
      }
      *out_op = op;
      return true;
    }
  }

  cdb_err_set(err, CDB_ERR_BAD_VALUE, "invalid operator %s", name);
  return false;
}

static bool compile_field_conds(const bson_iter_t *it, FilterCond **out, size_t *out_n, CdbError *err) {
  FilterCond *conds = NULL;
  size_t cond_count = 0;

  bson_iter_t lookahead_iter;
  bool is_doc = BSON_ITER_HOLDS_DOCUMENT(it);
  
  if (is_doc && !bson_iter_recurse(it, &lookahead_iter)) {
    cdb_err_set(err, CDB_ERR_BAD_VALUE, "bson_iter_recurse failed on subdoc");
    goto fail;
  }

  bool is_operator_doc = is_doc 
    && bson_iter_next(&lookahead_iter) 
    && bson_iter_key(&lookahead_iter)[0] == '$';
  
  if (!is_doc || !is_operator_doc) {
    conds = bson_malloc(sizeof(*conds));
    if (!conds) {
      cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "malloc error");
      goto fail;
    }

    conds[0].op = FILTER_OP_EQ;

    bson_iter_t it_copy = *it;
    bson_value_copy(bson_iter_value(&it_copy), &conds[0].operand);
    *out = conds;
    *out_n = 1;
    return true;
  }

  bson_iter_t sub;
  if (!bson_iter_recurse(it, &sub)) {
    cdb_err_set(err, CDB_ERR_BAD_VALUE, "bson_iter_recurse failed on subdoc");
    goto fail;
  }

  size_t cap = 2;
  conds = bson_malloc(cap * sizeof(*conds));
  if (!conds) {
    cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "malloc error");
    goto fail;
  }

  while (bson_iter_next(&sub)) {
    FilterOp op;
    if (!parse_op_name(bson_iter_key(&sub), bson_iter_value(&sub), &op, err)) {
      cdb_err_set(err, CDB_ERR_FAILED_TO_PARSE, "failure parsing operator");
      goto fail;
    }

    FilterCond cond = {0};
    cond.op = op;
    bson_value_copy(bson_iter_value(&sub), &cond.operand);

    if (cond_count == cap) {
      cap *= 2;
      FilterCond *conds_new = bson_realloc(conds, cap * sizeof(*conds));
      if (!conds_new) {
        cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "realloc error");
        goto fail;
      }
      conds = conds_new;
    }
    conds[cond_count++] = cond;
  }

  *out = conds;
  *out_n = cond_count;
  return true;

fail:
  cond_list_free(conds, cond_count);
  return false;
}

static FilterExpr *compile_filter_expr(const bson_t *flt, CdbError *err);

static FilterExpr *compile_filter_expr_list(const bson_iter_t *arr_it, FilterExprKind kind, CdbError *err) {
  size_t cap = 4, count = 0;
  FilterExpr **items = bson_malloc(cap * sizeof(*items));

  if (!items) {
    cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "malloc error");
    goto fail;
  }

  if (!BSON_ITER_HOLDS_ARRAY(arr_it)) {
    cdb_err_set(err, CDB_ERR_BAD_VALUE, "expected an array");
    goto fail;
  }
  
  bson_iter_t elem;
  if (!bson_iter_recurse(arr_it, &elem)) {
    cdb_err_set(err, CDB_ERR_BAD_VALUE, "bson_iter_recurse failed on expression array");
    goto fail;
  }

  while (bson_iter_next(&elem)) {
    if (!BSON_ITER_HOLDS_DOCUMENT(&elem)) {
      cdb_err_set(err, CDB_ERR_BAD_VALUE, "expected an object");
      goto fail;
    }

    bson_t sub;
    const uint8_t *buf;
    uint32_t len;
    bson_iter_document(&elem, &len, &buf);
    bson_init_static(&sub, buf, len);
    
    FilterExpr *child = compile_filter_expr(&sub, err);
    bson_destroy(&sub);
    if (!child) {
      cdb_err_set(err, CDB_ERR_FAILED_TO_PARSE, "failure parsing expression");
      goto fail;
    }

    if (count == cap) {
      cap *= 2;
      items = bson_realloc(items, cap * sizeof(*items));
      if (!items) {
        cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "realloc error");
        goto fail;
      }
    }
    items[count++] = child;
  }
  FilterExpr *node = bson_malloc0(sizeof(*node));
  if (!node) {
    cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "malloc error");
    goto fail;
  }

  node->kind = kind;
  node->as.list.items = items;
  node->as.list.count = count;
  return node;

fail:
  for (size_t i = 0; i < count; i++) ir_expr_free(items[i]);
  bson_free(items);
  return NULL;
}

static FilterExpr *compile_filter_expr(const bson_t *flt, CdbError *err) {
  (void)err;
  bson_iter_t it;
  if (!bson_iter_init(&it, flt)) {
    cdb_err_set(err, CDB_ERR_BAD_VALUE, "bson_iter_init failed on filter BSON");
    return NULL;
  }

  size_t cap = 4, count = 0;
  FilterExpr **items = bson_malloc(cap * sizeof(*items));
  if (!items) {
    cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "malloc error");
    goto fail;
  }

  while (bson_iter_next(&it)) {
    const char *key = bson_iter_key(&it);
    FilterExpr *node = NULL;

    if (strcmp(key, "$and") == 0) {
      node = compile_filter_expr_list(&it, FILTER_EXPR_AND, err);
      if (!node) {
        cdb_err_set(err, CDB_ERR_FAILED_TO_PARSE, "failure parsing $and operand list");
        goto fail;
      }
    } else if (strcmp(key, "$or") == 0) {
      node = compile_filter_expr_list(&it, FILTER_EXPR_OR, err);
      if (!node) { 
        cdb_err_set(err, CDB_ERR_FAILED_TO_PARSE, "failure parsing $or operand list");
        goto fail;
      }
    } else if (strcmp(key, "$not") == 0) {
      if (!BSON_ITER_HOLDS_DOCUMENT(&it)) {
        cdb_err_set(err, CDB_ERR_BAD_VALUE, "$not requires an object operand");
        goto fail;
      }
      bson_t sub;
      const uint8_t *buf;
      uint32_t len;
      bson_iter_document(&it, &len, &buf);
      if (!bson_init_static(&sub, buf, len)) {
        cdb_err_set(err, CDB_ERR_BAD_VALUE, "bson_iter_init failed on $not operand");
        goto fail;
      }
      FilterExpr *child = compile_filter_expr(&sub, err);
      if (!child) {
        cdb_err_set(err, CDB_ERR_FAILED_TO_PARSE, "failure parsing $not operand");
        goto fail;
      }
      bson_destroy(&sub);

      node = bson_malloc0(sizeof(*node));
      if (!node) {
        cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "malloc error");
        goto fail;
      }

      node->kind = FILTER_EXPR_NOT;
      node->as.not_expr.child = child;
    } else {
      FilterCond *conds = NULL;
      size_t cond_count = 0;
      bool rv = compile_field_conds(&it, &conds, &cond_count, err);

      if (!rv) {
        cdb_err_set(err, CDB_ERR_FAILED_TO_PARSE, "failure parsing field expression conditions");
        goto fail;
      }

      node = bson_malloc0(sizeof(*node));
      if (!node) {
        cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "malloc error");
        goto fail;
      }
      node->kind = FILTER_EXPR_FIELD;
      node->as.field.path = bson_strdup(key);
      node->as.field.conds = conds;
      node->as.field.cond_count = cond_count;
    }
    if (count == cap) {
      cap *= 2;
      items = bson_realloc(items, cap * sizeof(*items));
      if (!items) {
        cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "realloc error");
        goto fail;
      }
    }
    items[count++] = node;
  }
  FilterExpr *root = bson_malloc0(sizeof(*root));
  if (!root) {
    cdb_err_set(err, CDB_ERR_INTERNAL_ERROR, "malloc error");
    goto fail;
  }

  root->kind = FILTER_EXPR_AND;
  root->as.list.items = items;
  root->as.list.count = count;
  return root;

fail:
  for (size_t i = 0; i < count; i++) ir_expr_free(items[i]);
  bson_free(items);
  return NULL;
}

static bool is_numeric(bson_type_t t) {
  return t == BSON_TYPE_DOUBLE || t == BSON_TYPE_INT32 || t == BSON_TYPE_INT64;
}

static int bson_type_rank(bson_type_t t) {
  switch (t) {
    case BSON_TYPE_NULL:      return 1;
    case BSON_TYPE_INT32:
    case BSON_TYPE_INT64:
    case BSON_TYPE_DOUBLE:    return 2;
    case BSON_TYPE_UTF8:      return 3;
    case BSON_TYPE_DOCUMENT:  return 4;
    case BSON_TYPE_ARRAY:     return 5;
    case BSON_TYPE_OID:       return 6;
    case BSON_TYPE_BOOL:      return 7;
    case BSON_TYPE_DATE_TIME: return 8;
    default:                  return 99; 
  }
}

static double as_double(const bson_value_t *v) {
  switch (v->value_type) {
    case BSON_TYPE_DOUBLE:  return v->value.v_double;
    case BSON_TYPE_INT32:   return (double)v->value.v_int32;
    case BSON_TYPE_INT64:   return (double)v->value.v_int64;
    default:                return 0.0;
  }
}

static int num_cmp(const bson_value_t *a, const bson_value_t *b) {
  if (a->value_type == BSON_TYPE_INT64 && b->value_type == BSON_TYPE_INT64) {
    return (a->value.v_int64 < b->value.v_int64)
      ? -1
      : (a->value.v_int64 > b->value.v_int64)
      ? 1
      : 0;
  }
  if (a->value_type == BSON_TYPE_INT32 && b->value_type == BSON_TYPE_INT32) {
    return (a->value.v_int32 < b->value.v_int32)
      ? -1
      : (a->value.v_int32 > b->value.v_int32)
      ? 1
      : 0;
  }
  if (a->value_type == BSON_TYPE_INT32 && b->value_type == BSON_TYPE_INT64) {
    int64_t av = a->value.v_int32;
    return (av < b->value.v_int64)
      ? -1
      : (av > b->value.v_int64)
      ? 1
      : 0;
  }
  if (a->value_type == BSON_TYPE_INT64 && b->value_type == BSON_TYPE_INT32) {
    int64_t bv = b->value.v_int32;
    return (a->value.v_int64)
      ? -1
      : (a->value.v_int64 > bv)
      ? 1
      : 0;
  }

  double da = as_double(a);
  double db = as_double(b);

  if (isnan(da) && isnan(db)) return 0;
  if (isnan(da)) return -1;
  if (isnan(db)) return 1;
  return (da < db) ? -1 : (da > db ? 1 : 0);
}

static int val_cmp(const bson_value_t *a, const bson_value_t *b);

static int array_cmp(const bson_value_t *a, const bson_value_t *b) {
  bson_t aa, ab;
  bson_init_static(&aa, a->value.v_doc.data, a->value.v_doc.data_len);
  bson_init_static(&ab, b->value.v_doc.data, b->value.v_doc.data_len);

  bson_iter_t ia, ib;
  bson_iter_init(&ia, &aa);
  bson_iter_init(&ib, &ab);

  while (true) {
    bool ha = bson_iter_next(&ia);
    bool hb = bson_iter_next(&ib);
    if (!ha && !hb) return 0;
    if (!ha) return -1;
    if (!hb) return 1;
    int c = val_cmp(bson_iter_value(&ia), bson_iter_value(&ib));
    if (c != 0) return c;
  }
}

static int doc_cmp(const bson_value_t *a, const bson_value_t *b) {
  bson_t da, db;
  bson_init_static(&da, a->value.v_doc.data, a->value.v_doc.data_len);
  bson_init_static(&db, b->value.v_doc.data, b->value.v_doc.data_len);

  bson_iter_t ia, ib;
  bson_iter_init(&ia, &da);
  bson_iter_init(&ib, &db);

  while (true) {
    bool ha = bson_iter_next(&ia);
    bool hb = bson_iter_next(&ib);
    if (!ha && !hb) return 0;
    if (!ha) return -1;
    if (!hb) return 1;

    int ta = bson_type_rank(bson_iter_value(&ia)->value_type);
    int tb = bson_type_rank(bson_iter_value(&ib)->value_type);

    if (ta < tb) return -1;
    if (ta > tb) return 1;

    int kc = strcmp(bson_iter_key(&ia), bson_iter_key(&ib));
    if (kc != 0) return (kc < 0) ? -1 : 1;

    int vc = val_cmp(bson_iter_value(&ia), bson_iter_value(&ib));
    if (vc != 0) return vc;
  }
}

static int val_cmp(const bson_value_t *a, const bson_value_t *b) {
  if (is_numeric(a->value_type) && is_numeric(b->value_type)) {
    return num_cmp(a, b);
  }

  int ra = bson_type_rank(a->value_type);
  int rb = bson_type_rank(b->value_type);
  if (ra != rb) return (ra < rb) ? -1 : 1;

  switch (a->value_type) {
    case BSON_TYPE_NULL:
      return 0;

    case BSON_TYPE_UTF8: {
      size_t min_len = a->value.v_utf8.len < b->value.v_utf8.len
        ? a->value.v_utf8.len
        : b->value.v_utf8.len;

      int c = memcmp(a->value.v_utf8.str, b->value.v_utf8.str, min_len);
      if (c != 0) return (c < 0) ? -1 : 1;
      if (a->value.v_utf8.len == b->value.v_utf8.len) return 0;
      return (a->value.v_utf8.len < b->value.v_utf8.len) ? -1 : 1;
    }

    case BSON_TYPE_OID: {
      int c = memcmp(a->value.v_oid.bytes, b->value.v_oid.bytes, 12);
      return (c < 0) ? -1 : (c > 0 ? 1 : 0);
    }

    case BSON_TYPE_BOOL:
      if (a->value.v_bool == b->value.v_bool) return 0;
      return a->value.v_bool ? 1 : -1;

    case BSON_TYPE_DATE_TIME:
      if (a->value.v_datetime == b->value.v_datetime) return 0;
      return a->value.v_datetime > b->value.v_datetime ? 1 : -1;

    case BSON_TYPE_ARRAY:
      return array_cmp(a, b);

    case BSON_TYPE_DOCUMENT:
      return doc_cmp(a, b);

    default:
      return 0;
  }
}

typedef struct {
  char *segment;
  size_t segment_len;
} PathSegment;

typedef struct {
  PathSegment *segments;
  size_t count;
  size_t cap;
} SegmentedPath;

static void path_segment_arr_free(PathSegment *segments, size_t count) {
  if (!segments) return;

  for (size_t i = 0; i < count; i++) {
    bson_free(&segments[i].segment);
  }
  bson_free(segments);
}

static SegmentedPath *segment_path(char *path) {
  size_t count = 0, cap = 2;
  PathSegment *segments = bson_malloc(cap * sizeof(PathSegment));
  if (!segments) goto fail;

  char *rest = path;
  if (!rest) goto fail;

  while (rest && *rest != '\0') {
    char *dot = strchr(rest, '.');
    size_t seg_len = dot ? (size_t)(dot - rest) : strlen(rest);
    char *segment = bson_malloc(seg_len + 1);
    if (!segment) goto fail;

    memcpy(segment, rest, seg_len);
    segment[seg_len] = '\0';

    rest = dot ? dot + 1 : NULL;

    if (count == cap) {
      cap *= 2;
      PathSegment *temp = realloc(segments, sizeof(PathSegment) * cap);
      if (!temp) goto fail;
      segments = temp;
    }

    segments[count].segment = segment;
    segments[count].segment_len = seg_len;
    count++;
  }

  SegmentedPath *segmented_path = bson_malloc(sizeof(SegmentedPath));
  if (!segmented_path) goto fail;

  segmented_path->cap = cap;
  segmented_path->count = count;
  segmented_path->segments = segments;

  return segmented_path;

fail:
  path_segment_arr_free(segments, count);
  return NULL;
}

static int eval_cond_single_val(const bson_value_t *actual, const FilterCond *c) {
  switch (c->op) {
    case FILTER_OP_EQ: {
      if (!actual) return 0;
      int r = val_cmp(actual, &c->operand);
      if (r == 0) return 1;
      if (actual->value_type == BSON_TYPE_ARRAY && c->operand.value_type != BSON_TYPE_ARRAY) {
        bson_t arr;
        bson_init_static(&arr, actual->value.v_doc.data, actual->value.v_doc.data_len);

        bson_iter_t it;
        if (!bson_iter_init(&it, &arr)) return -1;
        while (bson_iter_next(&it)) {
          r = val_cmp(bson_iter_value(&it), &c->operand);
          if (r == 0) return 1;
        }
      }
      return 0;
    }
    case FILTER_OP_NE: {
      if (!actual) {
        if (c->operand.value_type == BSON_TYPE_NULL) {
          return 0;
        } else {
          return 1;
        }
      }
      int r = val_cmp(actual, &c->operand);
      if (r == 0) return 0;
      if (actual->value_type == BSON_TYPE_ARRAY && c->operand.value_type != BSON_TYPE_ARRAY) {
        bson_t arr;
        bson_init_static(&arr, actual->value.v_doc.data, actual->value.v_doc.data_len);

        bson_iter_t it;
        if (!bson_iter_init(&it, &arr)) return -1;
        while (bson_iter_next(&it)) {
          r = val_cmp(bson_iter_value(&it), &c->operand);
          if (r == 0) return 0;
        }
      }
      return 1;
    }
    case FILTER_OP_GT: {
      if (!actual) return 0;
      int r = val_cmp(actual, &c->operand);
      if (r > 0) return 1;
      if (actual->value_type == BSON_TYPE_ARRAY && c->operand.value_type != BSON_TYPE_ARRAY) {
        bson_t arr;
        bson_init_static(&arr, actual->value.v_doc.data, actual->value.v_doc.data_len);

        bson_iter_t it;
        if (!bson_iter_init(&it, &arr)) return -1;
        while (bson_iter_next(&it)) {
          r = val_cmp(bson_iter_value(&it), &c->operand);
          if (r > 0) return 1;
        }
      }
      return 0;
    }
    case FILTER_OP_GTE: {
      if (!actual) return 0;
      int r = val_cmp(actual, &c->operand);
      if (r >= 0) return 1;
      if (actual->value_type == BSON_TYPE_ARRAY && c->operand.value_type != BSON_TYPE_ARRAY) {
        bson_t arr;
        bson_init_static(&arr, actual->value.v_doc.data, actual->value.v_doc.data_len);

        bson_iter_t it;
        if (!bson_iter_init(&it, &arr)) return -1;
        while (bson_iter_next(&it)) {
          r = val_cmp(bson_iter_value(&it), &c->operand);
          if (r >= 0) return 1;
        }
      }
      return 0;
    }
    case FILTER_OP_LT: {
      if (!actual) return 0;
      int r = val_cmp(actual, &c->operand);
      if (r < 0) return 1;
      if (actual->value_type == BSON_TYPE_ARRAY && c->operand.value_type != BSON_TYPE_ARRAY) {
        bson_t arr;
        bson_init_static(&arr, actual->value.v_doc.data, actual->value.v_doc.data_len);

        bson_iter_t it;
        if (!bson_iter_init(&it, &arr)) return -1;
        while (bson_iter_next(&it)) {
          r = val_cmp(bson_iter_value(&it), &c->operand);
          if (r < 0) return 1;
        }
      }
      return 0;
    }
    case FILTER_OP_LTE: {
      if (!actual) return 0;
      int r = val_cmp(actual, &c->operand);
      if (r <= 0) return 1;
      if (actual->value_type == BSON_TYPE_ARRAY && c->operand.value_type != BSON_TYPE_ARRAY) {
        bson_t arr;
        bson_init_static(&arr, actual->value.v_doc.data, actual->value.v_doc.data_len);

        bson_iter_t it;
        if (!bson_iter_init(&it, &arr)) return -1;
        while (bson_iter_next(&it)) {
          r = val_cmp(bson_iter_value(&it), &c->operand);
          if (r <= 0) return 1;
        }
      }
      return 0;
    }
    case FILTER_OP_IN: {
      if (!actual) return 0;
      if (c->operand.value_type != BSON_TYPE_ARRAY) return -1;
      bson_t operand_arr;
      bson_init_static(&operand_arr, c->operand.value.v_doc.data, c->operand.value.v_doc.data_len);

      bson_iter_t operand_it;
      if (!bson_iter_init(&operand_it, &operand_arr)) return -1;
      while (bson_iter_next(&operand_it)) {
        int r = val_cmp(actual, bson_iter_value(&operand_it));
        if (r == 0) return 1;
      }
      if (actual->value_type == BSON_TYPE_ARRAY) {
        bson_t actual_arr;
        bson_init_static(&actual_arr, actual->value.v_doc.data, actual->value.v_doc.data_len);
        
        bson_iter_t actual_it;
        if (!bson_iter_init(&actual_it, &actual_arr)) return -1;
        while (bson_iter_next(&actual_it)) {
          bson_iter_t operand_it;
          if (!bson_iter_init(&operand_it, &operand_arr)) return -1;

          while (bson_iter_next(&operand_it)) {
            int r = val_cmp(bson_iter_value(&actual_it), bson_iter_value(&operand_it));
            if (r == 0) return 1;
          }
        }
      }
      return 0;
    }
    case FILTER_OP_NIN: {
      if (c->operand.value_type != BSON_TYPE_ARRAY) return -1;
      if (!actual) {
        bson_t operand_arr;
        bson_init_static(&operand_arr, c->operand.value.v_doc.data, c->operand.value.v_doc.data_len);

        bson_iter_t operand_it;
        if (!bson_iter_init(&operand_it, &operand_arr)) return -1;
        while (bson_iter_next(&operand_it)) {
          if (bson_iter_type(&operand_it) == BSON_TYPE_NULL) {
            return 0;
          }
        }
        return 1;
      }
      bson_t operand_arr;
      bson_init_static(&operand_arr, c->operand.value.v_doc.data, c->operand.value.v_doc.data_len);

      bson_iter_t operand_it;
      if (!bson_iter_init(&operand_it, &operand_arr)) return -1;
      while (bson_iter_next(&operand_it)) {
        int r = val_cmp(actual, bson_iter_value(&operand_it));
        if (r == 0) return 0;
      }
      if (actual->value_type == BSON_TYPE_ARRAY) {
        bson_t actual_arr;
        bson_init_static(&actual_arr, actual->value.v_doc.data, actual->value.v_doc.data_len);

        bson_iter_t actual_it;
        if (!bson_iter_init(&actual_it, &actual_arr)) return -1;
        while (bson_iter_next(&actual_it)) {
          bson_iter_t operand_it;
          if (!bson_iter_init(&operand_it, &operand_arr)) return -1;

          while (bson_iter_next(&operand_it)) {
            int r = val_cmp(bson_iter_value(&actual_it), bson_iter_value(&operand_it));
            if (r == 0) return 0;
          }
        }
      }
      return 1;
    }
    case FILTER_OP_EXISTS: {
      bool found = !actual ? false : true;
      int r = found == c->operand.value.v_bool ? 1 : 0;
      return !r ? 0 : 1;
    }
    default:
      return -1;
  }
}

static bool parse_array_index(const char *seg, size_t len, size_t *out_idx) {
  if (len == 0) return false;
  size_t idx = 0;
  for (size_t i = 0; i < len; i++) {
    if (seg[i] < '0' || seg[i] > '9') return false;
    idx = idx * 10 + (size_t)(seg[i] - '0');
  }
  *out_idx = idx;
  return true;
}

static int eval_cond_walk(
  bson_iter_t *cur_it,
  const SegmentedPath *segmented_path,
  size_t path_idx,
  const FilterCond *cond,
  bool negate_result
) {
  char *seg = segmented_path->segments[path_idx].segment;
  if (!seg || seg[0] == '\0') return -1;

  if (path_idx < segmented_path->count - 1) {
    bool found = bson_iter_find(cur_it, seg);
    if (!found) {
      if (negate_result) {
        if (cond->operand.value_type == BSON_TYPE_NULL) {
          return 0;
        }
        if (cond->operand.value_type == BSON_TYPE_ARRAY) {
          bson_t operand_arr;
          bson_init_static(&operand_arr, cond->operand.value.v_doc.data, cond->operand.value.v_doc.data_len);

          bson_iter_t operand_it;
          if (!bson_iter_init(&operand_it, &operand_arr)) return -1;

          while (bson_iter_next(&operand_it)) {
            if (bson_iter_type(&operand_it) == BSON_TYPE_NULL) {
              return 0;
            }
          }
        }
        return 1;
      }
      return 0;
    }

    if (BSON_ITER_HOLDS_ARRAY(cur_it)) {
      bson_iter_t arr_it;
      if (!bson_iter_recurse(cur_it, &arr_it)) {
        return -1;
      }
      char *next_seg = segmented_path->segments[path_idx + 1].segment;
      size_t next_seg_len = segmented_path->segments[path_idx + 1].segment_len;

      size_t want_idx = 0;
      bool is_index = parse_array_index(next_seg, next_seg_len, &want_idx);

      if (is_index) {
        bool found = bson_iter_find(&arr_it, next_seg);
        if (path_idx < segmented_path->count - 2) {
          /**
           * If the array field segment is not the penultimate
           * segment, further walk is needed
           */
          bson_iter_t elem_it;
          if (!BSON_ITER_HOLDS_DOCUMENT(&arr_it) && !BSON_ITER_HOLDS_ARRAY(&arr_it)) {
            return !negate_result ? 0 : 1;
          }
          if (!bson_iter_recurse(&arr_it, &elem_it)) {
            return -1;
          }
          int r = eval_cond_walk(&elem_it, segmented_path, path_idx + 2, cond, negate_result);
          if (r == -1) return -1;
          if (negate_result && r == 0) {
            return 0;
          } else if (!negate_result && r == 1) {
            return 1;
          }
        } else {
          /**
           * If the array field segment is the penultimate segment,
           * final eval should be done on the specified element
           */
          int r = eval_cond_single_val(found ? bson_iter_value(&arr_it) : NULL, cond);
          return r;
        }
      }

      while (bson_iter_next(&arr_it)) {
        if (BSON_ITER_HOLDS_DOCUMENT(&arr_it)) {
          bson_iter_t elem_it;
          if (!bson_iter_recurse(&arr_it, &elem_it)) {
            return -1;
          }
          int r = eval_cond_walk(&elem_it, segmented_path, path_idx + 1, cond, negate_result);
          if (r == -1) return -1;
          if (negate_result && r == 0) {
            return 0;
          } else if (!negate_result && r == 1) {
            return 1;
          }
        }
      }
      return !negate_result ? 0 : 1;
    } else if (BSON_ITER_HOLDS_DOCUMENT(cur_it)) {
      bson_iter_t subdoc_it;
      if (!bson_iter_recurse(cur_it, &subdoc_it)) {
        return -1;
      }
      int r = eval_cond_walk(&subdoc_it, segmented_path, path_idx + 1, cond, negate_result);
      return r;
    } else {
      return !negate_result ? 0 : 1;
    }
  } else {
    bool found = bson_iter_find(cur_it, seg);
    int r = eval_cond_single_val(found ? bson_iter_value(cur_it) : NULL, cond);
    return r;
  }
}

static int eval_cond_all_targets(bson_iter_t *doc_it, const SegmentedPath *segmented_path, const FilterCond *cond) {
  if (segmented_path->count <= 0) {
    return -1;
  }
  bool negate_result;
  switch (cond->op) {
    case FILTER_OP_NE:  negate_result = true; break;
    case FILTER_OP_NIN: negate_result = true; break;
    default:            negate_result = false;
  }
  int r = eval_cond_walk(doc_it, segmented_path, 0, cond, negate_result);
  return r;
}


static int eval_ir_expr_match(const bson_t *doc, const FilterExpr *ir_expr, CdbError *err) {
  if (!ir_expr) {
    cdb_err_set(err, CDB_ERR_BAD_VALUE, "invalid pointer");
    return -1;
  }

  if (ir_expr->kind == FILTER_EXPR_FIELD) {
    char *path = ir_expr->as.field.path;
    SegmentedPath *segmented_path = segment_path(path);
    if (!segmented_path) {
      cdb_err_set(err, CDB_ERR_BAD_VALUE, "failed to parse path %s", path);
      return -1;
    }

    for (size_t i = 0; i < ir_expr->as.field.cond_count; i++) {
      bson_iter_t doc_it;
      if (!bson_iter_init(&doc_it, doc)) {
        cdb_err_set(err, CDB_ERR_BAD_VALUE, "bson_iter_init failed");
        return -1;
      }

      FilterCond cond = ir_expr->as.field.conds[i];
      int r = eval_cond_all_targets(&doc_it, segmented_path, &cond);
      if (r < 0) {
        cdb_err_set(err, CDB_ERR_BAD_VALUE, "match evaluation failed for path: %s", path);
        return -1;
      }
      if (r == 0) {
        return 0;
      }
    }
    return 1;
  }
  if (ir_expr->kind == FILTER_EXPR_AND) {
    for (size_t i = 0; i < ir_expr->as.list.count; i++) {
      int r = eval_ir_expr_match(doc, ir_expr->as.list.items[i], err);
      if (r <= 0) return r;
    }
    return 1;
  }
  if (ir_expr->kind == FILTER_EXPR_OR) {
    for (size_t i = 0; i < ir_expr->as.list.count; i++) {
      int r = eval_ir_expr_match(doc, ir_expr->as.list.items[i], err);
      if (r < 0) return -1;
      if (r == 1) return 1;
    }
    return 0;
  }
  if (ir_expr->kind == FILTER_EXPR_NOT) {
    int r = eval_ir_expr_match(doc, ir_expr->as.not_expr.child, err);
    return (r < 0) ? -1 : (r ? 0 : 1);
  }
  cdb_err_set(err, CDB_ERR_BAD_VALUE, "invalid filter IR node type: %d", ir_expr->kind);
  return -1;
}

static bool starts_with_object_brace(const char *s) {
  if (!s) return false;
  while (*s && isspace((unsigned char)*s)) s++;
  return *s == '{';
}

int cdb_match_eval(const char *doc, const char *filter, CdbError *err) {
  cdb_err_clear(err);
  int res;

  if (!doc || !filter) {
    cdb_err_set(err, CDB_ERR_BAD_VALUE, "doc and filter must be non-NULL JSON strings");
    return -1;
  }

  if (!starts_with_object_brace(doc) || !starts_with_object_brace(filter)) {
    return -1;
  }

  bson_error_t doc_err, flt_err;
  bson_t *bdoc = bson_new_from_json((const uint8_t *)doc, -1, &doc_err);
  bson_t *bflt = bson_new_from_json((const uint8_t *)filter, -1, &flt_err);

  if (!bdoc) {
    cdb_err_set(err, CDB_ERR_FAILED_TO_PARSE,
                "invalid document EJSON (bson domain %u, code %u): %s",
                doc_err.domain, doc_err.code, doc_err.message);
    res = -1;
    goto end;
  }

  if (!bflt) {
    cdb_err_set(err, CDB_ERR_FAILED_TO_PARSE,
                "invalid filter EJSON (bson domain %u, code %u): %s",
                flt_err.domain, flt_err.code, flt_err.message);
    res = -1;
    goto end;
  }

  FilterExpr *ir = compile_filter_expr(bflt, err);
  res = ir ? eval_ir_expr_match(bdoc, ir, err) : -1;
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

  CdbError err;
  int matched = cdb_match_eval(doc, filter, &err);
  if (matched < 0) {
    int code = (err.code != CDB_ERR_OK) ? err.code : CDB_ERR_BAD_VALUE;
    char formatted[320];
    const char *msg = err.msg[0] ? err.msg : "match evaluation failed";
    snprintf(formatted, sizeof(formatted), "[CdbError %d] %s", code, msg);

    sqlite3_result_error(ctx, formatted, -1);
    sqlite3_result_error_code(ctx, code);
    return;
  }

  sqlite3_result_int(ctx, matched ? 1 : 0);
}
#endif /* CHIKKADB_NO_SQLITE */