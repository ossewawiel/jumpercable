// redefinition of|already has a body
#include <jumper/readers.hpp>
struct Order { int id = 0; };
constexpr auto describe(jumper::type<Order>) { return jumper::fields( jumper::field<&Order::id>()); }
constexpr auto describe(jumper::type<Order>) { return jumper::fields( jumper::field<&Order::id>()); }
