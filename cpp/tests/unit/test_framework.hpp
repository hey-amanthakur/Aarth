// Minimal header-only test harness; keeps the C++ core dependency-free.
#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace test {

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

inline int& failures() {
    static int f = 0;
    return f;
}

inline int& checks() {
    static int c = 0;
    return c;
}

struct Registrar {
    Registrar(const std::string& name, std::function<void()> fn) {
        registry().push_back({name, std::move(fn)});
    }
};

inline void expect(bool cond, const char* expr, const char* file, int line) {
    ++checks();
    if (!cond) {
        ++failures();
        std::fprintf(stderr, "  FAIL [%s:%d]  %s\n", file, line, expr);
    }
}

inline int run_all(const std::string& filter = "") {
    int ran = 0;
    for (auto& t : registry()) {
        if (!filter.empty() && t.name.find(filter) == std::string::npos) {
            continue;
        }
        ++ran;
        const int before = failures();
        std::printf("[ RUN  ] %s\n", t.name.c_str());
        try {
            t.fn();
        } catch (const std::exception& e) {
            ++failures();
            std::fprintf(stderr, "  EXCEPTION %s\n", e.what());
        }
        if (failures() == before) {
            std::printf("[  OK  ] %s\n", t.name.c_str());
        } else {
            std::printf("[FAILED] %s\n", t.name.c_str());
        }
    }
    std::printf("\n%d checks, %d failures", checks(), failures());
    if (!filter.empty()) {
        std::printf(" (%d tests matched '%s')", ran, filter.c_str());
    }
    std::printf("\n");
    return failures() == 0 ? 0 : 1;
}

}  // namespace test

#define TEST(name)                                                     \
    static void test__##name();                                        \
    static test::Registrar reg__##name(#name, test__##name);           \
    static void test__##name()

#define EXPECT(cond) test::expect((cond), #cond, __FILE__, __LINE__)
#define EXPECT_EQ(a, b)                                                 \
    do {                                                                \
        auto _x = (a); auto _y = (b);                                   \
        ++test::checks();                                               \
        if (!(_x == _y)) {                                              \
            ++test::failures();                                         \
            std::ostringstream _os;                                     \
            _os << "  FAIL [" << __FILE__ << ":" << __LINE__            \
                << "]  " << #a << " == " << #b << "  (got value differs)\n"; \
            std::fprintf(stderr, "%s", _os.str().c_str());             \
        }                                                               \
    } while (0)