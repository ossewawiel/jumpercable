// expect: jumper: two fields of this struct, or of a struct inside it, have one name in JSON
#include <jumper/json/json.hpp>

#include <string>

struct Event {
    std::string id;
    std::string event_id;
};
constexpr auto describe(jumper::type<Event>) {
    using namespace jumper;
    return fields(field<&Event::id>(json_name{"eventId"}), field<&Event::event_id>()); // JSON spells `event_id` as `eventId` too.
}

std::string written(const Event& event) {
    return jumper::to_json(event); // wrong
}
