#pragma once
// A very small test runner: TEST(name) { CHECK(...); } and run_tests.sh.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

struct TestCase { const char *name; std::function<void()> fn; };
std::vector<TestCase> &testList();
extern int g_failures;
extern const char *g_current;

#define TEST(name)                                                     \
  static void name();                                                  \
  static struct name##_reg { name##_reg() { testList().push_back({#name, name}); } } name##_inst; \
  static void name()

#define CHECK(cond)                                                                       \
  do {                                                                                    \
    if (!(cond)) { g_failures++; printf("  FAIL %s:%d in %s: %s\n", __FILE__, __LINE__, g_current, #cond); } \
  } while (0)

#define CHECK_NEAR(a, b, eps)                                                             \
  do {                                                                                    \
    double _a = (a), _b = (b);                                                            \
    if (!(std::fabs(_a - _b) <= (eps))) {                                                 \
      g_failures++;                                                                       \
      printf("  FAIL %s:%d in %s: %s = %g, expected %g\n", __FILE__, __LINE__, g_current, #a, _a, _b); \
    }                                                                                     \
  } while (0)

// Deterministic random numbers for the fuzz tests (same run every time).
struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 2654435761u + 1) {}
  uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)s; }
  uint32_t below(uint32_t n) { return n ? next() % n : 0; }
};
