#pragma once

#ifndef BEIDCONNECT_COMMON_LOG_HPP
#define BEIDCONNECT_COMMON_LOG_HPP

#ifndef MAX_PATH
#define MAX_PATH          260
#endif

#if defined(__GNUC__) || defined(__clang__)
#define BEID_PRINTF_FORMAT(fmt_idx, args_idx) __attribute__((format(printf, fmt_idx, args_idx)))
#else
#define BEID_PRINTF_FORMAT(fmt_idx, args_idx)
#endif

#ifdef __cplusplus
extern "C" {
#endif

void log_init(const char *pszLogFile, int logStdOut, int logErrorStdOut);
void log_info_(const char *string,... ) BEID_PRINTF_FORMAT(1, 2);
void log_info(const char *string,... ) BEID_PRINTF_FORMAT(1, 2);
void log_error(const char *string,... ) BEID_PRINTF_FORMAT(1, 2);
 
#ifdef __cplusplus
}
#endif

#endif
