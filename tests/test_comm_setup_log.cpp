#include <gtest/gtest.h>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

#include "comm.hpp"
#include "debughelper.hpp"
#include "log.hpp"
#include "setup.hpp"
#include "test_macros.hpp"

namespace {

namespace fs = std::filesystem;

#ifndef _WIN32
class ScopedStdinPipe
{
public:
    explicit ScopedStdinPipe(const std::vector<unsigned char>& bytes)
    {
        savedFd_ = ::dup(STDIN_FILENO);
        int fds[2]{-1, -1};
        if (::pipe(fds) == 0) {
            if (!bytes.empty()) {
                [[maybe_unused]] ssize_t written = ::write(fds[1], bytes.data(), bytes.size());
            }
            ::close(fds[1]);
            ::dup2(fds[0], STDIN_FILENO);
            ::close(fds[0]);
            std::clearerr(stdin);
        }
    }

    ~ScopedStdinPipe()
    {
        if (savedFd_ >= 0) {
            ::dup2(savedFd_, STDIN_FILENO);
            ::close(savedFd_);
            std::clearerr(stdin);
        }
    }

private:
    int savedFd_ = -1;
};

class ScopedStdoutCapture
{
public:
    ScopedStdoutCapture()
    {
        std::fflush(stdout);
        std::cout.flush();
        savedFd_ = ::dup(STDOUT_FILENO);
        if (::pipe(fds_) == 0) {
            ::dup2(fds_[1], STDOUT_FILENO);
            ::close(fds_[1]);
            fds_[1] = -1;
        }
    }

    std::vector<unsigned char> finish()
    {
        std::fflush(stdout);
        std::cout.flush();
        if (savedFd_ >= 0) {
            ::dup2(savedFd_, STDOUT_FILENO);
            ::close(savedFd_);
            savedFd_ = -1;
        }
        std::vector<unsigned char> out;
        if (fds_[0] >= 0) {
            unsigned char buf[256];
            ssize_t n = 0;
            while ((n = ::read(fds_[0], buf, sizeof(buf))) > 0) {
                out.insert(out.end(), buf, buf + n);
            }
            ::close(fds_[0]);
            fds_[0] = -1;
        }
        return out;
    }

    ~ScopedStdoutCapture()
    {
        if (savedFd_ >= 0) {
            ::dup2(savedFd_, STDOUT_FILENO);
            ::close(savedFd_);
        }
        if (fds_[0] >= 0) {
            ::close(fds_[0]);
        }
        if (fds_[1] >= 0) {
            ::close(fds_[1]);
        }
    }

private:
    int savedFd_ = -1;
    int fds_[2]{-1, -1};
};

std::vector<unsigned char> frameMessage(const std::string& json)
{
    uint32_t len = static_cast<uint32_t>(json.size());
    std::vector<unsigned char> buf(4 + json.size());
    buf[0] = static_cast<unsigned char>(len & 0xFF);
    buf[1] = static_cast<unsigned char>((len >> 8) & 0xFF);
    buf[2] = static_cast<unsigned char>((len >> 16) & 0xFF);
    buf[3] = static_cast<unsigned char>((len >> 24) & 0xFF);
    std::copy(json.begin(), json.end(), buf.begin() + 4);
    return buf;
}

TEST(CommTest, ReadMessageParsesValidLengthPrefixedJson)
{
    const std::string payload = R"({"operation":"VERSION","correlationId":"abc"})";
    ScopedStdinPipe pipeIn(frameMessage(payload));
    std::stringstream ss;
    EXPECT_EQ(readMessage(ss), BECOM_Code::OK);
    EXPECT_EQ(ss.str(), payload);
}

TEST(CommTest, ReadMessageHandlesZeroAndOversizedLengths)
{
    {
        std::vector<unsigned char> zeroLen = {0x00, 0x00, 0x00, 0x00};
        ScopedStdinPipe pipeIn(zeroLen);
        std::stringstream ss;
        EXPECT_EQ(readMessage(ss), BECOM_Code::E_COMM_ENDREQUEST);
    }
    {
        // length = 10001 (> 10000 max)
        uint32_t tooBig = 10001;
        std::vector<unsigned char> hdr = {
            static_cast<unsigned char>(tooBig & 0xFF),
            static_cast<unsigned char>((tooBig >> 8) & 0xFF),
            static_cast<unsigned char>((tooBig >> 16) & 0xFF),
            static_cast<unsigned char>((tooBig >> 24) & 0xFF),
        };
        ScopedStdinPipe pipeIn(hdr);
        std::stringstream ss;
        EXPECT_EQ(readMessage(ss), BECOM_Code::E_COMM_PARAM);
    }
}

TEST(CommTest, ReadMessageMasksPinInLogFile)
{
    const fs::path tmpLog = fs::temp_directory_path() / "beidconnect_test_pin_mask.log";
    fs::remove(tmpLog);
    log_init(tmpLog.c_str(), 0, 0);

    const std::string payload = R"({"operation":"SIGN","pin":"9876","correlationId":"c1"})";
    {
        ScopedStdinPipe pipeIn(frameMessage(payload));
        std::stringstream ss;
        ASSERT_EQ(readMessage(ss), BECOM_Code::OK);
        EXPECT_EQ(ss.str(), payload);
    }

    log_init("", 0, 0);

    std::ifstream in(tmpLog);
    ASSERT_TRUE(in.is_open());
    std::stringstream contents;
    contents << in.rdbuf();
    fs::remove(tmpLog);

    const std::string logged = contents.str();
    EXPECT_EQ(logged.find("9876"), std::string::npos) << "Plaintext PIN leaked into log: " << logged;
    EXPECT_NE(logged.find(R"("pin":"****")"), std::string::npos);
}

TEST(CommTest, SendMessageWritesLittleEndianLengthPrefixAndPayload)
{
    const std::string payload = R"({"result":"OK","version":"2.12"})";
    ScopedStdoutCapture capture;
    sendMessage(payload);
    auto bytes = capture.finish();

    ASSERT_EQ(bytes.size(), 4u + payload.size());
    uint32_t writtenLen = static_cast<uint32_t>(bytes[0]) |
                          (static_cast<uint32_t>(bytes[1]) << 8) |
                          (static_cast<uint32_t>(bytes[2]) << 16) |
                          (static_cast<uint32_t>(bytes[3]) << 24);
    EXPECT_EQ(writtenLen, payload.size());
    EXPECT_EQ(std::string(bytes.begin() + 4, bytes.end()), payload);
}

// ISSUE-11: readMessage spins forever in do_sleep(20) on EOF instead of returning E_COMM_ENDREQUEST
BEID_BUG_TEST(CommTest, ISSUE11_ReadMessageExitsCleanlyOnEof)
{
    ScopedStdinPipe emptyPipe({});
    std::stringstream ss;
    EXPECT_EQ(readMessage(ss), BECOM_Code::E_COMM_ENDREQUEST);
}

TEST(SetupTest, RunSetupGeneratesValidChromeAndFirefoxManifests)
{
    const fs::path tmpRoot = fs::temp_directory_path() / "beidconnect_test_setup";
    const fs::path chromeDir = tmpRoot / "chrome";
    const fs::path firefoxDir = tmpRoot / "firefox";
    fs::remove_all(tmpRoot);
    fs::create_directories(chromeDir);
    fs::create_directories(firefoxDir);

    const std::string installDir = tmpRoot.string();
    const std::string chromeArg = chromeDir.string();
    const std::string firefoxArg = firefoxDir.string();
    const char* argv[] = {"beidconnect", "-setup", installDir.c_str(), chromeArg.c_str(), firefoxArg.c_str()};

    EXPECT_EQ(runSetup(5, argv), 0);

    boost::property_tree::ptree chromePt;
    boost::property_tree::read_json((chromeDir / "be.bosa.beidconnect.json").string(), chromePt);
    EXPECT_EQ(chromePt.get<std::string>("name"), "be.bosa.beidconnect");
    EXPECT_EQ(chromePt.get<std::string>("type"), "stdio");
    EXPECT_EQ(chromePt.get<std::string>("path"), installDir + "/beidconnect");
    EXPECT_GT(chromePt.get_child("allowed_origins").size(), 0u);

    boost::property_tree::ptree firefoxPt;
    boost::property_tree::read_json((firefoxDir / "be.bosa.beidconnect.json").string(), firefoxPt);
    EXPECT_EQ(firefoxPt.get<std::string>("name"), "be.bosa.beidconnect");
    EXPECT_EQ(firefoxPt.get<std::string>("type"), "stdio");
    EXPECT_EQ(firefoxPt.get<std::string>("path"), installDir + "/beidconnect");
    EXPECT_GT(firefoxPt.get_child("allowed_extensions").size(), 0u);

    fs::remove_all(tmpRoot);
}

// ISSUE-21: runSetup returns 0 when -setup has no installFolder argument
BEID_BUG_TEST(SetupTest, ISSUE21_RunSetupMissingInstallFolderReturnsError)
{
    const char* argv[] = {"beidconnect", "-setup"};
    EXPECT_NE(runSetup(2, argv), 0);
}
#endif

TEST(DebugStackTraceTest, TracksNestedFunctionScopes)
{
    EXPECT_EQ(DebugStackTrace::GetStack(), "");
    {
        DebugStackTrace outer("outerFn");
        EXPECT_EQ(DebugStackTrace::GetStack(), "outerFn");
        {
            DebugStackTrace inner("innerFn");
            EXPECT_EQ(DebugStackTrace::GetStack(), "outerFn|innerFn");
        }
        EXPECT_EQ(DebugStackTrace::GetStack(), "outerFn");
    }
    EXPECT_EQ(DebugStackTrace::GetStack(), "");
}

// ISSUE-12: DebugStackTrace::dump() passes stack string as format string to log_info()
BEID_BUG_TEST(DebugStackTraceTest, ISSUE12_DumpIsSafeWithFormatSpecifiersInName)
{
    const fs::path tmpLog = fs::temp_directory_path() / "beidconnect_test_fmt.log";
    fs::remove(tmpLog);
    log_init(tmpLog.c_str(), 0, 0);
    {
        DebugStackTrace tr("operator%s%n");
        tr.dump();
    }
    log_init("", 0, 0);
    std::ifstream in(tmpLog);
    std::stringstream ss;
    ss << in.rdbuf();
    fs::remove(tmpLog);
    EXPECT_NE(ss.str().find("operator%s%n"), std::string::npos);
}

} // namespace
