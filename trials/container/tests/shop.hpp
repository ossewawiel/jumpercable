// Domain classes. They do not know the framework, and they build without its include path (P-02).
#pragma once
#include <stdexcept>
#include <string>
#include <vector>

namespace shop {

inline std::vector<std::string> events;  // What was built and destroyed, in order
struct Seen {
    std::string name;
    explicit Seen(std::string n) : name(std::move(n)) { events.push_back("+" + name); }
    ~Seen() { events.push_back("-" + name); }
    Seen(const Seen&) = delete;
    Seen& operator=(const Seen&) = delete;
};

struct Clock { Seen seen{"Clock"}; };
struct Named { virtual ~Named() = default; int first = 1; };
struct Store { virtual ~Store() = default; virtual std::string kind() const = 0; int shelves = 2; };

struct SqlStore : Named, Store {  // Store is the second base, so its address differs
    explicit SqlStore(Clock& c) : clock(c) {}
    std::string kind() const override { return "sql"; }
    Clock& clock;
    Seen seen{"SqlStore"};
};
struct MemoryStore : Named, Store {
    std::string kind() const override { return "memory"; }
    Seen seen{"MemoryStore"};
};
struct Orders {
    Orders(Store& s, const Clock& c) : store(s), clock(c) { events.push_back(s.shelves == 2 ? "Orders uses " + s.kind() : "the store is at a wrong address"); }
    Store& store;
    const Clock& clock;
    Seen seen{"Orders"};
};
struct Copier {
    Copier(Store& from, Store& to) { events.push_back("copy " + from.kind() + " to " + to.kind()); }
};
struct Broken {
    explicit Broken(Orders&) { throw std::runtime_error("the disk is full"); }
};

}  // namespace shop
