#pragma once
// PC stand-in for logcat: lines go to the console and to rifts_log.txt beside the game.
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <cstring>
enum { ANDROID_LOG_UNKNOWN = 0, ANDROID_LOG_DEFAULT, ANDROID_LOG_VERBOSE, ANDROID_LOG_DEBUG, ANDROID_LOG_INFO,
       ANDROID_LOG_WARN, ANDROID_LOG_ERROR, ANDROID_LOG_FATAL, ANDROID_LOG_SILENT };
inline FILE*& pc_logFile() { static FILE* f = nullptr; return f; }
inline int __android_log_print(int, const char* tag, const char* fmt, ...) {
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    char buf[8192];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    size_t n = strlen(buf);
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
    fprintf(stdout, "%s: %s\n", tag, buf);
    if (pc_logFile()) { fprintf(pc_logFile(), "%s: %s\n", tag, buf); fflush(pc_logFile()); }
    return (int) n;
}
