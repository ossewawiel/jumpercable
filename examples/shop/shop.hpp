// The domain that the examples share. It includes no jumper header, and it builds without the jumper include path (P-02).
#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace shop {

struct Line {
    std::string sku;
    int quantity = 1;
};

struct Order {
    long long id = 0;
    std::string customer;
    std::vector<Line> lines;
};

// Settings are plain structs. The defaults are the "code defaults" of CFG-01.
struct RetrySettings {
    int attempts = 3;
    std::chrono::milliseconds pause{200};
};

struct OrderSettings {
    int max_lines = 100;
    std::chrono::seconds time_to_pay{30};
    std::string api_key;
    std::optional<std::string> region;
    std::vector<std::string> tags;
    std::uint64_t largest_upload = 10 * 1024 * 1024;
    RetrySettings retry;
    int cached_total = 0;
};

class Clock {
public:
    virtual ~Clock() = default;
    virtual std::chrono::system_clock::time_point now() const = 0;
};

class SystemClock : public Clock {
public:
    std::chrono::system_clock::time_point now() const override;
};

class Store {
public:
    virtual ~Store() = default;
    virtual void save(const Order& order) = 0;
    virtual std::optional<Order> find(long long id) = 0;
};

class SqlStore : public Store {
public:
    explicit SqlStore(Clock& clock);
    void save(const Order& order) override;
    std::optional<Order> find(long long id) override;
};

class MemoryStore : public Store {
public:
    void save(const Order& order) override;
    std::optional<Order> find(long long id) override;
    std::vector<Order> saved;
};

class Mailer {
public:
    virtual ~Mailer() = default;
    virtual void send(const std::string& to, const std::string& text) = 0;
};

class Orders {
public:
    Orders(Store& store, const OrderSettings& settings);
    long long place(const std::string& customer, std::vector<Line> lines);
    std::optional<Order> find(long long id);
};

} // namespace shop
