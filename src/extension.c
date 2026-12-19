#include <stddef.h>
#include "chikkadb.h"

SQLITE_EXTENSION_INIT1

#ifdef _WIN32
__declspec(dllexport)
#endif

int sqlite3_chikkadb_init(
  sqlite3 *db,
  char **pzErrMsg,
  const sqlite3_api_routines *pApi
) {
  int rc = SQLITE_OK;
  SQLITE_EXTENSION_INIT2(pApi);
  (void)pzErrMsg;

  rc = sqlite3_create_function_v2(
    db,
    "chikkadb_match",
    2,
    SQLITE_UTF8 | SQLITE_DETERMINISTIC,
    NULL,
    cdb_match_sql,
    NULL,
    NULL,
    NULL
  );

  return rc;
}