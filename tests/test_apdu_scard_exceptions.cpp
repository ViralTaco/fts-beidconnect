#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "CardReader.hpp"
#include "MockCardReader.hpp"
#include "SCardException.h"
#include "TestCerts.hpp"
#include "test_macros.hpp"

// Free helper functions defined with external linkage in common/SCard.cpp
extern int getProtocol(const unsigned char* in, const size_t size);
extern std::vector<uint8_t> hexToBytesUltra(const std::string& hex);
extern unsigned int load_int4(unsigned char* x);
extern unsigned long change_endian(unsigned long a);
extern unsigned short load_int2(unsigned char* x);

namespace {

TEST(CardApduTest, ConstructPatchGetAndAppend)
{
    const unsigned char raw[] = {0x00, 0xA4, 0x02, 0x0C};
    CardAPDU apdu(raw, sizeof(raw));
    EXPECT_EQ(apdu.GetAPDU().size(), 4u);
    EXPECT_EQ(apdu.getAt(1), 0xA4);

    apdu.append(0x02);
    const unsigned char fid[] = {0x3F, 0x00};
    apdu.append(fid, sizeof(fid));
    ASSERT_EQ(apdu.GetAPDU().size(), 7u);
    EXPECT_EQ(apdu.getAt(4), 0x02);
    EXPECT_EQ(apdu.getAt(5), 0x3F);
    EXPECT_EQ(apdu.getAt(6), 0x00);

    apdu.patchAt(6, 0x01);
    EXPECT_EQ(apdu.getAt(6), 0x01);

    CardAPDU initList({0x00, 0xA4, 0x02, 0x0C, 0x00}, 7);
    EXPECT_EQ(initList.GetAPDU().size(), 7u);
    EXPECT_EQ(initList.getAt(5), 0x00);
    EXPECT_EQ(initList.getAt(6), 0x00);
}

// ISSUE-04: CardAPDU(ptr, len, lenBuffer) resizes then overwrites with assign(data, data + len)
BEID_BUG_TEST(CardApduTest, ISSUE04_PointerCtorRespectsLenBuffer)
{
    const unsigned char prefix[] = {0x00, 0xA4, 0x02, 0x0C, 0x02};
    CardAPDU apdu(prefix, sizeof(prefix), 7);
    EXPECT_EQ(apdu.GetAPDU().size(), 7u);
}

TEST(CardApduResponseTest, ParsesDataAndStatusWord)
{
    unsigned char raw[] = {0xDE, 0xAD, 0xBE, 0xEF, 0x90, 0x00};
    CardAPDUResponse resp(raw, sizeof(raw));
    EXPECT_EQ(resp.getSW(), 0x9000);
    ASSERT_EQ(resp.getDataLen(), 4u);
    EXPECT_EQ(resp.getDataAtPos(0), 0xDE);
    EXPECT_EQ(resp.getDataAtPos(3), 0xEF);

    unsigned char swOnly[] = {0x63, 0xC2};
    CardAPDUResponse resp2(swOnly, sizeof(swOnly));
    EXPECT_EQ(resp2.getSW(), 0x63C2);
    EXPECT_EQ(resp2.getDataLen(), 0u);

    resp2.setSW(0x9000);
    EXPECT_EQ(resp2.getSW(), 0x9000);
}

// ISSUE-03: CardAPDUResponse::setCardResponse reads data[len - 2] out-of-bounds when len < 2
BEID_BUG_TEST(CardApduResponseTest, ISSUE03_HandlesShortResponsesWithoutOutOfBoundsRead)
{
    unsigned char oneByte[] = {0x90};
    CardAPDUResponse resp0(oneByte, 0);
    EXPECT_EQ(resp0.getDataLen(), 0u);
    EXPECT_EQ(resp0.getSW(), 0x0000);

    CardAPDUResponse resp1(oneByte, 1);
    EXPECT_EQ(resp1.getDataLen(), 0u);
    EXPECT_EQ(resp1.getSW(), 0x0000);
}

TEST(ScopedCardTransactionTest, BeginsAndEndsOnNormalExitAndException)
{
    auto reader = std::make_shared<beidtest::MockCardReader>();
    {
        ScopedCardTransaction tx(reader);
        EXPECT_TRUE(reader->inTransaction);
        EXPECT_EQ(reader->beginCount, 1);
        EXPECT_EQ(reader->endCount, 0);
    }
    EXPECT_FALSE(reader->inTransaction);
    EXPECT_EQ(reader->endCount, 1);

    try {
        ScopedCardTransaction tx(reader);
        EXPECT_EQ(reader->beginCount, 2);
        throw std::runtime_error("boom");
    } catch (const std::runtime_error&) {
    }
    EXPECT_FALSE(reader->inTransaction);
    EXPECT_EQ(reader->endCount, 2);

    reader->failBeginTransaction = true;
    EXPECT_THROW(ScopedCardTransaction tx(reader), SCardException);
    EXPECT_EQ(reader->endCount, 2); // must not call endTransaction when beginTransaction threw
}

TEST(SCardHelpersTest, GetProtocolParsesT0AndT1Atrs)
{
    EXPECT_EQ(getProtocol(nullptr, 0), SCARD_PROTOCOL_T0);

    auto atr17 = hexToBytesUltra(beidtest::kBeidApplet17Atr);
    EXPECT_EQ(getProtocol(atr17.data(), atr17.size()), SCARD_PROTOCOL_T0);

    // Applet 1.8 ATR has T0=0x7F (no TD1 byte), so ISO 7816-3 default protocol is T=0
    auto atr18 = hexToBytesUltra(beidtest::kBeidApplet18Atr);
    EXPECT_EQ(getProtocol(atr18.data(), atr18.size()), SCARD_PROTOCOL_T0);

    auto atrPkcs15 = hexToBytesUltra(beidtest::kPkcs15Atr);
    EXPECT_EQ(getProtocol(atrPkcs15.data(), atrPkcs15.size()), SCARD_PROTOCOL_T1);

    // Truncated ATR where T0 claims TD1 follows, but no more bytes exist
    const unsigned char truncated[] = {0x3B, 0x80};
    EXPECT_EQ(getProtocol(truncated, sizeof(truncated)), SCARD_PROTOCOL_T0);
}

// ISSUE-19: getProtocol reads in[1] out-of-bounds when size == 1
BEID_BUG_TEST(SCardHelpersTest, ISSUE19_GetProtocolSingleByteAtrDoesNotReadOob)
{
    const unsigned char oneByte[] = {0x3B};
    EXPECT_EQ(getProtocol(oneByte, 1), SCARD_PROTOCOL_T0);
}

TEST(SCardHelpersTest, HexToBytesUltraParsesAndValidates)
{
    EXPECT_TRUE(hexToBytesUltra("").empty());
    EXPECT_EQ(hexToBytesUltra("3B98aF00"), (std::vector<uint8_t>{0x3B, 0x98, 0xAF, 0x00}));
    EXPECT_THROW(hexToBytesUltra("3B9"), std::invalid_argument);
    EXPECT_THROW(hexToBytesUltra("3BZZ"), std::invalid_argument);
}

TEST(SCardHelpersTest, LoadIntAndEndianHelpers)
{
    unsigned char twoBytes[] = {0x12, 0x34};
    EXPECT_EQ(load_int2(twoBytes), 0x1234u);

    unsigned char fourBytesSafe[] = {0x12, 0x34, 0x56, 0x78};
    EXPECT_EQ(load_int4(fourBytesSafe), 0x12345678u);
    EXPECT_EQ(change_endian(0x12345678UL), 0x78563412UL);
}

// ISSUE-19: load_int4 performs signed int shift (x[0] << 24) UB when x[0] >= 0x80
BEID_BUG_TEST(SCardHelpersTest, ISSUE19_LoadInt4HighBitSet)
{
    unsigned char highBit[] = {0x80, 0x10, 0x00, 0x01};
    EXPECT_EQ(load_int4(highBit), 0x80100001u);
}

TEST(ExceptionsTest, SCardExceptionMapsErrorCodes)
{
    SCardException txFail(SCARD_E_SHARING_VIOLATION, SCardException_Code::TransactionFail);
    EXPECT_STREQ(txFail.result(), BeidConnect_Result::busy);
    EXPECT_STREQ(txFail.resultType(), "SCard");
    EXPECT_EQ(txFail.getCode(), SCardException_Code::TransactionFail);

    EXPECT_STREQ(SCardException(SCARD_E_NOT_READY).result(), BeidConnect_Result::busy);
    EXPECT_STREQ(SCardException(SCARD_E_NO_SMARTCARD).result(), BeidConnect_Result::no_card);
    EXPECT_STREQ(SCardException(SCARD_E_COMM_DATA_LOST).result(), BeidConnect_Result::no_card);
    EXPECT_STREQ(SCardException(SCARD_W_REMOVED_CARD).result(), BeidConnect_Result::no_card);
    EXPECT_STREQ(SCardException(ERROR_NO_MEDIA_IN_DRIVE).result(), BeidConnect_Result::no_card);
    EXPECT_STREQ(SCardException(ERROR_OPERATION_ABORTED).result(), BeidConnect_Result::no_card);
    EXPECT_STREQ(SCardException(SCARD_F_INTERNAL_ERROR).result(), BeidConnect_Result::general_error);
}

TEST(ExceptionsTest, CardExceptionMapsStatusWords)
{
    EXPECT_STREQ(CardException(0x63C3).result(), BeidConnect_Result::pin_3_attempts_left);
    EXPECT_STREQ(CardException(0x63C2).result(), BeidConnect_Result::pin_2_attempts_left);
    EXPECT_STREQ(CardException(0x63C1).result(), BeidConnect_Result::pin_1_attempt_left);
    EXPECT_STREQ(CardException(0x6983).result(), BeidConnect_Result::card_blocked);
    EXPECT_STREQ(CardException(0x6400).result(), BeidConnect_Result::pin_timeout);
    EXPECT_STREQ(CardException(0x6401).result(), BeidConnect_Result::cancel);
    EXPECT_STREQ(CardException(0x6402).result(), BeidConnect_Result::pin_incorrect);
    EXPECT_STREQ(CardException(0x6403).result(), BeidConnect_Result::pin_length);
    EXPECT_STREQ(CardException(0x6985).result(), BeidConnect_Result::general_error);
    EXPECT_STREQ(CardException(0x9999).result(), BeidConnect_Result::general_error);
    EXPECT_STREQ(CardException(0x6300, CardException_Code::PIN_Incorrect).result(), BeidConnect_Result::pin_incorrect);
    EXPECT_STREQ(CardException(0x63C2).resultType(), "Card");
    EXPECT_EQ(CardException(0x63C2).resultRaw(), 0x63C2u);
}

TEST(ExceptionsTest, BeidConnectExceptionMapsCodes)
{
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::SRC_NO_CONTEXT).result(), BeidConnect_Result::no_reader);
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::no_reader).result(), BeidConnect_Result::no_reader);
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::Not_PinPad).result(), BeidConnect_Result::no_card);
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::SRC_CERT_NOT_FOUND).result(), BeidConnect_Result::no_card);
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::E_PIN_TOO_SHORT).result(), BeidConnect_Result::pin_too_short);
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::E_PIN_TOO_LONG).result(), BeidConnect_Result::pin_too_long);
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::CERT_Key_Info).result(), BeidConnect_Result::general_error);
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::Unknown).result(), BeidConnect_Result::general_error);
    EXPECT_STREQ(BeidConnectException(BeidConnectException_Code::no_reader).resultType(), "BeidConnect");
}

} // namespace
