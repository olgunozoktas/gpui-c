#ifndef GPUI_TEST_FRAMEWORK_H
#define GPUI_TEST_FRAMEWORK_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_test_passed = 0;
static int g_test_failed = 0;

#define TEST_ASSERT(cond)                                                              \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond);          \
            g_test_failed++;                                                           \
            return;                                                                    \
        }                                                                              \
    } while (0)

#define TEST_ASSERT_EQ_U64(a, b)                                                       \
    do {                                                                               \
        uint64_t _va = (uint64_t)(a);                                                  \
        uint64_t _vb = (uint64_t)(b);                                                  \
        if (_va != _vb) {                                                              \
            fprintf(stderr, "FAIL [%s:%d]: %s (%llu) != %s (%llu)\n",                  \
                    __FILE__, __LINE__, #a, (unsigned long long)_va,                   \
                    #b, (unsigned long long)_vb);                                      \
            g_test_failed++;                                                           \
            return;                                                                    \
        }                                                                              \
    } while (0)

#define TEST_ASSERT_NEAR_F(a, b, eps)                                                  \
    do {                                                                               \
        float _va = (float)(a);                                                        \
        float _vb = (float)(b);                                                        \
        if (!(fabsf(_va - _vb) <= (eps))) {                                            \
            fprintf(stderr, "FAIL [%s:%d]: %s (%.4f) != %s (%.4f) +/- %.4f\n",         \
                    __FILE__, __LINE__, #a, (double)_va, #b, (double)_vb, (double)(eps)); \
            g_test_failed++;                                                           \
            return;                                                                    \
        }                                                                              \
    } while (0)

#define RUN_TEST(fn)                                                                   \
    do {                                                                               \
        int _before = g_test_failed;                                                   \
        fn();                                                                          \
        if (g_test_failed == _before) {                                                \
            g_test_passed++;                                                           \
            printf("  [PASS] %s\n", #fn);                                              \
        } else {                                                                       \
            printf("  [FAIL] %s\n", #fn);                                              \
        }                                                                              \
    } while (0)

#define TEST_SUMMARY()                                                                 \
    do {                                                                               \
        printf("Summary: %d passed, %d failed\n", g_test_passed, g_test_failed);       \
        return g_test_failed == 0 ? 0 : 1;                                             \
    } while (0)

#endif /* GPUI_TEST_FRAMEWORK_H */
