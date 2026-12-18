#include <chrono>
#include <cstring>

#include "core/fs.h"
#include "core/log.h"
#include "test_framework.h"

namespace dt {
std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}
int g_failures = 0;
}  // namespace dt

int main(int argc, char** argv) {
    da::fsInit(argv[0]);
    da::logSetLevel(da::LogLevel::Warn);
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0, failedTests = 0;
    for (auto& t : dt::registry()) {
        if (filter && !strstr(t.name, filter)) continue;
        int before = dt::g_failures;
        auto t0 = std::chrono::steady_clock::now();
        printf("[ RUN  ] %s\n", t.name);
        fflush(stdout);
        t.fn();
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        bool ok = dt::g_failures == before;
        printf("[ %s ] %s (%.0f ms)\n", ok ? " OK " : "FAIL", t.name, ms);
        ++run;
        if (!ok) ++failedTests;
    }
    printf("\n%d tests, %d failed, %d failed checks\n", run, failedTests, dt::g_failures);
    return failedTests == 0 ? 0 : 1;
}
