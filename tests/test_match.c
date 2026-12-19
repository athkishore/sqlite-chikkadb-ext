#include "chikkadb.h"
#include <stdio.h>

int main() {
  int res = cdb_match_eval("{\"a\":1}", "{ \"b\":\"a\"}");
  printf("%d\n", res);
  return 0;
}