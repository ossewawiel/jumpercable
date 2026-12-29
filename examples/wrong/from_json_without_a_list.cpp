// expect: jumper: from_json reads a struct with a field list
#include <jumper/json/json.hpp>

struct Order {
    long long id = 0;
};

bool reads(std::string_view text) {
    return jumper::from_json<Order>(text).has_value(); // wrong
}
