#include "utilities/process.h"

#include <chrono>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace da {

#ifdef _WIN32

namespace {
std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
// Quotes one argument following the CommandLineToArgvW rules.
std::wstring quoteArg(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : a) {
        if (c == L'\\') {
            ++slashes;
        } else if (c == L'"') {
            out.append(slashes * 2 + 1, L'\\');
            out += c;
            slashes = 0;
        } else {
            out.append(slashes, L'\\');
            out += c;
            slashes = 0;
        }
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}
}  // namespace

bool ChildProcess::start(const std::vector<std::string>& args, const std::string& logPath) {
    if (args.empty() || running()) return false;
    std::wstring cmd;
    for (const auto& a : args) cmd += (cmd.empty() ? L"" : L" ") + quoteArg(widen(a));
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE log = CreateFileW(widen(logPath).c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = log;
    si.hStdError = log;
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(widen(args[0]).c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                             nullptr, &si, &pi);
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) return false;
    CloseHandle(pi.hThread);
    handle_ = (long long)(intptr_t)pi.hProcess;
    pid_ = (long)pi.dwProcessId;
    return true;
}

bool ChildProcess::pollExited() {
    if (!running()) return false;
    HANDLE h = (HANDLE)(intptr_t)handle_;
    if (WaitForSingleObject(h, 0) != WAIT_OBJECT_0) return false;
    CloseHandle(h);
    handle_ = 0;
    return true;
}

void ChildProcess::stop(int graceMs) {
    if (!running()) return;
    HANDLE h = (HANDLE)(intptr_t)handle_;
    // The server has no window to close and console control events need a shared console, so
    // termination is direct. All match state lives in memory; nothing is left half-written.
    (void)graceMs;
    TerminateProcess(h, 0);
    WaitForSingleObject(h, 2000);
    CloseHandle(h);
    handle_ = 0;
}

#else  // POSIX

bool ChildProcess::start(const std::vector<std::string>& args, const std::string& logPath) {
    if (args.empty() || running()) return false;
    std::vector<std::string> copy = args;
    std::vector<char*> argv;
    for (auto& a : copy) argv.push_back(a.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, STDOUT_FILENO, STDERR_FILENO);
    pid_t pid = -1;
    int rc = posix_spawn(&pid, copy[0].c_str(), &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) return false;
    handle_ = pid;
    pid_ = pid;
    return true;
}

bool ChildProcess::pollExited() {
    if (!running()) return false;
    int status = 0;
    if (waitpid((pid_t)handle_, &status, WNOHANG) != (pid_t)handle_) return false;
    handle_ = 0;
    return true;
}

void ChildProcess::stop(int graceMs) {
    if (!running()) return;
    pid_t pid = (pid_t)handle_;
    kill(pid, SIGTERM);  // the server shuts down cleanly and notifies its clients
    int status = 0;
    for (int waited = 0; waited < graceMs; waited += 50) {
        if (waitpid(pid, &status, WNOHANG) == pid) {
            handle_ = 0;
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
    handle_ = 0;
}

#endif

}  // namespace da
