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

  CdbError err;
  RUN_CASE(
    "clears error if err object argument is supplied",
    cdb_match_eval(
      "{}",
      "{}",
      &err
    ),
    1
  );

  RUN_CASE(
    "sets error on error if err object argument is supplied",
    cdb_match_eval(
      "{}",
      "{",
      &err
    ),
    -1
  );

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
    "top-level field - implicit $eq - matches when equal to expected date value in millis",
    cdb_match_eval(
      "{\"d\":{\"$date\":{\"$numberLong\":\"1798899079089\"}}}",
      "{\"d\":{\"$date\":{\"$numberLong\":\"1798899079089\"}}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - implicit $eq - does not match when not equal to expected date value in millis",
    cdb_match_eval(
      "{\"d\":{\"$date\":{\"$numberLong\":\"1798899079088\"}}}",
      "{\"d\":{\"$date\":{\"$numberLong\":\"1798899079089\"}}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when equal to expected date value in ISO format",
    cdb_match_eval(
      "{\"d\":{\"$date\":\"2026-12-31T00:00:00.000Z\"}}",
      "{\"d\":{\"$date\":\"2026-12-31T00:00:00.000Z\"}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field -implicit $eq - does not match when not equal to expected date value in ISO format",
    cdb_match_eval(
      "{\"d\":{\"$date\":\"2026-12-30T00:00:00.000Z\"}}",
      "{\"d\":{\"$date\":\"2026-12-31T00:00:00.000Z\"}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when identical to object value",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a\":{\"x\":1,\"y\":2}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - implicit $eq - does not match when keys are in a different order",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a\":{\"y\":2,\"x\":1}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when identical to array value",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":[2,4]}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - implicit $eq - does not match when not identical to array value",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":[2]}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when element equal to non-array value",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":2}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - implicit $eq - does not match when no element equal to non-array value",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":3}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - implicit $eq - matches when element equal to non-array object value",
    cdb_match_eval(
      "{\"a\":[{\"x\":1,\"y\":2},{\"x\":3,\"y\":4}]}",
      "{\"a\":{\"x\":1,\"y\":2}}",
      NULL
    ),
    1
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

  /* Comparison operators */
  /**
   * TODO: Write test cases for each value type
   */
  RUN_CASE(
    "top-level field - $ne - number - matches when not equal to operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$ne\":3}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $ne - number - does not match when equal to operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$ne\":2}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $ne - null - matches when not equal to operand",
    cdb_match_eval(
      "{\"a\":2}",
      "{\"a\":{\"$ne\":null}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $ne - null - does not match when equal to operand",
    cdb_match_eval(
      "{\"a\":null}",
      "{\"a\":{\"$ne\":null}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $ne - null - does not match when field doesn't exist",
    cdb_match_eval(
      "{\"a\":1}",
      "{\"b\":{\"$ne\":null}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $ne - string - matches when not equal to operand",
    cdb_match_eval(
      "{\"a\":\"foo\"}",
      "{\"a\":{\"$ne\":\"foobar\"}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $ne - string - does not match when equal to operand",
    cdb_match_eval(
      "{\"a\":\"foo\"}",
      "{\"a\":{\"$ne\":\"foo\"}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $ne - bool - matches when not equal to operand",
    cdb_match_eval(
      "{\"a\":true}",
      "{\"a\":{\"$ne\":false}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $ne - array - matches when not identical to array operand",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$ne\":[2]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $ne - array - does not match when identical to array operand",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$ne\":[2,4]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $ne - array - matches when no element is equal to non-array operand",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$ne\":3}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $ne - array - does not match when any element is equal to non-array operand",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$ne\":2}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $gt - number - matches when greater than operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$gt\":1}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gt - number - does not match when equal to the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$gt\":2}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $gt - number - does not match when less than the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$gt\":3}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $gt - array - matches when lexicographically greater than the opeerand",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$gt\":[1,3,5]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gt - array - matches when starting elements are same but length is greater than that of operand",
    cdb_match_eval(
      "{\"a\":[2,4,1]}",
      "{\"a\":{\"$gt\":[2,4]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gt - array - does not match when identical to the operand",
    cdb_match_eval(
      "{\"a\":[2,4,1]}",
      "{\"a\":{\"$gt\":[2,4,1]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $gt - array - does not match when lexicographically less than the operand",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$gt\":[3]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $gt - object - matches when first key's type has higher rank than in the operand",
    cdb_match_eval(
      "{\"a\":{\"x\":\"foo\"}}",
      "{\"a\":{\"$gt\":{\"y\":1}}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gt - object - matches when first key is greater than that of operand",
    cdb_match_eval(
      "{\"a\":{\"x\":\"foo\"}}",
      "{\"a\":{\"$gt\":{\"w\":\"foobar\"}}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gt - object - matches when type and key match but value is greater than that of operand",
    cdb_match_eval(
      "{\"a\":{\"x\":\"foo\"}}",
      "{\"a\":{\"$gt\":{\"x\":\"abc\"}}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gt - object - matches when keys and values match but number of keys is greater than that of operand",
    cdb_match_eval(
      "{\"a\":{\"x\":\"foo\",\"y\":\"bar\"}}",
      "{\"a\":{\"$gt\":{\"x\":\"foo\"}}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gte - number - matches when greater than the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$gte\":1}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gte - number - matches when equal to the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$gte\":2}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $gte - number - does not match when less than the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$gte\":3}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $lt - number - matches when less than the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$lt\":3}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $lt - number - does not match when equal to the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$lt\":2}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $lt - number - does not match when greater than the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$lt\":1}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $lte - number - matches when less than the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$lte\":3}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $lte - number - matches when equal to the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$lte\":2}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $lte - number - does not match when greater than the operand",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$lte\":1}}",
      NULL
    ),
    0
  );

  /**
   * $in and $nin
   */

  RUN_CASE(
    "top-level field - $in - returns error when operand is not an array",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$in\":2}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "top-level field - $in - does not match when field does not exist",
    cdb_match_eval(
      "{\"a\":2}",
      "{\"b\":{\"$in\":[2]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level-field - $in - matches when non-array value equal to an element in operand array",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$in\":[2,4]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $in - matches when array value equal to an element in operand array",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$in\":[[2,4],[3,5]]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $in - matches when array value has at least one element equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$in\":[2,5]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $in - does not match when non-array value is not equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":2}",
      "{\"a\":{\"$in\":[1,3]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $in - does not match when array value is not equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$in\":[[1,3],[2,5]]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $in - does not match when array value does not have any element equal to some element in operand array",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$in\":[3,5]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $nin - returns error when operand is not an array",
    cdb_match_eval(
      "{\"a\":2}",
      "{\"a\":{\"$nin\":3}}",
      NULL
    ),
    -1
  );

  RUN_CASE(
    "top-level field - $nin - matches when field does not exist and operand array does not contain null",
    cdb_match_eval(
      "{\"a\":2}",
      "{\"b\":{\"$nin\":[1,2]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $nin - matches when non-array value is not equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":2}",
      "{\"a\":{\"$nin\":[1,3]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $nin - matches when array value is not equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$nin\":[[1,3],[2,5]]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $nin - matches when array value does not have any element equal to some element in operand array",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$nin\":[3,5]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "top-level field - $nin - does not match when non-array value equal to an element in operand array",
    cdb_match_eval(
      "{\"a\":2,\"b\":3}",
      "{\"a\":{\"$nin\":[2,4]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $nin - does not match when array value equal to an element in operand array",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$nin\":[[2,4],[3,5]]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "top-level field - $nin - does not match when array value has at least one element equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":[2,4]}",
      "{\"a\":{\"$nin\":[2,5]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - implicit $eq - matches when equal to operand value",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.x\":1}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in object - implicit $eq - does not match when not equal to operand value",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.x\":2}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - implicit $eq - does not match when leaf field does not exist",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.z\":1}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - implicit $eq - does not match when inner field does not exist",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"b.x\":1}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - implicit $eq - does not match when inner field is not an array or object",
    cdb_match_eval(
      "{\"a\":1}",
      "{\"a.x\":1}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - $ne - matches when not equal to operand value",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.x\":{\"$ne\":2}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in object - $ne - does not match when equal to operand value",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.x\":{\"$ne\":1}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - $ne - matches when inner field does not exist and operand value is not null",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"b.x\":{\"$ne\":1}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in object - $ne - does not match when inner field does not exist and operand value is null",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"b.x\":{\"$ne\":null}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - $ne - matches when leaf field does not exist and operand value is not null",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.z\":{\"$ne\":1}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in object - $ne - does not match when leaf field does not exist and operand value is not null",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.z\":{\"$ne\":null}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - $nin - matches when not equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.x\":{\"$nin\":[2,3,4]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in object  - $nin - does not match when equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.x\":{\"$nin\":[2,3,1]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - $nin - matches when inner field does not exist and operand array does not contain null",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"b.x\":{\"$nin\":[1,2]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in object - $nin - matches when leaf field does not exist and operand array does not contain null",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.z\":{\"$nin\":[1,2]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in object - $nin - does not match when inner field does not exist and operand array conatins null",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"b.x\":{\"$nin\":[null]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - $nin - does not match when leaf field does not exist and operand array contains null",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.z\":{\"$nin\":[null]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in object - $gt - matches when greater than operand value",
    cdb_match_eval(
      "{\"a\":{\"x\":1,\"y\":2}}",
      "{\"a.x\":{\"$gt\":0}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in array elements - implicit $eq - matches when field in any element equal to operand value",
    cdb_match_eval(
      "{\"a\":[{\"x\":1,\"y\":2},{\"x\":3,\"y\":4}]}",
      "{\"a.x\":1}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in array elements - implicit $eq - does not match when field in no element equal to operand value",
    cdb_match_eval(
      "{\"a\":[{\"x\":1,\"y\":2},{\"x\":3,\"y\":4}]}",
      "{\"a.x\":5}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in array elements - implicit $eq - does not match when elements are not objects",
    cdb_match_eval(
      "{\"a\":[1,2]}",
      "{\"a.x\":1}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in array elements - $ne - matches when field in no element equal to operand value",
    cdb_match_eval(
      "{\"a\":[{\"x\":1,\"y\":2},{\"x\":3,\"y\":4}]}",
      "{\"a.x\":{\"$ne\":2}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in array elements - $ne - does not match when field in any element equal to operand value",
    cdb_match_eval(
      "{\"a\":[{\"x\":1,\"y\":2},{\"x\":3,\"y\":4}]}",
      "{\"a.x\":{\"$ne\":3}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in array elements - $nin - matches when field in no element equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":[{\"x\":1,\"y\":2},{\"x\":3,\"y\":4}]}",
      "{\"a.x\":{\"$nin\":[2,4]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in array elements - $nin - mathches when field in any element equal to some element in operand array",
    cdb_match_eval(
      "{\"a\":[{\"x\":1,\"y\":2},{\"x\":3,\"y\":4}]}",
      "{\"a.x\":{\"$nin\":[5,3]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "specific element in array field - implicit $eq - matches when specified element equal to operand value",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.1\":3}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "specific element in array field - implicit $eq - does not match when specified element not equal to operand value",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.0\":3}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "specific element in array field - implicit $eq - does not match when no element exists at index",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.3\":2}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "specific element in array field - $ne - matches when specified element not equal to operand value",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.0\":{\"$ne\":3}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "specific element in array field - $ne - does not match when specified element equal to operand value",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.0\":{\"$ne\":5}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "specific element in array field - $ne - matches when specified element does not exist and operand value is not null",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.3\":{\"$ne\":2}}",
      NULL
    ),
    1
  );

  /**
   * This behaviour is different from MongoDB which doesn't interpret out of bounds index references as null
   */
  RUN_CASE(
    "specific element in array field - $ne - does not match when specified element does not exist and operand value is null",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.3\":{\"$ne\":null}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "specific element in array field - $nin - matches when specified element not equal to any element in operand array",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.0\":{\"$nin\":[3,2]}}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "specific element in array field - $nin - does not match when specified element equal to some element in operand array",
    cdb_match_eval(
      "{\"a\":[5,3,2]}",
      "{\"a.0\":{\"$nin\":[1,4,5]}}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "nested field in specific element in array - implicit $eq - matches when nested field in specified element equal to operand value",
    cdb_match_eval(
      "{\"a\":[{\"x\":3,\"y\":4},{\"x\":1,\"y\":2}]}",
      "{\"a.0.x\":3}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "nested field in specific element in array - implicit $eq - does not match when nested field in specified element not equal to operand value",
    cdb_match_eval(
      "{\"a\":[{\"x\":3,\"y\":4},{\"x\":1,\"y\":2}]}",
      "{\"a.0.x\":1}",
      NULL
    ),
    0
  );

  RUN_CASE(
    "specific element in nested arrays - implicit $eq - matches when specified element equal to operand value",
    cdb_match_eval(
      "{\"a\":[[1,2],[3,4]]}",
      "{\"a.1.1\":4}",
      NULL
    ),
    1
  );

  RUN_CASE(
    "specific element in nested arrays - implicit $eq - does not match when specified element not equal to operand value",
    cdb_match_eval(
      "{\"a\":[[1,2],[3,4]]}",
      "{\"a.0.0\":4}",
      NULL
    ),
    0
  );

  printf("tests run: %d\ntests failed: %d\n", g_tests_run, g_tests_failed);
  return 0;
}