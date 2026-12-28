#include <gtest/gtest.h>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "FakeSCard.hpp"
#include "MockCardReader.hpp"
#include "RequestHandler.hpp"
#include "TestCerts.hpp"
#include "asn1.hpp"
#include "comm.hpp"
#include "general.h"
#include "test_macros.hpp"
#include "util.h"

namespace {

using boost::property_tree::ptree;

class RequestHandlerTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        beidtest::FakeSCardRegistry::instance().reset();
    }

    void TearDown() override
    {
        beidtest::FakeSCardRegistry::instance().reset();
    }

    ptree runRequest(const std::string& jsonReq, bool addTrace = false)
    {
        auto ss = std::make_shared<std::stringstream>(jsonReq);
        auto handler = RequestHandler::createRequestHandler(ss);
        if (!handler) {
            ADD_FAILURE() << "RequestHandler::createRequestHandler returned nullptr for: " << jsonReq;
            return {};
        }
        if (addTrace) {
            handler->AddTraceInfoInJsonResult();
        }
        std::string rawResp = handler->process();
        ptree pt;
        std::stringstream respStream(rawResp);
        boost::property_tree::read_json(respStream, pt);
        return pt;
    }
};

TEST_F(RequestHandlerTest, VersionReturnsVersionAndEchoesCorrelationId)
{
    auto resp = runRequest(R"({"operation":"VERSION","correlationId":"corr-123"})");
    EXPECT_EQ(resp.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    EXPECT_EQ(resp.get<std::string>(BeidConnect_JSON_field::version), BEIDCONNECT_VERSION);
    EXPECT_FALSE(resp.get<std::string>(BeidConnect_JSON_field::builddate).empty());
    EXPECT_EQ(resp.get<std::string>(BeidConnect_JSON_field::correlationId), "corr-123");
    EXPECT_EQ(resp.get<std::string>(BeidConnect_JSON_field::operation), BeidConnect_operation::VERSION);
}

TEST_F(RequestHandlerTest, IdReturnsNoReaderWhenEmptyOrNoContext)
{
    auto resp = runRequest(R"({"operation":"ID","idflags":"1","correlationId":"id-1"})");
    EXPECT_EQ(resp.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::no_reader);

    beidtest::FakeSCardRegistry::instance().setListException([] {
        throw BeidConnectException(BeidConnectException_Code::SRC_NO_CONTEXT);
    });
    auto respNoCtx = runRequest(R"({"operation":"ID","idflags":"1","correlationId":"id-2"})");
    EXPECT_EQ(respNoCtx.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::no_reader);
    EXPECT_EQ(respNoCtx.get<std::string>(BeidConnect_JSON_field::resultType), "BeidConnect");
}

TEST_F(RequestHandlerTest, IdReportsNoCardAndUnsupportedCard)
{
    auto emptyReader = std::make_shared<beidtest::MockCardReader>("EmptyReader", "");
    beidtest::FakeSCardRegistry::instance().setReaders({emptyReader});
    auto respEmpty = runRequest(R"({"operation":"ID","idflags":"1","correlationId":"id-3"})");
    EXPECT_EQ(respEmpty.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::no_card);

    auto pkcs15Reader = std::make_shared<beidtest::MockCardReader>("Pkcs15Reader", beidtest::kPkcs15Atr);
    beidtest::FakeSCardRegistry::instance().setReaders({pkcs15Reader});
    auto respUnsup = runRequest(R"({"operation":"ID","idflags":"1","correlationId":"id-4"})");
    EXPECT_EQ(respUnsup.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::no_card);
    EXPECT_EQ(respUnsup.get<std::string>(BeidConnect_JSON_field::report), "card_type_unsupported");
}

TEST_F(RequestHandlerTest, IdReadsRequestedFlagsAndSkipsEmptyReaders)
{
    auto emptyReader = std::make_shared<beidtest::MockCardReader>("Empty", "");
    auto beidReader = std::make_shared<beidtest::MockCardReader>("BeidPinPad", beidtest::kBeidApplet17Atr, true);
    beidReader->populateRsaSpecimenFiles();
    beidtest::FakeSCardRegistry::instance().setReaders({emptyReader, beidReader});

    // idflags = 1 => only "id"
    auto respIdOnly = runRequest(R"({"operation":"ID","idflags":"1","correlationId":"id-5"})");
    ASSERT_EQ(respIdOnly.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    const auto& readersNode = respIdOnly.get_child(BeidConnect_JSON_field::Readers);
    ASSERT_EQ(readersNode.size(), 1u);
    const auto& r0 = readersNode.begin()->second;
    EXPECT_EQ(r0.get<std::string>(BeidConnect_JSON_field::ReaderName), "BeidPinPad");
    EXPECT_EQ(r0.get<std::string>(BeidConnect_JSON_field::ReaderType), BeidConnect_ReaderType::pinpad);
    EXPECT_EQ(r0.get<std::string>(BeidConnect_JSON_field::cardType), "BEID");
    EXPECT_EQ(r0.get<std::string>("id"), beidtest::kIdFileB64);
    EXPECT_FALSE(r0.get_optional<std::string>("addr").is_initialized());

    // idflags = 511 => all fields
    auto respAll = runRequest(R"({"operation":"ID","idflags":"511","correlationId":"id-6"})");
    ASSERT_EQ(respAll.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    const auto& rAll = respAll.get_child(BeidConnect_JSON_field::Readers).begin()->second;
    EXPECT_TRUE(rAll.get_optional<std::string>("id").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("addr").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("photo").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("idsig").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("addrsig").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("rrncert").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("authcert").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("signcert").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("cacert").is_initialized());
    EXPECT_TRUE(rAll.get_optional<std::string>("rootcert").is_initialized());
}

TEST_F(RequestHandlerTest, UserCertsFiltersByKeyUsage)
{
    auto beidReader = std::make_shared<beidtest::MockCardReader>("StandardReader", beidtest::kBeidApplet17Atr, false);
    beidReader->populateRsaSpecimenFiles();
    beidtest::FakeSCardRegistry::instance().setReaders({beidReader});

    const std::string expectedSignB64 = rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64));
    const std::string expectedAuthB64 = rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kRsaAuthCertPaddedB64));

    // No keyusage => both Signcert and Authcert
    auto respAll = runRequest(R"({"operation":"USERCERTS","correlationId":"uc-1"})");
    ASSERT_EQ(respAll.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    const auto& certsAll = respAll.get_child("Readers").begin()->second.get_child("certificates");
    ASSERT_EQ(certsAll.size(), 2u);

    // NONREPUDIATION => Signcert only
    auto respNonRep = runRequest(R"({"operation":"USERCERTS","keyusage":"NONREPUDIATION","correlationId":"uc-2"})");
    ASSERT_EQ(respNonRep.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    const auto& certsNonRep = respNonRep.get_child("Readers").begin()->second.get_child("certificates");
    ASSERT_EQ(certsNonRep.size(), 1u);
    EXPECT_EQ(certsNonRep.begin()->second.get_value<std::string>(), expectedSignB64);

    // DIGITALSIGNATURE => Authcert only
    auto respAuth = runRequest(R"({"operation":"USERCERTS","keyusage":"DIGITALSIGNATURE","correlationId":"uc-3"})");
    ASSERT_EQ(respAuth.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    const auto& certsAuth = respAuth.get_child("Readers").begin()->second.get_child("certificates");
    ASSERT_EQ(certsAuth.size(), 1u);
    EXPECT_EQ(certsAuth.begin()->second.get_value<std::string>(), expectedAuthB64);
}

TEST_F(RequestHandlerTest, CertChainFindsMatchingCardAndReportsBusy)
{
    auto busyReader = std::make_shared<beidtest::MockCardReader>("BusyReader", beidtest::kBeidApplet17Atr, false);
    busyReader->failBeginTransaction = true;

    auto beidReader = std::make_shared<beidtest::MockCardReader>("GoodReader", beidtest::kBeidApplet17Atr, false);
    beidReader->populateRsaSpecimenFiles();

    const std::string signCertB64 = rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64));
    const std::string authCertB64 = rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kRsaAuthCertPaddedB64));

    beidtest::FakeSCardRegistry::instance().setReaders({busyReader, beidReader});

    // Matches Signcert on second reader even though first reader is busy
    auto resp = runRequest(R"({"operation":"CERTCHAIN","cert":")" + signCertB64 + R"(","correlationId":"cc-1"})", true);
    ASSERT_EQ(resp.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    EXPECT_EQ(resp.get<std::string>(BeidConnect_JSON_field::ReaderName), "GoodReader");
    EXPECT_EQ(resp.get<std::string>("certificateChain.rootCA"),
              rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kRsaRootCertB64)));
    ASSERT_EQ(resp.get_child("certificateChain.subCA").size(), 1u);

    // Matches Authcert as well
    auto respAuth = runRequest(R"({"operation":"CERTCHAIN","cert":")" + authCertB64 + R"(","correlationId":"cc-2"})");
    EXPECT_EQ(respAuth.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);

    // Unknown cert with a busy reader present => "busy"
    auto respBusy = runRequest(R"({"operation":"CERTCHAIN","cert":"AAAA","correlationId":"cc-3"})");
    EXPECT_EQ(respBusy.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::busy);

    // Unknown cert with no busy reader => "no_card"
    beidtest::FakeSCardRegistry::instance().setReaders({beidReader});
    auto respNoCard = runRequest(R"({"operation":"CERTCHAIN","cert":"AAAA","correlationId":"cc-4"})");
    EXPECT_EQ(respNoCard.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::no_card);
}

TEST_F(RequestHandlerTest, SignAndAuthSucceedForRsaAndEcPinPad)
{
    // RSA SIGN with software PIN
    auto rsaReader = std::make_shared<beidtest::MockCardReader>("RsaReader", beidtest::kBeidApplet17Atr, false);
    rsaReader->populateRsaSpecimenFiles();
    rsaReader->signatureBytes.assign(256, 0xAB);
    beidtest::FakeSCardRegistry::instance().setReaders({rsaReader});

    const std::string rsaSignB64 = rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64));
    const std::string sha256B64 = rawToBase64(std::vector<unsigned char>(32, 0x11));

    auto signResp = runRequest(
        R"({"operation":"SIGN","cert":")" + rsaSignB64 +
        R"(","algo":"SHA256","digest":")" + sha256B64 +
        R"(","pin":"1234","correlationId":"s-1"})",
        true);
    ASSERT_EQ(signResp.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    EXPECT_EQ(signResp.get<std::string>(BeidConnect_JSON_field::ReaderName), "RsaReader");
    EXPECT_EQ(base64ToRaw(signResp.get<std::string>(BeidConnect_JSON_field::signature)), rsaReader->signatureBytes);
    EXPECT_TRUE(rsaReader->loggedOff);

    // EC AUTH with PINPad ("pin": "null")
    auto ecReader = std::make_shared<beidtest::MockCardReader>("EcPinPad", beidtest::kBeidApplet18Atr, true);
    ecReader->populateEcSpecimenFiles();
    ecReader->signatureBytes.assign(96, 0x44);
    beidtest::FakeSCardRegistry::instance().setReaders({ecReader});

    const std::string ecAuthB64 = rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kEcAuthCertB64));
    const std::string sha384B64 = rawToBase64(std::vector<unsigned char>(48, 0x22));

    auto authResp = runRequest(
        R"({"operation":"AUTH","cert":")" + ecAuthB64 +
        R"(","algo":"SHA-384","digest":")" + sha384B64 +
        R"(","pin":"null","correlationId":"a-1"})");
    ASSERT_EQ(authResp.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
    EXPECT_TRUE(ecReader->verifyPinpadCalled);
    EXPECT_TRUE(ecReader->loggedOff);

    auto derSig = base64ToRaw(authResp.get<std::string>(BeidConnect_JSON_field::signature));
    ASN1_ITEM rItem{};
    ASN1_ITEM sItem{};
    ASSERT_EQ(asn1_get_item(derSig.data(), derSig.size(), "\1\1", &rItem), 0);
    ASSERT_EQ(asn1_get_item(derSig.data(), derSig.size(), "\1\2", &sItem), 0);
    EXPECT_EQ(rItem.l_data, 48u);
    EXPECT_EQ(sItem.l_data, 48u);
}

TEST_F(RequestHandlerTest, SignMapsPinAndCardErrorsEndToEnd)
{
    auto rsaReader = std::make_shared<beidtest::MockCardReader>("RsaReader", beidtest::kBeidApplet17Atr, false);
    rsaReader->populateRsaSpecimenFiles();
    beidtest::FakeSCardRegistry::instance().setReaders({rsaReader});

    const std::string rsaSignB64 = rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64));
    const std::string sha256B64 = rawToBase64(std::vector<unsigned char>(32, 0x11));

    auto makeSignReq = [&](const std::string& pin) {
        return R"({"operation":"SIGN","cert":")" + rsaSignB64 +
               R"(","algo":"SHA256","digest":")" + sha256B64 +
               R"(","pin":")" + pin + R"(","correlationId":"err"})";
    };

    EXPECT_EQ(runRequest(makeSignReq("12")).get<std::string>("result"), BeidConnect_Result::pin_too_short);
    EXPECT_EQ(runRequest(makeSignReq("1234567890123")).get<std::string>("result"), BeidConnect_Result::pin_too_long);

    rsaReader->pinVerifySw = 0x63C2;
    EXPECT_EQ(runRequest(makeSignReq("1234")).get<std::string>("result"), BeidConnect_Result::pin_2_attempts_left);

    rsaReader->pinVerifySw = 0x6983;
    EXPECT_EQ(runRequest(makeSignReq("1234")).get<std::string>("result"), BeidConnect_Result::card_blocked);
}

// ISSUE-10: Missing correlationId throws uncaught ptree_bad_path in RequestHandler::post_process
BEID_BUG_TEST_F(RequestHandlerTest, ISSUE10_MissingCorrelationIdDoesNotThrow)
{
    auto resp = runRequest(R"({"operation":"VERSION"})");
    EXPECT_EQ(resp.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::OK);
}

// ISSUE-10: Malformed JSON throws uncaught ptree_bad_path in createRequestHandler
BEID_BUG_TEST_F(RequestHandlerTest, ISSUE10_MalformedJsonDoesNotThrowUncaught)
{
    auto ss = std::make_shared<std::stringstream>("{not valid json");
    EXPECT_NO_THROW({
        auto handler = RequestHandler::createRequestHandler(ss);
        (void)handler;
    });
}

// ISSUE-18: Invalid digest length in SIGN is misreported as "no_card" instead of an error
BEID_BUG_TEST_F(RequestHandlerTest, ISSUE18_InvalidDigestLengthDoesNotReportNoCard)
{
    auto rsaReader = std::make_shared<beidtest::MockCardReader>("RsaReader", beidtest::kBeidApplet17Atr, false);
    rsaReader->populateRsaSpecimenFiles();
    beidtest::FakeSCardRegistry::instance().setReaders({rsaReader});

    const std::string rsaSignB64 = rawToBase64(beidtest::decodeUnpaddedDer(beidtest::kRsaSignCertPaddedB64));
    const std::string badDigestB64 = rawToBase64(std::vector<unsigned char>(10, 0x11));

    auto resp = runRequest(
        R"({"operation":"SIGN","cert":")" + rsaSignB64 +
        R"(","algo":"SHA256","digest":")" + badDigestB64 +
        R"(","pin":"1234","correlationId":"bad-len"})");
    EXPECT_NE(resp.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::no_card);
    EXPECT_EQ(resp.get<std::string>(BeidConnect_JSON_field::result), BeidConnect_Result::general_error);
}

} // namespace
