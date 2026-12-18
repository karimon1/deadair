#include "core/fs.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "core/log.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace da {
namespace {
std::string g_root = ".";
std::string g_exeDir = ".";

bool looksLikeRoot(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p / "shaders", ec) && fs::exists(p / "maps", ec);
}
}  // namespace

void fsInit(const char* argv0) {
    std::error_code ec;
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    fs::path exe = n ? fs::path(std::wstring(buf, n)) : fs::path();
    if (n == 0) ec = std::make_error_code(std::errc::no_such_file_or_directory);
#else
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
#endif
    if (ec && argv0) exe = fs::absolute(argv0, ec);
    g_exeDir = exe.parent_path().string();

    std::vector<fs::path> candidates;
    if (const char* env = std::getenv("DEADAIR_DATA")) candidates.emplace_back(env);
    candidates.push_back(exe.parent_path());
    candidates.push_back(exe.parent_path().parent_path());
    candidates.push_back(exe.parent_path() / ".." / "share" / "deadair");
    candidates.push_back(fs::current_path(ec));
    for (auto& c : candidates) {
        if (looksLikeRoot(c)) {
            g_root = fs::weakly_canonical(c, ec).string();
            LOGI("data root: %s", g_root.c_str());
            return;
        }
    }
    LOGW("could not locate data root; using cwd");
    g_root = ".";
}

const std::string& fsDataRoot() { return g_root; }
std::string fsDataPath(const std::string& rel) { return g_root + "/" + rel; }
std::string fsExeDir() { return g_exeDir; }

std::string fsUserDir() {
    std::string base;
#ifdef _WIN32
    if (const char* a = std::getenv("APPDATA"); a && *a) base = a;
    else base = ".";
#else
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) base = x;
    else if (const char* h = std::getenv("HOME")) base = std::string(h) + "/.config";
    else base = ".";
#endif
    std::string dir = base + "/deadair";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

std::optional<std::string> fsReadText(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::optional<std::vector<uint8_t>> fsReadBinary(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool fsWriteText(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << text;
    return (bool)f;
}

int64_t fsModTime(const std::string& path) {
    std::error_code ec;
    auto t = fs::last_write_time(path, ec);
    if (ec) return 0;
    return (int64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count();
}

bool fsExists(const std::string& path) {
    std::error_code ec;
    return fs::exists(path, ec);
}

std::vector<std::string> fsListDir(const std::string& dir, const std::string& ext) {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        if (e.is_regular_file() && e.path().extension() == ext) out.push_back(e.path().filename().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}
}  // namespace da
