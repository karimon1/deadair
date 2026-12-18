// DEAD AIR - minimal leveled logger (stdout/stderr + optional file).
#pragma once
#include <cstdarg>
#include <string>

namespace da {
enum class LogLevel { Debug = 0, Info, Warn, Error };
void logSetLevel(LogLevel lvl);
void logSetFile(const std::string& path);
void logSetTag(const char* tag);  // prefix e.g. "SV" / "CL"
void logWrite(LogLevel lvl, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
}  // namespace da

#define LOGD(...) ::da::logWrite(::da::LogLevel::Debug, __VA_ARGS__)
#define LOGI(...) ::da::logWrite(::da::LogLevel::Info, __VA_ARGS__)
#define LOGW(...) ::da::logWrite(::da::LogLevel::Warn, __VA_ARGS__)
#define LOGE(...) ::da::logWrite(::da::LogLevel::Error, __VA_ARGS__)
