// expect: jumper: to_json takes a struct with a field list
#include <jumper/json/json.hpp>

struct Order {
    long long id = 0;
};

std::string text(const Order& order) {
    return jumper::to_json(order); // wrong
}
