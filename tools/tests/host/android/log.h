// Stand-in for the NDK's <android/log.h> in the unit tests' Windows build
// (tools/tests/host.sh): log lines go to stdout.
#pragma once
#include <cstdarg>
#include <cstdio>
enum { ANDROID_LOG_DEBUG = 3, ANDROID_LOG_INFO = 4, ANDROID_LOG_WARN = 5, ANDROID_LOG_ERROR = 6 };
inline int __android_log_print(int, const char* tag, const char* fmt, ...) {
    va_list a; va_start(a, fmt); printf("%s: ", tag); int n = vprintf(fmt, a); va_end(a); printf("\n"); return n;
}
