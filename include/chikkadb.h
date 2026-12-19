#ifndef CHIKKADB_H
#define CHIKKADB_H

#include <sqlite3ext.h>

extern const sqlite3_api_routines *sqlite3_api;

int cdb_match_eval(const char *doc, const char *filter);
void cdb_match_sql(sqlite3_context *ctx, int argc, sqlite3_value **argv);

#endif