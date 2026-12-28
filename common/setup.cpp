#include <iostream>
#include <sstream>
#include <fstream>
#include <string.h>
#include "general.h"
#include "log.hpp"
#include "util.h"

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#endif

#ifndef _WIN32
#define TCHAR     unsigned char
#endif

using namespace std;

static std::string escapeJsonString(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    for (unsigned char c : input)
    {
        switch (c)
        {
        case '\\': out += "\\\\"; break;
        case '"':  out += "\\\""; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:   out.push_back(static_cast<char>(c)); break;
        }
    }
    return out;
}

#ifdef _WIN32
static std::string wideToUtf8(const std::wstring& input)
{
    if (input.empty()) return "";
    int needed = WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return "";
    std::string result(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), &result[0], needed, nullptr, nullptr);
    return result;
}

bool writeFile(wstring file, wstring exePath, bool isChrome) {
    ofstream myfile(file.c_str(), std::ios::out | std::ios::binary | std::ios::trunc);
    if (!myfile.is_open()) return false;
    if (isChrome)
    {
        // Preserve UTF-8 BOM for Chrome on Windows
        const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
        myfile.write(reinterpret_cast<const char*>(bom), sizeof(bom));
    }
    std::string escapedPath = escapeJsonString(wideToUtf8(exePath));
#else
bool writeFile(string file, string exePath, bool isChrome) {
    ofstream myfile(file.c_str(), std::ios::out | std::ios::binary | std::ios::trunc);
    if (!myfile.is_open()) return false;
    std::string escapedPath = escapeJsonString(exePath);
#endif
    myfile << "{\n";
    myfile << "  \"name\": \"be.bosa.beidconnect\",\n";
    myfile << "  \"description\": \"Access your eID in webapps\",\n";
    myfile << "  \"path\": \"" << escapedPath << "\",\n";
    myfile << "  \"type\": \"stdio\",\n";
    if (isChrome) {
        myfile << "  \"allowed_origins\": [\n";
        myfile << "     \"chrome-extension://pencgnkbgaekikmiahiaakjdgaibiipp/\",\n";   // Chrome CRX ID
        myfile << "     \"chrome-extension://ifdkechldgmcamjeenkbcddnjaikdlke/\",\n";
        myfile << "     \"chrome-extension://cjhdnjahbjhicmbmejmcifaaiigbgjjd/\"\n";    // Edge CRX ID
        myfile << "  ]\n";
    }
    else {
        myfile << "  \"allowed_extensions\": [\n";
        myfile << "     \"beidconnect@bosa.be\"\n";
        myfile << "  ]\n";
    }

    myfile << "}\n";
    myfile.close();
    return myfile.good();
}

int runSetup(int argc, const char* argv[])
{
    log_info("BeidConnect Setup Version %s Build %s", BEIDCONNECT_VERSION, __DATE__);
    //generate a json file that is needed for the Chrome Extension to find the Native host application on Windows
#ifdef _WIN32
    wstring chromeFilePath = L"";
    wstring firefoxFilePath = L"";
    wstring exePath;

    wstring cmdLine = GetCommandLineW();
    size_t pos = cmdLine.find(L"-setup");
    if (pos == wstring::npos || pos + 7 >= cmdLine.size())
    {
        log_error("BeidConnect Setup missing install folder argument");
        return -1;
    }
    pos += 7;
    // MSI setup add a '"' (double quote) to the -setup content, need to remove it
    if (cmdLine[pos] == L'"')
    {
        pos++;
    }
    wstring installFolder = cmdLine.substr(pos);
    if (installFolder.empty())
    {
        log_error("BeidConnect Setup empty install folder argument");
        return -1;
    }
    if (installFolder.back() != L'\\')
    {
        installFolder += L"\\";
    }
    exePath = installFolder + L"beidconnect.exe";

    if (chromeFilePath == L"") {
        chromeFilePath = wstring(installFolder) + L"chrome.json";
    }
    if (firefoxFilePath == L"") {
        firefoxFilePath = wstring(installFolder) + L"firefox.json";
    }
    log_info("BeidConnect Setup exePath  \"%S\"", exePath.c_str());
    log_info("BeidConnect Setup creating \"%S\"", chromeFilePath.c_str());
    log_info("BeidConnect Setup creating \"%S\"", firefoxFilePath.c_str());
#else
    const char* installFolder = NULL;
    string chromeFilePath = "";
    string firefoxFilePath = "";
    string exePath;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-setup") == 0) {
            if (i + 1 >= argc) {
                log_error("BeidConnect Setup missing install folder argument");
                return -1;
            }
            //beidconnect -setup installFolder [chromeFilePath] [firefoxFilePath]
            installFolder = argv[++i];
        }
        else if (chromeFilePath == "") {
            chromeFilePath = string(argv[i]) + "/be.bosa.beidconnect.json";
        }
        else if (firefoxFilePath == "") {
            firefoxFilePath = string(argv[i]) + "/be.bosa.beidconnect.json";
        }
    }

    if (installFolder == NULL || installFolder[0] == '\0') {
        log_error("BeidConnect Setup missing install folder argument");
        return -1;
    }

    //log_info("install folder: <%s>", installFolder);

    exePath = string(installFolder) + "/beidconnect";
    if (chromeFilePath == "") {
        chromeFilePath = string(installFolder) + "/chrome.json";
    }
    if (firefoxFilePath == "") {
        firefoxFilePath = string(installFolder) + "/firefox.json";
    }
    log_info("BeidConnect Setup exePath  \"%s\"", exePath.c_str());
    log_info("BeidConnect Setup creating \"%s\"", chromeFilePath.c_str());
    log_info("BeidConnect Setup creating \"%s\"", firefoxFilePath.c_str());
#endif
    bool chromeFileStatus = writeFile(chromeFilePath, exePath, true);
    if (chromeFileStatus) {
        log_info("BeidConnect Setup Chrome config file creation Succeed");
    }
    else{
        log_info("BeidConnect Setup Chrome config file creation Failed");
    }
    bool firefoxFileStatus = writeFile(firefoxFilePath, exePath, false);
    if (firefoxFileStatus) {
        log_info("BeidConnect Setup Firefox config file creation Succeed");
    }
    else{
        log_info("BeidConnect Setup Firefox config file creation Failed");
    }
    return chromeFileStatus&&firefoxFileStatus?0:-1;
}
