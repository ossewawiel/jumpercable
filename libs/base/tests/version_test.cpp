#include <jumper/base/version.hpp>

#include <cstdio>

// A user's program is C++20. The numbers differ between compilers, so this only rules out C++23.
#if defined(_MSVC_LANG)
static_assert(_MSVC_LANG == 202002L);
#else
static_assert(__cplusplus == 202002L);
#endif

int main() {
    if (jumper::version() != "0.0.1") {
        std::puts("jumper::version() returned the wrong text");
        return 1;
    }
    return 0;
}
