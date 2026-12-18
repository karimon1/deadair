#include "core/log.h"

#include <chrono>
#include <cstdio>
#include <mutex>

namespace da {
namespace {
LogLevel g_level = LogLevel::Info;
FILE* g_file = nullptr;
std::string g_tag = "DA";
std::mutex g_mutex;
const auto g_start = std::chrono::steady_clock::now();
}  // namespace

void logSetLevel(LogLevel lvl) { g_level = lvl; }
void logSetTag(const char* tag) { g_tag = tag; }
void logSetFile(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) fclose(g_file);
    g_file = fopen(path.c_str(), "w");
}

void logWrite(LogLevel lvl, const char* fmt, ...) {
    if (lvl < g_level) return;
    static const char* names[] = {"DBG", "INF", "WRN", "ERR"};
    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lock(g_mutex);
    FILE* out = lvl >= LogLevel::Warn ? stderr : stdout;
    fprintf(out, "[%9.3f][%s][%s] %s\n", t, g_tag.c_str(), names[(int)lvl], msg);
    fflush(out);
    if (g_file) {
        fprintf(g_file, "[%9.3f][%s][%s] %s\n", t, g_tag.c_str(), names[(int)lvl], msg);
        fflush(g_file);
    }
}
}  // namespace da
