// expect: A moment in time takes none of these
#include <jumper/base/base.hpp>

#include <chrono>

struct Event {
    long long id = 0;
    std::chrono::system_clock::time_point created_at;
};
constexpr auto describe(jumper::type<Event>) {
    using namespace std::chrono_literals;
    return jumper::fields(jumper::field<&Event::id>(), jumper::field<&Event::created_at>(jumper::at_least(1s))); // wrong
}
