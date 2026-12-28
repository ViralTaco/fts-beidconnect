#include <gtest/gtest.h>

#include <cstring>

#include "hash.h"
#include "test_macros.hpp"

namespace {

TEST(HashTest, DigestLengthsForSupportedAlgorithms)
{
    EXPECT_EQ(hash_length_for_algo(DIGEST_ALGO_SHA256), 32u);
    EXPECT_EQ(hash_length_for_algo(DIGEST_ALGO_SHA384), 48u);
    EXPECT_EQ(hash_length_for_algo(DIGEST_ALGO_SHA512), 64u);
    EXPECT_EQ(hash_length_for_algo(999), 0u);
}

TEST(HashTest, DigestInfoHeadersAndLengthsForSupportedAlgorithms)
{
    EXPECT_EQ(hash_length_for_algoheader(DIGEST_ALGO_SHA256), 19u);
    EXPECT_EQ(hash_length_for_algoheader(DIGEST_ALGO_SHA384), 19u);
    EXPECT_EQ(hash_length_for_algoheader(DIGEST_ALGO_SHA512), 19u);

    ASSERT_NE(hash_header_for_algo(DIGEST_ALGO_SHA256), nullptr);
    ASSERT_NE(hash_header_for_algo(DIGEST_ALGO_SHA384), nullptr);
    ASSERT_NE(hash_header_for_algo(DIGEST_ALGO_SHA512), nullptr);
    EXPECT_EQ(hash_header_for_algo(999), nullptr);

    EXPECT_EQ(std::memcmp(hash_header_for_algo(DIGEST_ALGO_SHA256), DIGEST_ALGO_SHA256_HEAD, 19), 0);
    EXPECT_EQ(std::memcmp(hash_header_for_algo(DIGEST_ALGO_SHA384), DIGEST_ALGO_SHA384_HEAD, 19), 0);
    EXPECT_EQ(std::memcmp(hash_header_for_algo(DIGEST_ALGO_SHA512), DIGEST_ALGO_SHA512_HEAD, 19), 0);
}

TEST(HashTest, Algo2StrParsesStandardNames)
{
    EXPECT_EQ(algo2str("SHA256"), static_cast<unsigned int>(DIGEST_ALGO_SHA256));
    EXPECT_EQ(algo2str("SHA-256"), static_cast<unsigned int>(DIGEST_ALGO_SHA256));
    EXPECT_EQ(algo2str("SHA384"), static_cast<unsigned int>(DIGEST_ALGO_SHA384));
    EXPECT_EQ(algo2str("SHA-384"), static_cast<unsigned int>(DIGEST_ALGO_SHA384));
    EXPECT_EQ(algo2str("SHA512"), static_cast<unsigned int>(DIGEST_ALGO_SHA512));
    EXPECT_EQ(algo2str("SHA-512"), static_cast<unsigned int>(DIGEST_ALGO_SHA512));
}

// ISSUE-14: hash_length_for_algoheader returns (size_t)-1 instead of 0 on unknown algo
BEID_BUG_TEST(HashTest, ISSUE14_UnknownAlgoHeaderLengthReturnsZero)
{
    EXPECT_EQ(hash_length_for_algoheader(999), 0u);
}

// ISSUE-14: algo2str crashes on nullptr and silently maps unknown algos to SHA256
BEID_BUG_TEST(HashTest, ISSUE14_Algo2StrHandlesNullCaseAndUnknownSafely)
{
    EXPECT_EQ(algo2str(nullptr), 0u);
    EXPECT_EQ(algo2str("MD5"), 0u);
    EXPECT_EQ(algo2str("INVALID"), 0u);
    EXPECT_EQ(algo2str("sha-384"), static_cast<unsigned int>(DIGEST_ALGO_SHA384));
}

} // namespace
