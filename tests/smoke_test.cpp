#include <gtest/gtest.h>

// Proves that the build, GoogleTest and ctest are wired together. The first
// real test replaces it.
TEST(Smoke, TestSetupWorks) { EXPECT_EQ(1 + 1, 2); }
