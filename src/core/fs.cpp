#include "core/fs.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#include "core/log.h"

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
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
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
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) base = x;
    else if (const char* h = std::getenv("HOME")) base = std::string(h) + "/.config";
    else base = ".";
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
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) return 0;
    return (int64_t)st.st_mtim.tv_sec * 1000000000ll + st.st_mtim.tv_nsec;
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
