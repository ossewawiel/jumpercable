// jumper: this type has no field list
#include <jumper/readers.hpp>
struct Order { int id = 0; };
int main() { Order order; return static_cast<int>(jumper::read_json(order, "{}").size()); }
