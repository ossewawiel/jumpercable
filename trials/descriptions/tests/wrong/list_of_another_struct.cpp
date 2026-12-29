// jumper: this list belongs to another struct
#include <jumper/readers.hpp>
struct Order { int id = 0; };
struct Other { int size = 0; };
constexpr auto describe(jumper::type<Order>) { return jumper::fields( jumper::field<&Other::size>()); }
int main() { Order order; return static_cast<int>(jumper::read_json(order, "{}").size()); }
