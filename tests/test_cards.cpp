#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "BEIDCard.hpp"
#include "CardFactory.hpp"
#include "MockCardReader.hpp"
#include "TestCerts.hpp"
#include "VirtualCard.hpp"
#include "VirtualReader.hpp"
#include "asn1.hpp"
#include "hash.h"
#include "test_macros.hpp"

namespace {

TEST(CardFactoryTest, RecognizesAllBeidAndVirtualAtrs)
{
    const std::vector<std::string> beidAtrs = {
        "3B9813400AA503010101AD1311",
        "3B9813402AD000480101AD1311",
        "3B9894400AA503010101AD1310",
        "3B989440FFA503010101AD1310",
        "3B9895400AA507010101AD1320",
        "3B989540FFD000480101AD1321",
        "3B7F96000080318065B085040120120FFF829000",
    };

    for (const auto& atr : beidAtrs) {
        auto reader = std::make_shared<beidtest::MockCardReader>("Reader", atr);
        auto card = CardFactory::createCard(reader);
        ASSERT_NE(card, nullptr) << "Expected BEIDCard for ATR " << atr;
        EXPECT_EQ(card->type(), CARD_TYPE_BEID);
        EXPECT_EQ(card->strType(), "BEID");
    }

    auto virtualReader = std::make_shared<beidtest::MockCardReader>("Virtual", "virtualcard");
    auto virtualCard = CardFactory::createCard(virtualReader);
    ASSERT_NE(virtualCard, nullptr);
    EXPECT_EQ(virtualCard->strType(), "BEID");

    auto pkcs15Reader = std::make_shared<beidtest::MockCardReader>("PKCS15", beidtest::kPkcs15Atr);
    EXPECT_EQ(CardFactory::createCard(pkcs15Reader), nullptr);

    auto pkcs11Reader = std::make_shared<beidtest::MockCardReader>("PKCS11", "pkcs11");
    EXPECT_EQ(CardFactory::createCard(pkcs11Reader), nullptr);

    auto unknownReader = std::make_shared<beidtest::MockCardReader>("Unknown", "3B0000");
    EXPECT_EQ(CardFactory::createCard(unknownReader), nullptr);
}

TEST(BeidCardTest, GetFileReadsAllCardFilesAndStripsDerPadding)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    reader->populateRsaSpecimenFiles();
    BEIDCard card(reader);

    auto idFile = card.getFile(CardFiles::Id);
    EXPECT_EQ(idFile->getRaw(), base64ToRaw(beidtest::kIdFileB64));

    auto photoFile = card.getFile(CardFiles::Photo);
    EXPECT_EQ(photoFile->getRaw(), base64ToRaw(beidtest::kPhotoB64));

    // Padded sign cert must be trimmed to exact DER length via DEREncodedCertificate optimization
    auto signCert = card.getFile(CardFiles::Signcert);
    EXPECT_EQ(signCert->getRaw(), beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64));
    EXPECT_LT(signCert->getRaw().size(), base64ToRaw(beidtest::kRsaSignCertPaddedB64).size());

    auto authCert = card.getFile(CardFiles::Authcert);
    EXPECT_EQ(authCert->getRaw(), beidtest::decodeUnpaddedDer(beidtest::kRsaAuthCertPaddedB64));

    std::vector<std::shared_ptr<const CardFile>> subCAs;
    std::shared_ptr<const CardFile> rootCert;
    card.readCertificateChain(subCAs, rootCert);
    ASSERT_EQ(subCAs.size(), 1u);
    EXPECT_EQ(subCAs[0]->getRaw(), beidtest::decodeUnpaddedDer(beidtest::kRsaCaCertPaddedB64));
    EXPECT_EQ(rootCert->getRaw(), beidtest::decodeUnpaddedDer(beidtest::kRsaRootCertB64));

    EXPECT_EQ(reader->beginCount, reader->endCount);
    EXPECT_GT(reader->beginCount, 0);
}

TEST(BeidCardTest, ReadFileHandles6CxxRetryAnd6B00Eof)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    int readCalls = 0;
    reader->customApduHandler = [&](const CardAPDU& cmd) -> CardAPDUResponse {
        const auto& b = cmd.GetAPDU();
        if (b[1] == 0xA4) {
            return beidtest::makeSwResponse(0x9000);
        }
        if (b[1] == 0xB0) {
            ++readCalls;
            if (readCalls == 1) {
                // Tell reader exact remaining length is 4 bytes
                return beidtest::makeSwResponse(0x6C04);
            }
            if (readCalls == 2) {
                EXPECT_EQ(b[4], 0x04);
                return beidtest::makeApduResponse({0xAA, 0xBB, 0xCC, 0xDD}, 0x9000);
            }
            return beidtest::makeSwResponse(0x6B00);
        }
        return beidtest::makeSwResponse(0x9000);
    };

    BEIDCard card(reader);
    auto f = card.getFile(CardFiles::Id);
    EXPECT_EQ(f->getRaw(), (std::vector<unsigned char>{0xAA, 0xBB, 0xCC, 0xDD}));
    EXPECT_EQ(readCalls, 2);
}

TEST(BeidCardTest, GetCardDataParsesAndCachesAppletVersion)
{
    auto reader17 = std::make_shared<beidtest::MockCardReader>();
    reader17->appletVersionByte = 0x17;
    BEIDCard card17(reader17);
    auto data1 = card17.getCardData();
    EXPECT_EQ(data1.at("AppletVersion"), "1.7");
    const size_t apduCountAfterFirst = reader17->allApdus.size();
    auto data2 = card17.getCardData();
    EXPECT_EQ(data2.at("AppletVersion"), "1.7");
    EXPECT_EQ(reader17->allApdus.size(), apduCountAfterFirst);

    auto reader18 = std::make_shared<beidtest::MockCardReader>();
    reader18->appletVersionByte = 0x18;
    BEIDCard card18(reader18);
    EXPECT_EQ(card18.getCardData().at("AppletVersion"), "1.8");
}

TEST(BeidCardTest, SelectKeySendsCorrectMseSetForRsaAndEc)
{
    // Applet 1.7 RSA NonRep -> 00 22 41 B6 05 04 80 01 84 83
    auto rsaReader = std::make_shared<beidtest::MockCardReader>();
    rsaReader->populateRsaSpecimenFiles();
    BEIDCard rsaCard(rsaReader);
    auto rsaSignCert = beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64);
    rsaCard.selectKey(CardKeys::NonRep, rsaSignCert);
    EXPECT_EQ(rsaReader->lastMseSetApdu,
              (std::vector<unsigned char>{0x00, 0x22, 0x41, 0xB6, 0x05, 0x04, 0x80, 0x01, 0x84, 0x83}));

    // Wrong certificate throws SRC_CERT_NOT_FOUND
    EXPECT_THROW(rsaCard.selectKey(CardKeys::Auth, rsaSignCert), BeidConnectException);

    // Applet 1.8 EC Auth -> 00 22 41 B6 05 04 80 40 84 82
    auto ecReader = std::make_shared<beidtest::MockCardReader>();
    ecReader->populateEcSpecimenFiles();
    BEIDCard ecCard(ecReader);
    auto ecAuthCert = beidtest::decodeUnpaddedDer(beidtest::kEcAuthCertB64);
    ecCard.selectKey(CardKeys::Auth, ecAuthCert);
    EXPECT_EQ(ecReader->lastMseSetApdu,
              (std::vector<unsigned char>{0x00, 0x22, 0x41, 0xB6, 0x05, 0x04, 0x80, 0x40, 0x84, 0x82}));
}

TEST(BeidCardTest, LogonEncodesBcdPinValidatesLengthAndHandlesPinPad)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    BEIDCard card(reader);

    char pin4[] = "1234";
    card.logon(4, pin4);
    EXPECT_EQ(reader->lastVerifyPinApdu,
              (std::vector<unsigned char>{0x00, 0x20, 0x00, 0x01, 0x08, 0x24, 0x12, 0x34, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}));

    char pin5[] = "12345";
    card.logon(5, pin5);
    EXPECT_EQ(reader->lastVerifyPinApdu,
              (std::vector<unsigned char>{0x00, 0x20, 0x00, 0x01, 0x08, 0x25, 0x12, 0x34, 0x5F, 0xFF, 0xFF, 0xFF, 0xFF}));

    char shortPin[] = "123";
    EXPECT_THROW(card.logon(3, shortPin), BeidConnectException);

    char longPin[] = "1234567890123";
    EXPECT_THROW(card.logon(13, longPin), BeidConnectException);

    reader->pinVerifySw = 0x63C2;
    try {
        card.logon(4, pin4);
        FAIL() << "Expected CardException";
    } catch (const CardException& ex) {
        EXPECT_EQ(ex.getSW(), 0x63C2);
        EXPECT_STREQ(ex.result(), BeidConnect_Result::pin_2_attempts_left);
    }

    // PINPad reader with empty PIN delegates to verify_pinpad
    auto pinpadReader = std::make_shared<beidtest::MockCardReader>("PinPad", beidtest::kBeidApplet17Atr, true);
    BEIDCard pinpadCard(pinpadReader);
    char emptyPin[] = "";
    pinpadCard.logon(0, emptyPin);
    EXPECT_TRUE(pinpadReader->verifyPinpadCalled);
    EXPECT_EQ(pinpadReader->lastPinpadFormat, 0x89);
    EXPECT_EQ(pinpadReader->lastPinpadBlock, 0x47);
    EXPECT_EQ(pinpadReader->lastPinpadLenFormat, 0x04u);
    EXPECT_EQ(pinpadReader->lastPinpadMaxExtra, 0x040C);

    pinpadCard.logoff();
    EXPECT_TRUE(pinpadReader->loggedOff);
}

TEST(BeidCardTest, SignRsaSendsDigestInfoAndReturnsRawSignature)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    reader->populateRsaSpecimenFiles();
    reader->signatureBytes.assign(256, 0x5A);

    BEIDCard card(reader);
    card.selectKey(CardKeys::NonRep, beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64));

    std::vector<unsigned char> sha256Digest(32, 0x42);
    std::array<unsigned char, 512> outSig{};
    size_t outLen = outSig.size();
    int sw = 0;

    ASSERT_EQ(card.sign(sha256Digest, DIGEST_ALGO_SHA256, outSig.data(), &outLen, &sw), 0);
    ASSERT_EQ(outLen, 256u);
    EXPECT_EQ(std::memcmp(outSig.data(), reader->signatureBytes.data(), 256), 0);

    // Verify PSO APDU: 00 2A 9E 9A <Lc=51> <19-byte SHA256 DigestInfo header> <32-byte digest>
    ASSERT_EQ(reader->lastGenerateSigApdu.size(), 4u + 1u + 19u + 32u);
    EXPECT_EQ(reader->lastGenerateSigApdu[4], 51u);
    EXPECT_EQ(std::memcmp(reader->lastGenerateSigApdu.data() + 5, DIGEST_ALGO_SHA256_HEAD, 19), 0);
    EXPECT_EQ(std::memcmp(reader->lastGenerateSigApdu.data() + 24, sha256Digest.data(), 32), 0);

    // Wrong digest length returns E_DIGEST_LEN
    std::vector<unsigned char> badDigest(16, 0x01);
    outLen = outSig.size();
    EXPECT_EQ(card.sign(badDigest, DIGEST_ALGO_SHA256, outSig.data(), &outLen, &sw), static_cast<long>(E_DIGEST_LEN));
}

TEST(BeidCardTest, SignEcEncodesRawRSIntoAsn1DerSequence)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    reader->populateEcSpecimenFiles();
    // 96-byte P-384 raw signature: r (48 bytes starting with 0x80 => needs 0x00 pad), s (48 bytes starting with 0x12)
    reader->signatureBytes.assign(96, 0x22);
    reader->signatureBytes[0] = 0x80;
    reader->signatureBytes[48] = 0x12;

    BEIDCard card(reader);
    card.selectKey(CardKeys::NonRep, beidtest::decodeUnpaddedDer(beidtest::kEcSignCertB64));

    std::vector<unsigned char> sha384Digest(48, 0x33);
    std::array<unsigned char, 512> outSig{};
    size_t outLen = outSig.size();
    int sw = 0;

    ASSERT_EQ(card.sign(sha384Digest, DIGEST_ALGO_SHA384, outSig.data(), &outLen, &sw), 0);

    // ECPSO sends raw digest without DigestInfo header: 00 2A 9E 9A 30 <48-byte digest>
    ASSERT_EQ(reader->lastGenerateSigApdu.size(), 4u + 1u + 48u);
    EXPECT_EQ(reader->lastGenerateSigApdu[4], 48u);

    // Output must be DER SEQUENCE { INTEGER r (49 bytes with 0x00 prefix), INTEGER s (48 bytes) }
    ASN1_ITEM rItem{};
    ASN1_ITEM sItem{};
    ASSERT_EQ(asn1_get_item(outSig.data(), outLen, "\1\1", &rItem), 0);
    ASSERT_EQ(asn1_get_item(outSig.data(), outLen, "\1\2", &sItem), 0);
    EXPECT_EQ(rItem.tag, ASN_INTEGER);
    EXPECT_EQ(sItem.tag, ASN_INTEGER);
    ASSERT_EQ(rItem.l_data, 49u);
    EXPECT_EQ(rItem.p_data[0], 0x00);
    EXPECT_EQ(rItem.p_data[1], 0x80);
    ASSERT_EQ(sItem.l_data, 48u);
    EXPECT_EQ(sItem.p_data[0], 0x12);
}

TEST(VirtualCardTest, LogonAndSignExpectedBehavior)
{
    auto vreader = std::make_shared<VirtualReader>();
    VirtualCard vcard(vreader);
    EXPECT_EQ(vcard.strType(), "BEID");
    EXPECT_EQ(vcard.type(), CARD_TYPE_BEID);

    char okPin[] = "1234";
    EXPECT_NO_THROW(vcard.logon(4, okPin));

    char pin2Left[] = "1235";
    EXPECT_THROW(vcard.logon(4, pin2Left), CardException);

    char pinBlocked[] = "1237";
    try {
        vcard.logon(4, pinBlocked);
        FAIL() << "Expected CardException";
    } catch (const CardException& ex) {
        EXPECT_EQ(ex.getSW(), 0x6983);
    }

    std::vector<unsigned char> sha256(32, 0x01);
    std::array<unsigned char, 512> out{};
    size_t l_out = out.size();
    int sw = 0;
    EXPECT_EQ(vcard.sign(sha256, DIGEST_ALGO_SHA256, out.data(), &l_out, &sw), 0);
    EXPECT_EQ(l_out, 256u);
    EXPECT_EQ(sw, 0x9000);

    std::vector<unsigned char> wrongLen(10, 0x01);
    EXPECT_EQ(vcard.sign(wrongLen, DIGEST_ALGO_SHA256, out.data(), &l_out, &sw), static_cast<long>(E_DIGEST_LEN));
}

// ISSUE-16: BEIDCard::readFile ignores error SW (e.g., 0x6982/0x6A82) and returns empty CardFile
BEID_BUG_TEST(BeidCardTest, ISSUE16_ReadFileThrowsOnErrorStatusWord)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    reader->customApduHandler = [](const CardAPDU& cmd) -> CardAPDUResponse {
        if (cmd.GetAPDU()[1] == 0xA4) {
            return beidtest::makeSwResponse(0x9000);
        }
        return beidtest::makeSwResponse(0x6982); // Security status not satisfied
    };
    BEIDCard card(reader);
    EXPECT_THROW(card.getFile(CardFiles::Id), CardException);
}

// ISSUE-17: BEIDCard::logon does not validate that PIN characters are ASCII digits '0'..'9'
BEID_BUG_TEST(BeidCardTest, ISSUE17_LogonRejectsNonDigitPinCharacters)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    BEIDCard card(reader);
    char alphaPin[] = "12ab";
    EXPECT_THROW(card.logon(4, alphaPin), BeidConnectException);
    EXPECT_TRUE(reader->lastVerifyPinApdu.empty());
}

// ISSUE-18: BEIDCard::sign hardcoded switch rejects 0x6140 (P-256 64-byte ECDSA signature)
BEID_BUG_TEST(BeidCardTest, ISSUE18_SignSupportsGeneric61xxLengthLikeP256)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    reader->populateEcSpecimenFiles();
    reader->signatureBytes.assign(64, 0x11); // P-256 -> SW 0x6140
    BEIDCard card(reader);
    card.selectKey(CardKeys::NonRep, beidtest::decodeUnpaddedDer(beidtest::kEcSignCertB64));

    std::vector<unsigned char> sha256Digest(32, 0x22);
    std::array<unsigned char, 512> outSig{};
    size_t outLen = outSig.size();
    int sw = 0;
    EXPECT_EQ(card.sign(sha256Digest, DIGEST_ALGO_SHA256, outSig.data(), &outLen, &sw), 0);
}

// ISSUE-20: VirtualCard::selectKey is a no-op and never verifies the requested certificate
BEID_BUG_TEST(VirtualCardTest, ISSUE20_VirtualCardSelectKeyRejectsMismatchedCert)
{
    auto vreader = std::make_shared<VirtualReader>();
    VirtualCard vcard(vreader);
    std::vector<unsigned char> wrongCert = {0x30, 0x03, 0x02, 0x01, 0x01};
    EXPECT_THROW(vcard.selectKey(CardKeys::NonRep, wrongCert), BeidConnectException);
}

} // namespace
