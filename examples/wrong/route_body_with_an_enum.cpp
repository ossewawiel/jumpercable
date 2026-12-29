// expect: jumper: a field of this struct is an enum
#include <jumper/web/web.hpp>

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

class EventApi {
public:
    void add(Event event);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<EventApi>& r) {
        r.route<"POST /events">(&EventApi::add); // wrong
    });
}
