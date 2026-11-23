// Minimal test helpers shared by all desktop test programs.

#pragma once

#include <cmath>
#include <cstdio>

static int g_failures = 0;

// Compares doubles with a small tolerance (floating point is not exact).
// The tolerance is RELATIVE (one part per million of the expected value),
// with a floor of 1e-6 for values near zero. Relative is needed because
// ArduinoJson stores decimals as float (~7 significant digits) to save RAM,
// so 165.04 comes back as 165.039993.
#define EXPECT_NEAR(actual, expected)                                          \
    do {                                                                       \
        double a_ = (actual), e_ = (expected);                                 \
        double tol_ = std::fmax(1e-6, std::fabs(e_) * 1e-6);                   \
        if (std::fabs(a_ - e_) > tol_) {                                       \
            std::printf("  FAIL %s:%d  %s = %.6f, expected %.6f\n", __FILE__,  \
                        __LINE__, #actual, a_, e_);                            \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

#define EXPECT_TRUE(cond)                                                      \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

// Prints the summary and returns the process exit code (0 = success).
static int reportResults() {
    if (g_failures == 0) {
        std::printf("\nALL TESTS PASSED\n");
        return 0;
    }
    std::printf("\n%d CHECK(S) FAILED\n", g_failures);
    return 1;
}
