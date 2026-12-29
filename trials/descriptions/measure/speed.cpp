// Reads and writes one order of about a kilobyte, through our table and through Glaze itself.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <glaze/json.hpp>
#include <jumper/readers.hpp>

struct Line { std::string sku; int quantity = 0; double price = 0; std::optional<std::string> note; };
constexpr auto describe(jumper::type<Line>) {
    using namespace jumper;
    return fields(field<&Line::sku>(), field<&Line::quantity>(), field<&Line::price>(), field<&Line::note>());
}
struct Order { long long id = 0; std::string customer; std::string city; bool paid = false; std::vector<Line> lines; };
constexpr auto describe(jumper::type<Order>) {
    using namespace jumper;
    return fields(field<&Order::id>(), field<&Order::customer>(), field<&Order::city>(), field<&Order::paid>(), field<&Order::lines>());
}

template <class Work> double microseconds(Work work) {  // Of one call: the best of ten rounds
    double best = 1e9;
    for (int round = 0; round < 10; ++round) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 20000; ++i) work();
        best = std::min(best, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / 20000);
    }
    return best;
}

int main() {
    Order order{42, "Zoe Example", "Johannesburg", true, {}};
    for (int i = 0; i < 16; ++i) order.lines.push_back({"part-" + std::to_string(i), i, 1.25 * i, i % 2 ? std::optional<std::string>{"fragile"} : std::nullopt});
    const std::string body = jumper::write_json(order);
    Order ours, direct;
    std::size_t sum = 0;
    if (!jumper::read_json(ours, body).empty() || glz::read_json(direct, body) || jumper::write_json(ours) != jumper::write_json(direct)) return 1;
    std::string out;
    std::printf("%zu bytes, microseconds per call\n", body.size());
    std::printf("read   ours %6.2f   Glaze itself %6.2f\n", microseconds([&] { sum += jumper::read_json(ours, body).size(); }),
                microseconds([&] { sum += static_cast<std::size_t>(bool(glz::read_json(direct, body))); }));
    std::printf("write  ours %6.2f   Glaze itself %6.2f\n", microseconds([&] { sum += jumper::write_json(ours).size(); }),
                microseconds([&] { sum += glz::write_json(direct).value_or("").size(); }));
    return sum == 0;
}
