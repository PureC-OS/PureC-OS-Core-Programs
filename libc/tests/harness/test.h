#ifndef PC_TEST_H
#define PC_TEST_H

#include <stdio.h>

extern int test_failed;
extern int test_passed;

#define TEST_FAIL(...) do { test_failed++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } while (0)
#define TEST_PASS() (test_passed++)

#define TEST_DEFINE_COUNTERS int test_failed, test_passed;

static inline int test_summary(const char *suite)
{
    printf("\n%s: %d passed, %d failed\n", suite, test_passed, test_failed);
    return test_failed ? 1 : 0;
}

#endif
