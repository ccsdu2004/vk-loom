#pragma once

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace loom_test {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) {
        registry().push_back(TestCase{name, fn});
    }
};

inline int run_all() {
    for (const TestCase& test : registry()) {
        std::printf("[ RUN      ] %s\n", test.name);
        test.fn();
        std::printf("[       OK ] %s\n", test.name);
    }
    std::printf("[  PASSED  ] %zu test(s)\n", registry().size());
    return 0;
}

}  // namespace loom_test

#define LOOM_TEST(name)                                                      \
    static void name();                                                      \
    static ::loom_test::Registrar name##_registrar(#name, &name);            \
    static void name()

#define LOOM_CHECK(condition)                                                \
    do {                                                                     \
        if (!(condition)) {                                                  \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__,      \
                         __LINE__, #condition);                              \
            std::exit(1);                                                    \
        }                                                                    \
    } while (false)
