// expect: jumper: two fields of this struct, or of a struct inside it, have one name in JSON
#include <jumper/json/json.hpp>

#include <string>

struct Event {
    std::string id;
    std::string event_id;
};
constexpr auto describe(jumper::type<Event>) {
    using namespace jumper;
    return fields(field<&Event::id>(named{"event_id"}), field<&Event::event_id>()); // Both are `eventId` in JSON.
}

std::string written(const Event& event) {
    return jumper::to_json(event); // wrong
}
