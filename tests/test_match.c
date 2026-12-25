#include "chikkadb.h"
#include <stdio.h>

#define RUN_CASE(desc, expr, expected) do { \
  g_tests_run++; \
  printf("[TEST %02d] %s ... ", g_tests_run, (desc)); \
  fflush(stdout); \
  int _actual = (expr); \
  int _expected = (expected); \
  if (_actual != _expected) { \
    g_tests_failed++; \
    printf("FAIL (%s:%d): expected %d, got %d\n", \
           __FILE__, __LINE__, _expected, _actual); \
  } else { \
    printf("PASS\n"); \
  } \
} while (0)

int main() {
  int g_tests_run = 0;
  int g_tests_failed = 0;
  RUN_CASE(
    "fails with invalid doc and valid filter",
    cdb_match_eval(
      "{\"a\":}",
      "{\"a\":1}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "returns error with valid doc and invalid filter",
    cdb_match_eval(
      "{\"a\":1}",
      "{\"a\":}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "returns error with invalid doc and invalid filter",
    cdb_match_eval(
      "{\"a\":}",
      "{\"a\":}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "returns error when trying to parse a non-object JSON",
    cdb_match_eval(
      "[\"a\"]",
      "{\"a\":1}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "matches unconditionally with empty filter",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - implicit $eq - does not match when expected value is of a different type",
    cdb_match_eval(
      "{\"a\":2}",
      "{\"a\":\"x\"}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when equal to expected numerical value",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"b\":3}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level-field - impilicit $eq - does not match when not equal to expected numerical value",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"b\":2}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level-field - implicit $eq - matches when equal to expected string value",
    cdb_match_eval(
      "{\"foo\":\"bar\"}",
      "{\"foo\":\"bar\"}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level-field - implicit $eq - does not match when not equal to expected string value",
    cdb_match_eval(
      "{\"foo\":\"bar\"}",
      "{\"foo\":\"baz\"}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when equal to null",
    cdb_match_eval(
      "{\"a\":null,\"b\":3}",
      "{\"a\":null}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - implicit $eq - does not match when not equal to null",
    cdb_match_eval(
      "{\"a\":null,\"b\":3}",
      "{\"b\":null}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when equal to expected boolean value",
    cdb_match_eval(
      "{\"a\":true,\"b\":false}",
      "{\"a\":true}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - implicit $eq - does not match when not equal to expected boolean value",
    cdb_match_eval(
      "{\"a\":true,\"b\":false}",
      "{\"a\":false}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when equal to expected objectid value",
    cdb_match_eval(
      "{\"_id\":{\"$oid\":\"6765f1a2b3c4d5e6f7a8b9c0\"}}",
      "{\"_id\":{\"$oid\":\"6765f1a2b3c4d5e6f7a8b9c0\"}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - implicit $eq - does not match when not equal to expected objectid value",
    cdb_match_eval(
      "{\"_id\":{\"$oid\":\"6765f1a2b3c4d5e6f7a8b9c0\"}}",
      "{\"_id\":{\"$oid\":\"6765f1a2b3c4d5e6f7a8b9c1\"}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level implicit $and - matches when every condition is true",
    cdb_match_eval(
      "{\"a\":2,\"b\":3,\"c\":4}",
      "{\"a\":2,\"b\":3}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level implicit $and - does not match if any condition is false",
    cdb_match_eval(
      "{\"a\":2,\"b\":3,\"c\":4}",
      "{\"a\":2,\"c\":3}",
      NULL
    ),
    0
  );

  /**
   * $not
   */
  RUN_CASE(
    "$not - fails if the value is not a sub filter doc",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"$not\":2}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "$not - matches if the operand evaluates to false",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"$not\":{\"a\":3}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "$not - does not match if the operand evaluates to true",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"$not\":{\"a\":2}}",
      NULL
    ),
    0
  );

  /**
   * $and and $or
   */
  RUN_CASE(
    "$and - fails if the value is not an array of filter docs",
    cdb_match_eval(
      "{\"a\":2,\"b\":3,\"c\":4}",
      "{\"$and\":{\"a\":2,\"b\":3}}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "$and - matches if every operand evaluates to true",
    cdb_match_eval(
      "{\"a\":2,\"b\":3,\"c\":4}",
      "{\"$and\":[{\"a\":2},{\"c\":4}]}",
      NULL
    ),
    1
  );

  /**
   * Explicit $eq, $exists - only one operator per doc
   */
  RUN_CASE(
    "top-level field - explicit $eq - matches when equal to expected value",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$eq\":2}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - explicit $eq - does not match when not equal to expected value",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$eq\":3}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $exists - matches when key is found and value is true",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$exists\":true}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $exists - matches when key is not found and value is false",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"c\":{\"$exists\":false}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $exists - does not match when key is found and value is false",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$exists\":false}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $exists - does not match when key is not found and value is true",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"c\":{\"$exists\":true}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "returns error if invalid operator is found",
    cdb_match_eval(
      "{\"a\",\"b\":3}",
      "{\"a\":{\"$xyz\":true}}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "returns error if first key is non-operator",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"b\":3}}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "top-level field - multiple operators - mathces if every condition is true",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$exists\":true,\"$eq\":2}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - multiple operators - does not match if any condition is false",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$exists\":true,\"$eq\":3}}",
      NULL
    ),
    0
  );

  printf("tests run: %d\ntests failed: %d\n", g_tests_run, g_tests_failed);
  return 0;
}