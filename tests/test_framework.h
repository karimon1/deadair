// DEAD AIR - minimal self-contained test framework.
#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace dt {
struct TestCase {
    const char* name;
    std::function<void()> fn;
};
std::vector<TestCase>& registry();
extern int g_failures;
struct Registrar {
    Registrar(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};
}  // namespace dt

#define TEST(name)                                                   \
    static void test_##name();                                       \
    static dt::Registrar reg_##name(#name, test_##name);             \
    static void test_##name()

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            ++dt::g_failures;                                                        \
            fprintf(stderr, "    CHECK FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                            \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                                      \
    do {                                                                                           \
        double _a = (a), _b = (b);                                                                 \
        if (!(std::fabs(_a - _b) <= (eps))) {                                                      \
            ++dt::g_failures;                                                                      \
            fprintf(stderr, "    CHECK_NEAR FAILED %s:%d: %s=%g vs %s=%g (eps %g)\n", __FILE__, __LINE__, #a, _a, \
                    #b, _b, (double)(eps));                                                        \
        }                                                                                          \
    } while (0)
