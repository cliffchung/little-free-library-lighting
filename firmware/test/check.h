// Minimal test macros: count failures, print each one, exit nonzero from main.
#pragma once
#include <math.h>
#include <stdio.h>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond)                                                          \
  do {                                                                       \
    ++g_checks;                                                              \
    if (!(cond)) {                                                           \
      ++g_failures;                                                          \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                 \
    }                                                                        \
  } while (0)

#define CHECK_NEAR(actual, expected, tol)                                    \
  do {                                                                       \
    ++g_checks;                                                              \
    float a_ = (float)(actual), e_ = (float)(expected), t_ = (float)(tol);   \
    if (!(fabsf(a_ - e_) <= t_)) {                                           \
      ++g_failures;                                                          \
      printf("FAIL %s:%d: %s = %g, expected %g +/- %g\n", __FILE__,          \
             __LINE__, #actual, (double)a_, (double)e_, (double)t_);         \
    }                                                                        \
  } while (0)

static int check_report() {
  printf("%d checks, %d failed\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
