#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "CardReader.hpp"
#include "SCardException.h"
#include "TestCerts.hpp"

namespace beidtest {

inline CardAPDUResponse makeApduResponse(const std::vector<unsigned char>& data, uint16_t sw)
{
    std::vector<unsigned char> raw = data;
    raw.push_back(static_cast<unsigned char>((sw >> 8) & 0xFF));
    raw.push_back(static_cast<unsigned char>(sw & 0xFF));
    return CardAPDUResponse(raw.data(), raw.size());
}

inline CardAPDUResponse makeSwResponse(uint16_t sw)
{
    return makeApduResponse({}, sw);
}

class MockCardReader : public CardReader
{
public:
    bool pinpad = false;
    long connectResult = 0;
    bool failBeginTransaction = false;
    LONG beginTransactionError = SCARD_E_SHARING_VIOLATION;

    int beginCount = 0;
    int endCount = 0;
    bool inTransaction = false;
    int connectCount = 0;
    int disconnectCount = 0;

    // Belgian eID card simulation state
    unsigned char appletVersionByte = 0x17;
    std::map<std::vector<unsigned char>, std::vector<unsigned char>> files;
    std::vector<unsigned char> currentPath;

    uint16_t selectFileSw = 0x9000;
    uint16_t mseSetSw = 0x9000;
    uint16_t pinVerifySw = 0x9000;
    uint16_t pinpadVerifySw = 0x9000;
    uint16_t generateSigSw = 0; // 0 => auto 0x6100 | (signatureBytes.size() & 0xFF)
    uint16_t getResponseSw = 0x9000;
    std::vector<unsigned char> signatureBytes;

    // Recorded interactions
    std::vector<std::vector<unsigned char>> allApdus;
    std::vector<unsigned char> lastMseSetApdu;
    std::vector<unsigned char> lastVerifyPinApdu;
    std::vector<unsigned char> lastGenerateSigApdu;
    std::vector<unsigned char> lastGetResponseApdu;
    bool verifyPinpadCalled = false;
    unsigned char lastPinpadFormat = 0;
    unsigned char lastPinpadBlock = 0;
    size_t lastPinpadLenFormat = 0;
    uint16_t lastPinpadMaxExtra = 0;
    bool loggedOff = false;

    // Optional custom APDU handler override
    std::function<CardAPDUResponse(const CardAPDU&)> customApduHandler;

    MockCardReader(std::string readerName = "Mock Reader 0",
                   std::string cardAtr = kBeidApplet17Atr,
                   bool isPinPadReader = false)
    {
        name = std::move(readerName);
        atr = std::move(cardAtr);
        pinpad = isPinPadReader;
    }

    void populateRsaSpecimenFiles()
    {
        appletVersionByte = 0x17;
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x31}] = base64ToRaw(kIdFileB64);
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x32}] = base64ToRaw(kIdSigB64);
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x33}] = base64ToRaw(kAddrFileB64);
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x34}] = base64ToRaw(kAddrSigB64);
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x35}] = base64ToRaw(kPhotoB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x3C}] = base64ToRaw(kRsaRrnCertB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x38}] = base64ToRaw(kRsaAuthCertPaddedB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x39}] = base64ToRaw(kRsaSignCertPaddedB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x3A}] = base64ToRaw(kRsaCaCertPaddedB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x3B}] = base64ToRaw(kRsaRootCertB64);
    }

    void populateEcSpecimenFiles()
    {
        appletVersionByte = 0x18;
        atr = kBeidApplet18Atr;
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x31}] = base64ToRaw(kIdFileB64);
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x32}] = base64ToRaw(kIdSigB64);
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x33}] = base64ToRaw(kAddrFileB64);
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x34}] = base64ToRaw(kAddrSigB64);
        files[{0x3F, 0x00, 0xDF, 0x01, 0x40, 0x35}] = base64ToRaw(kPhotoB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x3C}] = base64ToRaw(kRsaRrnCertB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x38}] = base64ToRaw(kEcAuthCertB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x39}] = base64ToRaw(kEcSignCertB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x3A}] = base64ToRaw(kEcCaCertB64);
        files[{0x3F, 0x00, 0xDF, 0x00, 0x50, 0x3B}] = base64ToRaw(kEcRootCertB64);
    }

    long connect() override
    {
        ++connectCount;
        return connectResult;
    }

    void disconnect() override
    {
        ++disconnectCount;
    }

    bool isPinPad() override
    {
        return pinpad;
    }

    CardAPDUResponse apdu(const CardAPDU& cmd) override
    {
        const auto& bytes = cmd.GetAPDU();
        allApdus.push_back(bytes);

        if (customApduHandler) {
            return customApduHandler(cmd);
        }

        if (bytes.size() < 4) {
            return makeSwResponse(0x6700);
        }

        const unsigned char cla = bytes[0];
        const unsigned char ins = bytes[1];

        // SELECT FILE (00 A4 02 0C 02 XX YY)
        if (cla == 0x00 && ins == 0xA4 && bytes.size() >= 7) {
            if (selectFileSw != 0x9000) {
                return makeSwResponse(selectFileSw);
            }
            if (bytes[5] == 0x3F && bytes[6] == 0x00) {
                currentPath = {0x3F, 0x00};
            } else {
                currentPath.push_back(bytes[5]);
                currentPath.push_back(bytes[6]);
            }
            return makeSwResponse(0x9000);
        }

        // READ BINARY (00 B0 P1 P2 Le)
        if (cla == 0x00 && ins == 0xB0 && bytes.size() >= 5) {
            auto it = files.find(currentPath);
            if (it == files.end()) {
                return makeSwResponse(0x6A82);
            }
            const auto& content = it->second;
            size_t offset = (static_cast<size_t>(bytes[2]) << 8) | bytes[3];
            size_t reqLen = (bytes[4] == 0) ? 256 : bytes[4];
            if (offset >= content.size()) {
                return makeSwResponse(0x6B00);
            }
            size_t avail = std::min(reqLen, content.size() - offset);
            std::vector<unsigned char> chunk(content.begin() + static_cast<std::ptrdiff_t>(offset),
                                             content.begin() + static_cast<std::ptrdiff_t>(offset + avail));
            return makeApduResponse(chunk, 0x9000);
        }

        // GET CARD DATA (80 E4 00 00 1C)
        if (cla == 0x80 && ins == 0xE4) {
            std::vector<unsigned char> cardData(28, 0x00);
            cardData[21] = appletVersionByte;
            return makeApduResponse(cardData, 0x9000);
        }

        // MSE: SET (00 22 41 B6 ...)
        if (cla == 0x00 && ins == 0x22) {
            lastMseSetApdu = bytes;
            return makeSwResponse(mseSetSw);
        }

        // VERIFY PIN (00 20 00 01 ...)
        if (cla == 0x00 && ins == 0x20) {
            lastVerifyPinApdu = bytes;
            return makeSwResponse(pinVerifySw);
        }

        // LOGOFF (80 E6 00 00)
        if (cla == 0x80 && ins == 0xE6) {
            loggedOff = true;
            return makeSwResponse(0x9000);
        }

        // PSO: COMPUTE DIGITAL SIGNATURE (00 2A 9E 9A ...)
        if (cla == 0x00 && ins == 0x2A && bytes[2] == 0x9E && bytes[3] == 0x9A) {
            lastGenerateSigApdu = bytes;
            if (generateSigSw != 0) {
                return makeSwResponse(generateSigSw);
            }
            uint16_t sw = static_cast<uint16_t>(0x6100 | (signatureBytes.size() & 0xFF));
            return makeSwResponse(sw);
        }

        // GET RESPONSE (00 C0 00 00 Le)
        if (cla == 0x00 && ins == 0xC0) {
            lastGetResponseApdu = bytes;
            return makeApduResponse(signatureBytes, getResponseSw);
        }

        return makeSwResponse(0x6D00);
    }

    void verify_pinpad(unsigned char format,
                       unsigned char PINBlock,
                       size_t PINLength,
                       uint16_t PINMaxExtraDigit,
                       const unsigned char pinAPDU[],
                       size_t l_pinAPDU,
                       uint16_t* sw) override
    {
        (void)pinAPDU;
        (void)l_pinAPDU;
        verifyPinpadCalled = true;
        lastPinpadFormat = format;
        lastPinpadBlock = PINBlock;
        lastPinpadLenFormat = PINLength;
        lastPinpadMaxExtra = PINMaxExtraDigit;
        if (sw) {
            *sw = pinpadVerifySw;
        }
        if (pinpadVerifySw != 0x9000) {
            throw CardException(pinpadVerifySw);
        }
    }

private:
    void beginTransaction() override
    {
        if (failBeginTransaction) {
            throw SCardException(beginTransactionError, SCardException_Code::TransactionFail);
        }
        ++beginCount;
        inTransaction = true;
    }

    void endTransaction() override
    {
        ++endCount;
        inTransaction = false;
    }
};

} // namespace beidtest
