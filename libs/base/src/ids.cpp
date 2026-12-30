#include "ids.hpp"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <exception>
#include <functional>
#include <random>
#include <thread>

namespace jumper::detail {
namespace {

// SplitMix64: eight bytes for each thread. Two threads that began at the same place would give the same ids, so the place
// is 64 bits of the system's own randomness.
std::uint64_t next_number() noexcept {
    thread_local std::uint64_t at = [] {
        try {
            std::random_device device;
            return std::uint64_t{device()} << 32 | device();
        } catch (const std::exception&) { // The system has none. Ids that may repeat are better than no service.
            return static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) ^ std::uint64_t{std::hash<std::thread::id>{}(std::this_thread::get_id())} << 20;
        }
    }();
    std::uint64_t mixed = at += 0x9E3779B97F4A7C15u;
    mixed = (mixed ^ mixed >> 30) * 0xBF58476D1CE4E5B9u;
    mixed = (mixed ^ mixed >> 27) * 0x94D049BB133111EBu;
    return mixed ^ mixed >> 31;
}

} // namespace

void make_id(std::span<unsigned char, 8> out) noexcept {
    std::uint64_t number = 0;
    while (number == 0) number = next_number();
    std::memcpy(out.data(), &number, out.size());
}
Trace new_trace() noexcept {
    Trace made;
    const std::span<unsigned char, 16> all(made.trace_id);
    make_id(all.first<8>());
    make_id(all.last<8>());
    make_id(made.span_id);
    return made;
}

} // namespace jumper::detail
