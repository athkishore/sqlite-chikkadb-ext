#ifndef CHIKKADB_H
#define CHIKKADB_H

#include <sqlite3ext.h>

typedef enum {
  CDB_ERR_OK = 0,
  CDB_ERR_INTERNAL_ERROR = 1,
  CDB_ERR_BAD_VALUE = 2,
  CDB_ERR_FAILED_TO_PARSE = 9,
  CDB_ERR_TYPE_MISMATCH = 14,
} CdbErrorCode;

typedef struct {
  int code;
  char msg[256];
} CdbError;

extern const sqlite3_api_routines *sqlite3_api;

int cdb_match_eval(const char *doc, const char *filter, CdbError *err);
void cdb_match_sql(sqlite3_context *ctx, int argc, sqlite3_value **argv);

#endif