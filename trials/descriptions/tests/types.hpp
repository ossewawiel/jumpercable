// The types of the example, each with its field list beside it.
#pragma once
#include <jumper/describe.hpp>

namespace shop {

struct Address {
    std::string street;
    int number = 0;
};
constexpr auto describe(jumper::type<Address>) {
    return jumper::fields(jumper::field<&Address::street>("Street", jumper::not_empty),
                          jumper::field<&Address::number>("House number", jumper::min(1)));
}

struct Line {
    std::string sku;
    int quantity = 1;
};
constexpr auto describe(jumper::type<Line>) {
    return jumper::fields(jumper::field<&Line::sku>(), jumper::field<&Line::quantity>(jumper::min(1), jumper::max(99)));
}

struct Order {
    long long id = 0;
    std::string customer_name;
    std::optional<int> discount;
    Address to;
    std::vector<Line> lines;
    std::chrono::seconds time_to_pay{5};
    std::string api_key;
    double weight = 0;
    bool paid = false;
    int cached = 7;
};
constexpr auto describe(jumper::type<Order>) {
    using namespace jumper;
    return fields(field<&Order::id>("Order number"),
                  field<&Order::customer_name>("Who ordered", not_empty),
                  field<&Order::discount>("Percent"),
                  field<&Order::to>(),
                  field<&Order::lines>(),
                  field<&Order::time_to_pay>(min(std::chrono::seconds{1})),
                  field<&Order::api_key>(secret),
                  field<&Order::weight>(named{"mass"}),
                  field<&Order::paid>(),
                  skip<&Order::cached>());
}

// A type that holds itself.
struct Tree {
    std::string name;
    std::vector<Tree> children;
};
constexpr auto describe(jumper::type<Tree>) { return jumper::fields(jumper::field<&Tree::name>(), jumper::field<&Tree::children>()); }

// What one row of a query gives.
struct Account {
    long long id = 0;
    std::string owner_name;
    std::optional<double> balance;
    bool active = false;
};
constexpr auto describe(jumper::type<Account>) {
    using namespace jumper;
    return fields(field<&Account::id>(), field<&Account::owner_name>(), field<&Account::balance>(), field<&Account::active>());
}

}  // namespace shop
