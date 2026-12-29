// moving the result of a transaction must be noexcept
#include <jumper/decorators.hpp>
extern jumper::Database& db;
struct Order {
    Order();
    Order(Order const&); // no move, and a copy can throw
};
auto place = jumper::transaction(db, [](jumper::Transaction&) { return Order{}; });
