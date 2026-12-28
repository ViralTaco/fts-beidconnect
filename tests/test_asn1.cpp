#include <gtest/gtest.h>

#include <array>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "TestCerts.hpp"
#include "asn1.hpp"
#include "test_macros.hpp"

namespace {

TEST(Asn1Test, GetItemNavigatesNestedSequenceAndIntegers)
{
    // SEQUENCE { INTEGER 1, SEQUENCE { OCTET STRING "hi", INTEGER 42 } }
    const std::vector<unsigned char> der = {
        0x30, 0x0C,
        0x02, 0x01, 0x01,
        0x30, 0x07,
        0x04, 0x02, 'h', 'i',
        0x02, 0x01, 0x2A
    };

    ASN1_ITEM item{};
    ASSERT_EQ(asn1_get_item(der.data(), der.size(), "\1\1", &item), 0);
    EXPECT_EQ(item.tag, ASN_INTEGER);
    ASSERT_EQ(item.l_data, 1u);
    EXPECT_EQ(item.p_data[0], 0x01);

    ASSERT_EQ(asn1_get_item(der.data(), der.size(), "\1\2\1", &item), 0);
    EXPECT_EQ(item.tag, ASN_OCTET_STRING);
    ASSERT_EQ(item.l_data, 2u);
    EXPECT_EQ(std::memcmp(item.p_data, "hi", 2), 0);

    ASSERT_EQ(asn1_get_item(der.data(), der.size(), "\1\2\2", &item), 0);
    EXPECT_EQ(item.tag, ASN_INTEGER);
    ASSERT_EQ(item.l_data, 1u);
    EXPECT_EQ(item.p_data[0], 0x2A);

    EXPECT_EQ(asn1_get_item(der.data(), der.size(), "\1\3", &item), E_ASN_ITEM_NOT_FOUND);
}

TEST(Asn1Test, FindItemFindsTagInLinearSequence)
{
    // Linear TLV list: INTEGER(1), OCTET_STRING("ab"), CONTEXT CONSTRUCTED [3] { INTEGER(5) }
    const std::vector<unsigned char> tlvs = {
        0x02, 0x01, 0x01,
        0x04, 0x02, 'a', 'b',
        0xA3, 0x03, 0x02, 0x01, 0x05
    };

    ASN1_ITEM item{};
    ASSERT_EQ(asn1_find_item(tlvs.data(), tlvs.size(), ASN_OCTET_STRING, &item), 0);
    ASSERT_EQ(item.l_data, 2u);
    EXPECT_EQ(std::memcmp(item.p_data, "ab", 2), 0);

    ASSERT_EQ(asn1_find_item(tlvs.data(), tlvs.size(), ASN_SE(3), &item), 0);
    EXPECT_EQ(item.l_data, 3u);

    EXPECT_EQ(asn1_find_item(tlvs.data(), tlvs.size(), ASN_BOOLEAN, &item), E_ASN_ITEM_NOT_FOUND);
}

TEST(Asn1Test, FindItemSimpleFindsRawTagByte)
{
    const std::vector<unsigned char> tlvs = {
        0x02, 0x01, 0x07,
        0x04, 0x03, 'x', 'y', 'z'
    };
    ASN1_ITEM item{};
    ASSERT_EQ(asn1_find_item_simple(tlvs.data(), tlvs.size(), 0x04, &item), 0);
    ASSERT_EQ(item.l_data, 3u);
    EXPECT_EQ(std::memcmp(item.p_data, "xyz", 3), 0);
    EXPECT_EQ(asn1_find_item_simple(tlvs.data(), tlvs.size(), 0x05, &item), E_ASN_ITEM_NOT_FOUND);
}

TEST(Asn1Test, OidDecodeAndOid2StrKnownOids)
{
    // 1.2.840.113549.1.1.1 (rsaEncryption)
    std::vector<unsigned char> rsaOid = {0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01};
    EXPECT_EQ(oid2str(rsaOid.data(), rsaOid.size()), "1.2.840.113549.1.1.1");

    // 1.2.840.10045.2.1 (id-ecPublicKey)
    std::vector<unsigned char> ecOid = {0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x02, 0x01};
    EXPECT_EQ(oid2str(ecOid.data(), ecOid.size()), "1.2.840.10045.2.1");

    // 2.16.840.1.101.3.4.2.1 (id-sha256)
    std::vector<unsigned char> sha256Oid = {0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01};
    EXPECT_EQ(oid2str(sha256Oid.data(), sha256Oid.size()), "2.16.840.1.101.3.4.2.1");

    unsigned int arcs[16]{};
    size_t arcCount = 16;
    int decoded = asn1_dec_oid(rsaOid.data(), rsaOid.size(), arcs, &arcCount);
    EXPECT_EQ(decoded, 7);
    EXPECT_EQ(arcCount, 7u);
    EXPECT_EQ(arcs[0], 1u);
    EXPECT_EQ(arcs[1], 2u);
    EXPECT_EQ(arcs[2], 840u);
    EXPECT_EQ(arcs[3], 113549u);
}

TEST(Asn1Test, Bitstring2UiDecodesKeyUsageBits)
{
    // Unused bits = 0, byte = 0xC0 (bits 0 and 1 set => digitalSignature | nonRepudiation = 0x03)
    unsigned char bs[] = {0x00, 0xC0};
    EXPECT_EQ(asn_bitstring2ui(bs, sizeof(bs)), 0x03u);

    unsigned char emptyBs[] = {0x00};
    EXPECT_EQ(asn_bitstring2ui(emptyBs, sizeof(emptyBs)), 0u);
}

TEST(Asn1Test, CompareItemsAndPrintableDnOnSpecimenCert)
{
    auto cert = beidtest::decodeUnpaddedDer(beidtest::kRsaRootCertB64);
    ASN1_ITEM issuer{};
    ASN1_ITEM subject{};
    ASSERT_EQ(asn1_get_item(cert.data(), cert.size(), "\1\1\4", &issuer), 0);
    ASSERT_EQ(asn1_get_item(cert.data(), cert.size(), "\1\1\6", &subject), 0);
    // Root CA is self-signed so issuer == subject
    EXPECT_EQ(asn_compare_items(&issuer, &subject), 0);

    char* dnStr = nullptr;
    size_t dnLen = 0;
    ASSERT_EQ(get_printable_dn(&subject, &dnStr, &dnLen), 0);
    ASSERT_NE(dnStr, nullptr);
    std::string dn(dnStr, dnLen);
    std::free(dnStr);
    EXPECT_NE(dn.find("/C=BE"), std::string::npos);
    EXPECT_NE(dn.find("/CN=\"eID TEST Root CA\""), std::string::npos);
}

TEST(Asn1Test, EncodeListCreatesValidDerSequenceOfTwoIntegers)
{
    ASN1_LIST list{};
    unsigned char r[] = {0x00, 0x81, 0x02, 0x03};
    unsigned char s[] = {0x11, 0x22, 0x33};

    ASSERT_EQ(asn1_add_item(&list, ASN_SEQUENCE, nullptr, 0, 2), 0);
    ASSERT_EQ(asn1_add_item(&list, ASN_INTEGER, r, sizeof(r), 0), 0);
    ASSERT_EQ(asn1_add_item(&list, ASN_INTEGER, s, sizeof(s), 0), 0);

    std::array<unsigned char, 64> out{};
    size_t outLen = out.size();
    ASSERT_EQ(asn1_encode_list(&list, out.data(), &outLen), 0);
    asn_clear_list(&list);

    // Verify by decoding back with asn1_get_item
    ASN1_ITEM decodedR{};
    ASN1_ITEM decodedS{};
    ASSERT_EQ(asn1_get_item(out.data(), outLen, "\1\1", &decodedR), 0);
    ASSERT_EQ(asn1_get_item(out.data(), outLen, "\1\2", &decodedS), 0);
    EXPECT_EQ(decodedR.tag, ASN_INTEGER);
    EXPECT_EQ(decodedS.tag, ASN_INTEGER);
    ASSERT_EQ(decodedR.l_data, sizeof(r));
    ASSERT_EQ(decodedS.l_data, sizeof(s));
    EXPECT_EQ(std::memcmp(decodedR.p_data, r, sizeof(r)), 0);
    EXPECT_EQ(std::memcmp(decodedS.p_data, s, sizeof(s)), 0);
}

// ISSUE-05: null/empty input, extended tag past offset 4, and out-of-bounds length
BEID_BUG_TEST(Asn1Test, ISSUE05_GetItemRejectsNullAndEmptyBuffer)
{
    ASN1_ITEM item{};
    EXPECT_NE(asn1_get_item(nullptr, 0, "\1", &item), 0);
    const unsigned char dummy = 0x30;
    EXPECT_NE(asn1_get_item(&dummy, 0, "\1", &item), 0);
}

BEID_BUG_TEST(Asn1Test, ISSUE05_GetItemRejectsLengthExceedingBuffer)
{
    // SEQUENCE claiming length 100 in a 4-byte buffer
    const std::vector<unsigned char> truncated = {0x30, 0x64, 0x02, 0x01};
    ASN1_ITEM item{};
    EXPECT_EQ(asn1_get_item(truncated.data(), truncated.size(), "\1", &item), E_ASN_INCOMPLETE);
}

BEID_BUG_TEST(Asn1Test, ISSUE05_FindItemHandlesExtendedTagPastOffset4)
{
    // 6-byte prefix (OCTET_STRING of 4 bytes), then extended context tag [31] (0x9F 0x1F) with 1-byte value
    const std::vector<unsigned char> tlvs = {
        0x04, 0x04, 'a', 'b', 'c', 'd',
        0x9F, 0x1F, 0x01, 0x77
    };
    ASN1_ITEM item{};
    ASSERT_EQ(asn1_find_item(tlvs.data(), tlvs.size(), ASN_TE(31), &item), 0);
    ASSERT_EQ(item.l_data, 1u);
    EXPECT_EQ(item.p_data[0], 0x77);
}

// ISSUE-06: X.690 arc 2 with second subidentifier >= 40, and maxOidLen == 1 overflow
BEID_BUG_TEST(Asn1Test, ISSUE06_Oid2StrHandlesArc2SecondSubidGe40)
{
    // OID 2.48 => 2*40 + 48 = 128 => DER 0x81 0x00
    std::vector<unsigned char> oid2_48 = {0x81, 0x00};
    EXPECT_EQ(oid2str(oid2_48.data(), oid2_48.size()), "2.48");
}

BEID_BUG_TEST(Asn1Test, ISSUE06_DecOidRespectsMaxOidLenOne)
{
    std::vector<unsigned char> oid = {0x2A, 0x01};
    unsigned int buf[2] = {0xDEADBEEFu, 0xCAFEBABEu};
    size_t maxLen = 1;
    asn1_dec_oid(oid.data(), oid.size(), buf, &maxLen);
    EXPECT_LE(maxLen, 1u);
    EXPECT_EQ(buf[1], 0xCAFEBABEu);
}

// ISSUE-07: asn_bitstring2ui >32 bits UB and get_printable_dn empty SEQUENCE underflow
BEID_BUG_TEST(Asn1Test, ISSUE07_PrintableDnEmptySequenceReturnsZeroLength)
{
    unsigned char emptySeq[] = {0x30, 0x00};
    ASN1_ITEM dnItem{};
    dnItem.tag = ASN_SEQUENCE;
    dnItem.p_data = emptySeq + 2;
    dnItem.l_data = 0;

    char* out = nullptr;
    size_t outLen = 42;
    ASSERT_EQ(get_printable_dn(&dnItem, &out, &outLen), 0);
    EXPECT_EQ(outLen, 0u);
    std::free(out);
}

// ISSUE-08: asn1_encode_list buffer overflow when output buffer is too small
BEID_BUG_TEST(Asn1Test, ISSUE08_EncodeListDoesNotOverflowSmallOutputBuffer)
{
    ASN1_LIST list{};
    unsigned char payload[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    ASSERT_EQ(asn1_add_item(&list, ASN_SEQUENCE, nullptr, 0, 1), 0);
    ASSERT_EQ(asn1_add_item(&list, ASN_OCTET_STRING, payload, sizeof(payload), 0), 0);

    std::array<unsigned char, 16> guarded{};
    guarded.fill(0xEE);
    size_t outLen = 4; // intentionally too small (needs 14 bytes)
    EXPECT_EQ(asn1_encode_list(&list, guarded.data(), &outLen), E_ASN_OUTBUF_TOO_SMALL);
    asn_clear_list(&list);
    for (size_t i = 4; i < guarded.size(); ++i) {
        EXPECT_EQ(guarded[i], 0xEE) << "Buffer overflow at index " << i;
    }
}

} // namespace
