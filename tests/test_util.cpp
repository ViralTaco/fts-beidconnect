#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <numeric>
#include <string>
#include <vector>

#include "Card.hpp"
#include "test_macros.hpp"
#include "util.h"

namespace {

std::vector<unsigned char> toBytes(const std::string& s)
{
    return std::vector<unsigned char>(s.begin(), s.end());
}

TEST(UtilTest, IsEqualMatchesIdenticalStrings)
{
    EXPECT_EQ(isEqual("BEID", 4, "BEID", 4), 1);
    EXPECT_EQ(isEqual("", 0, "", 0), 1);
}

TEST(UtilTest, IsEqualRejectsDifferentLengthOrContent)
{
    EXPECT_EQ(isEqual("BEID", 4, "BEI", 3), 0);
    EXPECT_EQ(isEqual("BEID", 4, "BEIE", 4), 0);
}

BEID_BUG_TEST(UtilTest, ISSUE24_IsEqualHandlesEmbeddedNullBytes)
{
    const char a[] = {'a', '\0', 'b'};
    const char b[] = {'a', '\0', 'c'};
    EXPECT_EQ(isEqual(a, 3, b, 3), 0);
}

TEST(UtilTest, Base64EncodeLenMatchesRfc4648Formula)
{
    EXPECT_EQ(base64encode_len(0), 0u);
    EXPECT_EQ(base64encode_len(1), 4u);
    EXPECT_EQ(base64encode_len(2), 4u);
    EXPECT_EQ(base64encode_len(3), 4u);
    EXPECT_EQ(base64encode_len(4), 8u);
    EXPECT_EQ(base64encode_len(6), 8u);
}

TEST(UtilTest, RawToBase64MatchesRfc4648VectorsLenAtLeast2)
{
    EXPECT_EQ(rawToBase64(toBytes("fo")), "Zm8=");
    EXPECT_EQ(rawToBase64(toBytes("foo")), "Zm9v");
    EXPECT_EQ(rawToBase64(toBytes("foob")), "Zm9vYg==");
    EXPECT_EQ(rawToBase64(toBytes("fooba")), "Zm9vYmE=");
    EXPECT_EQ(rawToBase64(toBytes("foobar")), "Zm9vYmFy");
}

TEST(UtilTest, Base64EncodeMatchesRfc4648VectorsLenAtLeast2)
{
    const std::string input = "foobar";
    std::vector<unsigned char> out(base64encode_len(input.size()), 0);
    size_t written = base64encode(reinterpret_cast<const unsigned char*>(input.data()), input.size(), out.data());
    EXPECT_EQ(written, 8u);
    EXPECT_EQ(std::string(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(written)), "Zm9vYmFy");
}

TEST(UtilTest, Base64ToRawMatchesRfc4648Vectors)
{
    EXPECT_EQ(base64ToRaw(""), toBytes(""));
    EXPECT_EQ(base64ToRaw("Zg=="), toBytes("f"));
    EXPECT_EQ(base64ToRaw("Zm8="), toBytes("fo"));
    EXPECT_EQ(base64ToRaw("Zm9v"), toBytes("foo"));
    EXPECT_EQ(base64ToRaw("Zm9vYg=="), toBytes("foob"));
    EXPECT_EQ(base64ToRaw("Zm9vYmE="), toBytes("fooba"));
    EXPECT_EQ(base64ToRaw("Zm9vYmFy"), toBytes("foobar"));
}

TEST(UtilTest, Base64DecodeAndDecodeLenRoundTrip)
{
    const std::string encoded = "Zm9vYmFy";
    size_t allocLen = base64decode_len(encoded);
    ASSERT_GE(allocLen, 6u);
    std::vector<unsigned char> plain(allocLen, 0xAA);
    size_t decodedLen = base64decode(encoded, plain.data());
    EXPECT_EQ(decodedLen, 6u);
    EXPECT_EQ(std::string(plain.begin(), plain.begin() + static_cast<std::ptrdiff_t>(decodedLen)), "foobar");
}

TEST(UtilTest, Base64RoundTripAll256ByteValues)
{
    std::vector<unsigned char> allBytes(256);
    std::iota(allBytes.begin(), allBytes.end(), 0);
    std::string b64 = rawToBase64(allBytes);
    EXPECT_EQ(b64.size(), base64encode_len(allBytes.size()));
    EXPECT_EQ(base64ToRaw(b64), allBytes);
}

TEST(UtilTest, CardFileLazyConversionBothDirections)
{
    const std::vector<unsigned char> raw = toBytes("Hello BeIDConnect!");
    CardFile fromRaw(raw);
    EXPECT_EQ(fromRaw.getRaw(), raw);
    const std::string b64 = fromRaw.getBase64();
    EXPECT_EQ(b64, "SGVsbG8gQmVJRENvbm5lY3Qh");

    CardFile fromB64(b64);
    EXPECT_EQ(fromB64.getBase64(), b64);
    EXPECT_EQ(fromB64.getRaw(), raw);
}

// ISSUE-01: unsigned underflow (len - 2) when len < 2 in rawToBase64 / base64encode
BEID_BUG_TEST(UtilTest, ISSUE01_RawToBase64EmptyAndSingleByte)
{
    EXPECT_EQ(rawToBase64({}), "");
    EXPECT_EQ(rawToBase64({'f'}), "Zg==");
}

BEID_BUG_TEST(UtilTest, ISSUE01_Base64EncodeEmptyAndSingleByte)
{
    std::array<unsigned char, 8> out{};
    const unsigned char oneByte = 'f';
    EXPECT_EQ(base64encode(&oneByte, 0, out.data()), 0u);
    EXPECT_EQ(base64encode(&oneByte, 1, out.data()), 4u);
    EXPECT_EQ(std::string(reinterpret_cast<const char*>(out.data()), 4), "Zg==");
}

// ISSUE-02: base64decode writes a trailing '\0' byte past decoded binary data
BEID_BUG_TEST(UtilTest, ISSUE02_Base64DecodeDoesNotOverwriteCanaryPastDecodedBytes)
{
    std::array<unsigned char, 7> buf{};
    buf.fill(0xCC);
    // "Zm9vYmFy" decodes to exactly 6 bytes ("foobar"); byte 6 must stay untouched
    size_t decodedLen = base64decode("Zm9vYmFy", buf.data());
    EXPECT_EQ(decodedLen, 6u);
    EXPECT_EQ(buf[6], 0xCC);
}

} // namespace
