#include "chikkadb.h"
#include <stdio.h>

int main() {
  int res = cdb_match_eval("{\"a\":1,\"x\":2}", "{ \"a\":\"a\",\"b\":1}");
  printf("%d\n", res);
  return 0;
}