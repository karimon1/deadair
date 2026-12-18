// DEAD AIR - minimal child-process control (used to launch a hosted dedicated server).
// POSIX: posix_spawn + signals. Windows: CreateProcessW (no console window).
#pragma once

#include <string>
#include <vector>

namespace da {

class ChildProcess {
public:
    ChildProcess() = default;
    ~ChildProcess() { stop(); }
    ChildProcess(const ChildProcess&) = delete;
    ChildProcess& operator=(const ChildProcess&) = delete;

    // args[0] is the executable path. stdin is empty, stdout+stderr go to `logPath`.
    bool start(const std::vector<std::string>& args, const std::string& logPath);
    bool running() const { return handle_ != 0; }
    // Returns true (once) if the process has exited since the last call.
    bool pollExited();
    // Asks the process to quit, waits up to `graceMs`, then kills it.
    void stop(int graceMs = 2000);
    long id() const { return pid_; }

private:
    long long handle_ = 0;  // pid on POSIX, HANDLE on Windows
    long pid_ = 0;
};

}  // namespace da
