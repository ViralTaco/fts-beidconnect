#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <stdarg.h>
#include <mutex>
#include "log.hpp"
#include "general.h"

#if defined(DEBUG) && defined(_WIN32)
#include <windows.h>
#endif

/******************************************************************************
 *
 * Globals
 *
 ******************************************************************************/
namespace {
std::mutex g_logMutex;
}

char g_szLogFile[MAX_PATH] = "";
int g_logStdOut = 0;
int g_logErrorStdOut = 0;

/******************************************************************************
 *
 * Helpers
 *
 ******************************************************************************/
static void format_log_message(char* buf, size_t buf_size, const char* fmt, va_list args)
{
    if (buf_size == 0)
        return;
    buf[0] = '\0';
    if (fmt == nullptr)
        return;
#ifdef _WIN32
    _vsnprintf(buf, buf_size - 1, fmt, args);
    buf[buf_size - 1] = '\0';
#else
    vsnprintf(buf, buf_size, fmt, args);
#endif
}

/******************************************************************************
 *
 * log_init
 *
 ******************************************************************************/
void log_init(const char *pszLogFile, int logStdOut, int logErrorStdOut)
{
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        if (pszLogFile != nullptr)
        {
            strncpy(g_szLogFile, pszLogFile, sizeof(g_szLogFile) - 1);
            g_szLogFile[sizeof(g_szLogFile) - 1] = '\0';
        }
        else
        {
            g_szLogFile[0] = '\0';
        }
        g_logStdOut = logStdOut;
        g_logErrorStdOut = logErrorStdOut;
    }
    log_info("************* beidconnect " BEIDCONNECT_VERSION " *************");
}

/******************************************************************************
 *
 * log_info_ (does not add linefeed at end)
 *
 ******************************************************************************/
void log_info_(const char *string, ...)
{
    if (string == nullptr)
        return;

#if defined(DEBUG) && defined(_WIN32)
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        static char buf2[0x4000];
        va_list args2;
        va_start(args2, string);
        format_log_message(buf2, sizeof(buf2), string, args2);
        va_end(args2);
        OutputDebugStringA(buf2);
        OutputDebugStringA("\n");
    }
#endif

#ifdef LOG_INFO
    std::lock_guard<std::mutex> lock(g_logMutex);
    static char buf[0x4000];
    if (g_szLogFile[0] == '\0')
        return;
    FILE *fp = fopen(g_szLogFile, "a");
    if (fp == nullptr)
        return;

    va_list args;
    va_start(args, string);
    format_log_message(buf, sizeof(buf), string, args);
    va_end(args);

    fprintf(fp, "%s", buf);
    fclose(fp);

#ifdef _DEBUG
    if (g_logStdOut)
        fprintf(stderr, "%s", buf);
#endif
#endif
}

/******************************************************************************
 *
 * log_info
 *
 ******************************************************************************/
void log_info(const char *string, ...)
{
    if (string == nullptr)
        return;

#if defined(DEBUG) && defined(_WIN32)
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        static char buf2[0x4000];
        va_list args2;
        va_start(args2, string);
        format_log_message(buf2, sizeof(buf2), string, args2);
        va_end(args2);
        OutputDebugStringA(buf2);
        OutputDebugStringA("\n");
    }
#endif

#ifdef LOG_INFO
    std::lock_guard<std::mutex> lock(g_logMutex);
    static char buf[0x4000];
    if (g_szLogFile[0] == '\0')
        return;
    FILE *fp = fopen(g_szLogFile, "a");
    if (fp == nullptr)
        return;

    va_list args;
    va_start(args, string);
    format_log_message(buf, sizeof(buf), string, args);
    va_end(args);

    fprintf(fp, "%s\n", buf);
    fclose(fp);

    if (g_logStdOut)
        fprintf(stderr, "%s\n", buf);
#endif
}

/******************************************************************************
 *
 * log_error
 *
 ******************************************************************************/
void log_error(const char *string, ...)
{
    if (string == nullptr)
        return;

#if defined(DEBUG) && defined(_WIN32)
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        static char buf2[0x4000];
        va_list args2;
        va_start(args2, string);
        format_log_message(buf2, sizeof(buf2), string, args2);
        va_end(args2);
        OutputDebugStringA(buf2);
        OutputDebugStringA("\n");
    }
#endif

    std::lock_guard<std::mutex> lock(g_logMutex);
    static char buf[0x4000];
    char timestring[32] = "";
    time_t rawtime;
    struct tm tm_buf;
    struct tm *timeinfo = nullptr;

    time(&rawtime);
#ifdef _WIN32
    if (localtime_s(&tm_buf, &rawtime) == 0)
        timeinfo = &tm_buf;
#else
    timeinfo = localtime_r(&rawtime, &tm_buf);
#endif
    if (timeinfo != nullptr)
    {
        strftime(timestring, sizeof(timestring), "%x-%X", timeinfo);
    }

    if (g_szLogFile[0] == '\0')
        return;
    FILE *fp = fopen(g_szLogFile, "a");
    if (fp == nullptr)
        return;

    va_list args;
    va_start(args, string);
    format_log_message(buf, sizeof(buf), string, args);
    va_end(args);

    fprintf(fp, "%s %s \n", timestring, buf);
    fclose(fp);

#ifdef _DEBUG
    if (g_logErrorStdOut)
        fprintf(stderr, "%s\n", buf);
#endif
}
