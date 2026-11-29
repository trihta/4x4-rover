#include "test.h"
std::vector<TestCase> &testList() { static std::vector<TestCase> l; return l; }
int g_failures = 0;
const char *g_current = "";
int main() {
  int n = 0;
  for (auto &t : testList()) {
    g_current = t.name;
    int before = g_failures;
    t.fn();
    printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", t.name);
    n++;
  }
  printf("\n%d tests, %d failed checks\n", n, g_failures);
  return g_failures ? 1 : 0;
}
