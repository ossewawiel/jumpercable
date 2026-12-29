// expect: jumper: a field of this struct is an enum
#include <jumper/json/json.hpp>

#include <string>

enum class Kind { clock_in, clock_out };
struct Event {
    std::string id;
    Kind kind = Kind::clock_in;
};
constexpr auto describe(jumper::type<Event>) {
    using namespace jumper;
    return fields(field<&Event::id>(), field<&Event::kind>());
}

std::string written(const Event& event) {
    return jumper::to_json(event); // wrong
}
