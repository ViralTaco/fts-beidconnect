#pragma once

#include <gtest/gtest.h>

// BEID_BUG_TEST / BEID_BUG_TEST_F capture the expected (correct) behavior for
// issues identified in the common/ audit (ISSUE-01 .. ISSUE-24).
//
// They are prefixed with DISABLED_ by default so baseline `ctest` runs cleanly
// against unpatched common/ without triggering segfaults, OOMs, or infinite
// hangs. Each atomic per-issue fix commit promotes its corresponding
// BEID_BUG_TEST to an active TEST / TEST_F.
//
// To run them before fixing, configure with:
//   -DBEIDCONNECT_ENABLE_UNFIXED_BUG_TESTS=ON
// or pass `--gtest_also_run_disabled_tests --gtest_filter=...` to a test binary.
#ifdef BEIDCONNECT_ENABLE_UNFIXED_BUG_TESTS
#define BEID_BUG_TEST(Suite, Name) TEST(Suite, Name)
#define BEID_BUG_TEST_F(Fixture, Name) TEST_F(Fixture, Name)
#else
#define BEID_BUG_TEST(Suite, Name) TEST(Suite, DISABLED_##Name)
#define BEID_BUG_TEST_F(Fixture, Name) TEST_F(Fixture, DISABLED_##Name)
#endif
