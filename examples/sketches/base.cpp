// Sketches for jumper-base (AG-01). Each one is what a user writes for one job. The header was derived from them.
// The field lists of the shop are in examples/shop/shop_fields.hpp, and they are sketches 1 to 5:
//   1. a list with a description and two rules      RetrySettings
//   2. a secret that must be set                    OrderSettings::api_key
//   3. a field that stays out on purpose            OrderSettings::cached_total
//   4. a nested struct, a list and an optional      OrderSettings::retry, tags, region
//   5. a number of bytes that accepts "10MB"        OrderSettings::largest_upload
#include "shop/shop_fields.hpp"

#include <jumper/base/base.hpp>

#include <iostream>
#include <string>

namespace base_sketches { // Each sketch has a namespace of its own, so that one file holds them all.

// 6. Give a field another name outside the program. Settings read it as "house-number", JSON as "houseNumber", SQL as "house_number".
namespace s06 {
struct Address {
    std::string street;
    int number = 0;
};
constexpr auto describe(jumper::type<Address>) {
    using namespace jumper;
    return fields(field<&Address::street>(not_empty), field<&Address::number>(named{"house_number"}, at_least(1)));
}
} // namespace s06

// 7. PetClinic: the body of "add an owner". Its rules are the ones that the original declares, without the pattern.
namespace s07 {
struct NewOwner {
    std::string first_name;
    std::string last_name;
    std::string telephone;
    std::optional<int> floor;
};
constexpr auto describe(jumper::type<NewOwner>) {
    using namespace jumper;
    return fields(field<&NewOwner::first_name>(size(1, 30)), field<&NewOwner::last_name>(size(1, 30)),
                  field<&NewOwner::telephone>(size(1, 20), required), field<&NewOwner::floor>(at_least(0)));
}
} // namespace s07

// 8. Return a result when the caller must decide (D-06). "Not found" is an outcome here, not a fault.
namespace s08 {
inline constexpr jumper::Code order_missing{"SHOP-ORD-0001"};

jumper::Result<shop::Order> find(shop::Store& store, long long id) {
    if (auto order = store.find(id)) return *order;
    return jumper::Error{order_missing, "there is no order " + std::to_string(id)};
}
} // namespace s08

// 9. Use a result: decide, or let value() throw the error that it holds.
namespace s09 {
std::string customer_of(shop::Store& store, long long id) {
    auto order = s08::find(store, id);
    if (!order) return "nobody: " + std::string(order.error().reason());
    return order->customer;
}
std::size_t lines_of(shop::Store& store, long long id) { return s08::find(store, id).value().lines.size(); }
} // namespace s09

// 10. A command with nothing to return. PetClinic: "delete an owner" answers 404 when there is none.
namespace s10 {
jumper::Result<void> remove(shop::MemoryStore& store, long long id) {
    if (!store.find(id)) return jumper::Error{s08::order_missing, "there is no order " + std::to_string(id)};
    store.saved.clear();
    return {};
}
} // namespace s10

// 11. An error type of your own, when the caller needs more than a code and a reason.
namespace s11 {
enum class Refused { too_many_lines, customer_blocked };
jumper::Result<long long, Refused> place(shop::Orders& orders, const std::string& customer, std::vector<shop::Line> lines) {
    if (lines.size() > 100) return Refused::too_many_lines;
    return orders.place(customer, std::move(lines));
}
} // namespace s11

// 12. Catch a framework error. report() prints one line for each fault, with the code first.
namespace s12 {
template <class Work> int guarded(Work work) {
    try {
        work();
        return 0;
    } catch (const jumper::Error& error) {
        std::cerr << error.report();
        return error.code() == jumper::codes::result_without_value ? 3 : 1;
    }
}
} // namespace s12

// 13. A test reads one fault: its code, its reason, the fix and the place.
namespace s13 {
bool names_the_key(const jumper::Error& error) {
    const jumper::Fault& first = error.faults().front();
    return first.code.text() == "JUMPER-CFG-0001" && first.reason.find("orders.max-lines") != std::string::npos && !first.fix.empty() &&
           !first.where.empty();
}
} // namespace s13

// 14. The version of the linked library.
namespace s14 {
void print() { std::cout << "jumpercable " << jumper::version() << '\n'; }
} // namespace s14

} // namespace base_sketches
