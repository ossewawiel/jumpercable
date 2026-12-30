// expect: jumper: a field of this struct is an enum
#include <jumper/json/json.hpp>

#include <string>

enum class State { open, paid };
struct Order {
    long long id = 0;
    State state = State::open;
};
inline constexpr auto order_list = jumper::fields(jumper::field<&Order::id>(), jumper::field<&Order::state>());
constexpr const auto& describe(jumper::type<Order>) { return order_list; }

std::string text(const Order& order) {
    return jumper::to_json(order); // wrong
}
