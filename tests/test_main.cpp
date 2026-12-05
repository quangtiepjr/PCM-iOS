#include <cstdio>

#include "TestFramework.h"

int main() {
    int ran = 0;
    for (const auto& c : pcmtest::registry()) {
        const int before = pcmtest::failures();
        c.fn();
        ++ran;
        std::printf("%s %s\n", pcmtest::failures() == before ? "[ OK ]" : "[FAIL]", c.name);
    }
    std::printf("\n%d tests, %d failed checks\n", ran, pcmtest::failures());
    return pcmtest::failures() == 0 ? 0 : 1;
}
