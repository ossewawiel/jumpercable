// jumper: this rule does not fit the type
#include <jumper/readers.hpp>
struct Order { int id = 0; std::string customer; std::vector<int> lines; };
constexpr auto describe(jumper::type<Order>) { return jumper::fields(
    jumper::field<&Order::id>(), jumper::field<&Order::customer>(jumper::min(1)), jumper::field<&Order::lines>()); }
