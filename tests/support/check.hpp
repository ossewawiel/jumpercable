// The smallest thing that a unit test needs: named cases, and a check that says where it failed. A test program is
// C++20 and has no other library behind it.
#pragma once

#include <cstdio>
#include <exception>
#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace check {

struct Case {
    const char* name;
    std::function<void()> body;
};
inline int failures = 0;

template <class T> std::string shown(const T& value) {
    std::ostringstream out;
    if constexpr (requires { out << value; }) out << value;
    else out << "(a value)";
    return out.str();
}
inline void failed(const char* file, int line, const std::string& what) {
    ++failures;
    std::printf("%s:%d: %s\n", file, line, what.c_str());
}
inline void that(bool holds, const char* words, const char* file, int line) {
    if (!holds) failed(file, line, std::string("does not hold: ") + words);
}
template <class A, class B> void equal(const A& got, const B& wanted, const char* words, const char* file, int line) {
    if (!(got == wanted)) failed(file, line, std::string(words) + "\n    got:    " + shown(got) + "\n    wanted: " + shown(wanted));
}
// Runs every case, or only the one that the first argument names.
inline int run(int argc, char** argv, const std::vector<Case>& cases) {
    int ran = 0;
    for (const Case& one : cases) {
        if (argc > 1 && std::string_view(argv[1]) != one.name) continue;
        ++ran;
        const int before = failures;
        try {
            one.body();
        } catch (const std::exception& thrown) {
            failed(one.name, 0, std::string("threw: ") + thrown.what());
        } catch (...) { failed(one.name, 0, "threw something that is no std::exception"); }
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", one.name);
        std::fflush(stdout);
    }
    if (ran == 0) std::puts("no such case");
    return failures == 0 && ran > 0 ? 0 : 1;
}

} // namespace check

#define CHECK(...) ::check::that(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __FILE__, __LINE__)
#define CHECK_EQ(got, ...) ::check::equal((got), (__VA_ARGS__), #got, __FILE__, __LINE__)
// Runs the line and gives what it threw as an E, or fails.
#define CHECK_THROWS(E, ...)                                                                                           \
    [&]() -> std::unique_ptr<E> {                                                                                      \
        try {                                                                                                          \
            static_cast<void>(__VA_ARGS__);                                                                            \
        } catch (const E& caught_here) { return std::make_unique<E>(caught_here); }                                            \
        ::check::failed(__FILE__, __LINE__, "did not throw " #E ": " #__VA_ARGS__);                                    \
        return nullptr;                                                                                                \
    }()
