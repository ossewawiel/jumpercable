// The field lists of the shop's structs. One list for each struct, in one header, beside the domain header.
// The wiring files include this file. The domain files do not (P-02).
#pragma once
#include "shop.hpp"

#include <jumper/base/base.hpp>

namespace shop {

constexpr auto describe(jumper::type<Line>) {
    using namespace jumper;
    return fields(field<&Line::sku>(not_empty), field<&Line::quantity>(at_least(1), at_most(99)));
}

constexpr auto describe(jumper::type<Order>) {
    using namespace jumper;
    return fields(field<&Order::id>(), field<&Order::customer>(not_empty), field<&Order::lines>(not_empty));
}

constexpr auto describe(jumper::type<RetrySettings>) {
    using namespace jumper;
    using namespace std::chrono_literals;
    return fields(field<&RetrySettings::attempts>("How often a call is tried.", at_least(1), at_most(10)),
                  field<&RetrySettings::pause>("The wait between two tries.", at_least(10ms)));
}

constexpr auto describe(jumper::type<OrderSettings>) {
    using namespace jumper;
    using namespace std::chrono_literals;
    return fields(field<&OrderSettings::max_lines>("Most lines in one order.", at_least(1), at_most(500)),
                  field<&OrderSettings::time_to_pay>("How long an order waits for its payment.", at_least(1s)),
                  field<&OrderSettings::api_key>("The key of the payment service.", secret, required),
                  field<&OrderSettings::region>("Where the orders are kept."),
                  field<&OrderSettings::tags>("Words that every order gets."),
                  field<&OrderSettings::largest_upload>("The largest file a customer may send.", bytes),
                  field<&OrderSettings::retry>(),
                  skip<&OrderSettings::cached_total>());
}

} // namespace shop
