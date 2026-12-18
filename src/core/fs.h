// DEAD AIR - filesystem helpers and data-root resolution.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace da {
// Locates the directory holding shaders/, assets/, maps/ (env DEADAIR_DATA, exe dir, cwd, ../share).
void fsInit(const char* argv0);
const std::string& fsDataRoot();
std::string fsDataPath(const std::string& rel);
// Per-user writable dir (~/.config/deadair), created on demand.
std::string fsUserDir();
std::optional<std::string> fsReadText(const std::string& path);
std::optional<std::vector<uint8_t>> fsReadBinary(const std::string& path);
bool fsWriteText(const std::string& path, const std::string& text);
int64_t fsModTime(const std::string& path);  // 0 if missing
bool fsExists(const std::string& path);
std::vector<std::string> fsListDir(const std::string& dir, const std::string& ext);
std::string fsExeDir();
}  // namespace da
