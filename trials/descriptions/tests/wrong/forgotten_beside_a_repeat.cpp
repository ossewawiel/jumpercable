// jumper: a field is listed twice
#include <jumper/readers.hpp>
struct Order { int id = 0; std::string customer; std::vector<int> lines; };
constexpr auto describe(jumper::type<Order>) { return jumper::fields(
    jumper::field<&Order::id>(), jumper::field<&Order::customer>(), jumper::field<&Order::customer>()); }
