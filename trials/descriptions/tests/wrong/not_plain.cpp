// jumper: only a plain struct can be described
#include <jumper/readers.hpp>
class Order { public: explicit Order(int n) : id(n) {} int id; };
constexpr auto describe(jumper::type<Order>) { return jumper::fields( jumper::field<&Order::id>()); }
