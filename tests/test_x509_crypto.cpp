#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "TestCerts.hpp"
#include "asn1.hpp"
#include "crypto.h"
#include "test_macros.hpp"
#include "x509Util.h"

namespace {

TEST(X509UtilTest, GetKeyInfoParsesRsaSpecimenCertificate)
{
    auto cert = beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64);
    int keyType = -1;
    size_t keySize = 0;

    ASSERT_EQ(getKeyInfo(cert.data(), cert.size(), &keyType, &keySize), 0);
    EXPECT_EQ(keyType, X509_KEYTYPE_RSA);
    // RSA-2048 modulus in DER INTEGER has 256 bytes + 1 leading 0x00 sign byte
    EXPECT_GE(keySize, 256u);
    EXPECT_LE(keySize, 257u);
}

TEST(X509UtilTest, GetKeyInfoParsesEcSpecimenCertificate)
{
    auto cert = beidtest::decodeUnpaddedDer(beidtest::kEcSignCertB64);
    int keyType = -1;
    size_t keySize = 0;

    ASSERT_EQ(getKeyInfo(cert.data(), cert.size(), &keyType, &keySize), 0);
    EXPECT_EQ(keyType, X509_KEYTYPE_EC);
    // Uncompressed P-384 point is 97 bytes (0x04 || X(48) || Y(48))
    EXPECT_GT(keySize, 0u);
}

TEST(X509UtilTest, GetKeyInfoReturnsNotFoundForCertWithoutSpki)
{
    // SEQUENCE { SEQUENCE { INTEGER 1 } } -> no 7th element
    const std::vector<unsigned char> minimal = {0x30, 0x05, 0x30, 0x03, 0x02, 0x01, 0x01};
    int keyType = -1;
    size_t keySize = 0;
    EXPECT_EQ(getKeyInfo(minimal.data(), minimal.size(), &keyType, &keySize), E_ASN_ITEM_NOT_FOUND);
}

// ISSUE-09: getKeyInfo only checks ret == E_ASN_ITEM_NOT_FOUND, dereferencing uninitialized ASN1_ITEM on other errors
BEID_BUG_TEST(X509UtilTest, ISSUE09_GetKeyInfoRejectsTruncatedDerWithoutUB)
{
    const std::vector<unsigned char> truncated = {0x30, 0x82};
    int keyType = -1;
    size_t keySize = 0;
    EXPECT_NE(getKeyInfo(truncated.data(), truncated.size(), &keyType, &keySize), 0);
}

#if WITH_OPENSSL
TEST(CryptoTest, VerifySignatureValidatesSelfSignedRootCertificate)
{
    auto cert = beidtest::decodeUnpaddedDer(beidtest::kRsaRootCertB64);
    ASSERT_GT(cert.size(), 10u);

    // Extract tbsCertificate DER slice (including its tag + length bytes)
    ASN1_ITEM certSeq{};
    ASN1_ITEM tbsContent{};
    ASN1_ITEM sigBitString{};
    ASSERT_EQ(asn1_get_item(cert.data(), cert.size(), "\1", &certSeq), 0);
    ASSERT_EQ(asn1_get_item(cert.data(), cert.size(), "\1\1", &tbsContent), 0);
    ASSERT_EQ(asn1_get_item(cert.data(), cert.size(), "\1\3", &sigBitString), 0);
    ASSERT_GT(sigBitString.l_data, 1u);
    ASSERT_EQ(sigBitString.p_data[0], 0x00); // unused bits == 0

    unsigned char* tbsStart = certSeq.p_data;
    auto tbsLen = static_cast<unsigned int>((tbsContent.p_data + tbsContent.l_data) - tbsStart);
    std::vector<unsigned char> tbs(tbsStart, tbsStart + tbsLen);
    std::vector<unsigned char> sig(sigBitString.p_data + 1, sigBitString.p_data + sigBitString.l_data);

    // Valid signature
    EXPECT_EQ(verifySignature(tbs.data(), static_cast<unsigned int>(tbs.size()), "SHA256",
                              cert.data(), static_cast<int>(cert.size()),
                              sig.data(), static_cast<unsigned int>(sig.size())),
              0);

    // Tampered signature must fail
    auto badSig = sig;
    badSig[0] ^= 0xFF;
    EXPECT_EQ(verifySignature(tbs.data(), static_cast<unsigned int>(tbs.size()), "SHA256",
                              cert.data(), static_cast<int>(cert.size()),
                              badSig.data(), static_cast<unsigned int>(badSig.size())),
              -1);

    // Tampered plaintext must fail
    auto badTbs = tbs;
    badTbs[badTbs.size() / 2] ^= 0x01;
    EXPECT_EQ(verifySignature(badTbs.data(), static_cast<unsigned int>(badTbs.size()), "SHA256",
                              cert.data(), static_cast<int>(cert.size()),
                              sig.data(), static_cast<unsigned int>(sig.size())),
              -1);

    // Invalid certificate DER must fail
    const std::vector<unsigned char> garbage = {0x01, 0x02, 0x03, 0x04};
    EXPECT_EQ(verifySignature(tbs.data(), static_cast<unsigned int>(tbs.size()), "SHA256",
                              garbage.data(), static_cast<int>(garbage.size()),
                              sig.data(), static_cast<unsigned int>(sig.size())),
              -1);
}

// ISSUE-15: verifySignature does not check hashalg == nullptr or unknown digest or negative l_cert
BEID_BUG_TEST(CryptoTest, ISSUE15_VerifySignatureRejectsNullOrUnknownDigest)
{
    auto cert = beidtest::decodeUnpaddedDer(beidtest::kRsaRootCertB64);
    unsigned char data[4] = {1, 2, 3, 4};
    unsigned char sig[4] = {5, 6, 7, 8};
    EXPECT_EQ(verifySignature(data, sizeof(data), nullptr, cert.data(), static_cast<int>(cert.size()), sig, sizeof(sig)), -1);
    EXPECT_EQ(verifySignature(data, sizeof(data), "NOT_A_DIGEST", cert.data(), static_cast<int>(cert.size()), sig, sizeof(sig)), -1);
    EXPECT_EQ(verifySignature(data, sizeof(data), "SHA256", cert.data(), -1, sig, sizeof(sig)), -1);
}
#endif

} // namespace
