// expect: a_json_name_is_not_empty_and_holds_no_control_character_and_only_utf_8
#include <jumper/base/describe.hpp>

#include <string>

struct Event {
    std::string id;
};
constexpr auto describe(jumper::type<Event>) {
    using namespace jumper;
    return fields(field<&Event::id>(json_name{""})); // wrong
}
