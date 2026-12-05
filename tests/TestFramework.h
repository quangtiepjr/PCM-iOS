// Minimal dependency-free test harness (no network needed to build tests).
#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace pcmtest {

struct Case {
    const char* name;
    std::function<void()> fn;
};

inline std::vector<Case>& registry() {
    static std::vector<Case> r;
    return r;
}

inline int& failures() {
    static int f = 0;
    return f;
}

struct Registrar {
    Registrar(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};

inline void fail(const char* file, int line, const std::string& msg) {
    ++failures();
    std::printf("    FAIL %s:%d: %s\n", file, line, msg.c_str());
}

}  // namespace pcmtest

#define PCM_CAT2(a, b) a##b
#define PCM_CAT(a, b) PCM_CAT2(a, b)
#define TEST(name)                                                                  \
    static void name();                                                             \
    static ::pcmtest::Registrar PCM_CAT(reg_, name)(#name, name);                   \
    static void name()

#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (!(cond)) ::pcmtest::fail(__FILE__, __LINE__, "CHECK(" #cond ")");       \
    } while (0)

#define CHECK_EQ(a, b)                                                              \
    do {                                                                            \
        const auto va_ = (a);                                                       \
        const auto vb_ = (b);                                                       \
        if (!(va_ == vb_))                                                          \
            ::pcmtest::fail(__FILE__, __LINE__,                                     \
                            std::string("CHECK_EQ(" #a ", " #b ") got ") +          \
                                std::to_string(va_) + " vs " + std::to_string(vb_)); \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                       \
    do {                                                                            \
        const double va_ = (a), vb_ = (b);                                          \
        if (std::fabs(va_ - vb_) > (eps))                                           \
            ::pcmtest::fail(__FILE__, __LINE__,                                     \
                            std::string("CHECK_NEAR(" #a ", " #b ") got ") +        \
                                std::to_string(va_) + " vs " + std::to_string(vb_)); \
    } while (0)
