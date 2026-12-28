#include <iostream>
#include <sstream>
#include "comm.hpp"
#include "log.hpp"
#include "util.h"

#ifdef _WIN32
#include <io.h>
#endif

using namespace std;

static std::string maskPinForLog(const std::string& json)
{
    std::string out = json;
    const std::string key = "\"pin\"";
    size_t pos = out.find(key);
    if (pos == std::string::npos)
    {
        return out;
    }
    pos += key.size();
    while (pos < out.size() && (out[pos] == ' ' || out[pos] == '\t' || out[pos] == '\r' || out[pos] == '\n'))
    {
        pos++;
    }
    if (pos >= out.size() || out[pos] != ':')
    {
        return out;
    }
    pos++;
    while (pos < out.size() && (out[pos] == ' ' || out[pos] == '\t' || out[pos] == '\r' || out[pos] == '\n'))
    {
        pos++;
    }
    if (pos >= out.size() || out[pos] != '"')
    {
        return out;
    }
    pos++;
    while (pos < out.size())
    {
        if (out[pos] == '\\' && (pos + 1) < out.size())
        {
            out[pos] = '*';
            out[pos + 1] = '*';
            pos += 2;
            continue;
        }
        if (out[pos] == '"')
        {
            break;
        }
        out[pos] = '*';
        pos++;
    }
    return out;
}

BECOM_Code readMessage(std::stringstream &stream)
{
    uint32_t length = 0;

    for (int i = 0; i < 4; i++)
    {
        int read_char = getchar();
        if (read_char == EOF)
        {
            if (std::feof(stdin))
            {
                log_info("%s: stdin EOF while reading header", __func__);
                return BECOM_Code::E_COMM_ENDREQUEST;
            }
            if (std::ferror(stdin))
            {
                log_error("%s: stdin error while reading header", __func__);
                return BECOM_Code::E_COMM_PARAM;
            }
            return BECOM_Code::E_COMM_ENDREQUEST;
        }
        length |= (static_cast<uint32_t>(static_cast<unsigned char>(read_char)) << (i * 8));
    }

    if (length == 0)
    {
        log_info("%s: Request Len (%u)", __func__, length);
        return BECOM_Code::E_COMM_ENDREQUEST;
    }

    // sanity check (and rejects values that would have been negative signed int)
    if (length > 10000)
    {
        log_error("%s: message length exceeds max size (%u > 10000)", __func__, length);
        return BECOM_Code::E_COMM_PARAM;
    }

    for (uint32_t i = 0; i < length; i++)
    {
        int read_char = getchar();
        if (read_char == EOF)
        {
            log_error("%s: unexpected stdin EOF at byte %u of %u", __func__, i, length);
            return BECOM_Code::E_COMM_PARAM;
        }
        if (read_char != '\0')
        {
            stream << static_cast<char>(static_cast<unsigned char>(read_char));
        }
    }

    // Remove PIN from dump
    std::string dumpstr = maskPinForLog(stream.str());
    log_info("%s: Request (%u): '%s'", __func__, length, dumpstr.c_str());

    return BECOM_Code::OK;
}

void sendMessage(const std::string& response)
{
    uint32_t len = static_cast<uint32_t>(response.length());
    unsigned char hdr[4] = {
        static_cast<unsigned char>(len & 0xFF),
        static_cast<unsigned char>((len >> 8) & 0xFF),
        static_cast<unsigned char>((len >> 16) & 0xFF),
        static_cast<unsigned char>((len >> 24) & 0xFF)
    };

    log_info("%s: Response (%u): '%s'", __func__, len, response.c_str());

    fwrite(hdr, 1, sizeof(hdr), stdout);
    if (!response.empty())
    {
        fwrite(response.data(), 1, response.size(), stdout);
    }
    fflush(stdout);
}
