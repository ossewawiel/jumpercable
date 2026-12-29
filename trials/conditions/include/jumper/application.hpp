// What main includes.
#pragma once
#include <jumper/starter.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace jumper {

struct Listed {  // One entry of the list in main
    Listed(Module m) : module(m) {}
    Listed(const Starter& s) : describe(s.describe), name(s.name), at(s.at) {}
    Module module = nullptr;
    void (*describe)(Parts&) = nullptr;
    const char* name = nullptr;
    std::source_location at;
};
using Properties = std::map<std::string, std::string, std::less<>>;

struct Decision;

class Application {
public:
    Application(const std::vector<Listed>& list, Properties properties);
    ~Application();
    std::string conditions() const;  // JSON: each starter and component, used or not, and why
    std::string faults() const;      // As text. Empty when there is nothing wrong
    const Decision& decision() const { return *decision_; }
private:
    std::unique_ptr<Decision> decision_;
};

int run_list(int argc, char** argv, const std::vector<Listed>& list);

// "conditions" as the first argument prints the report, "check" prints only the faults. "--key=value" sets a property.
template <class... L> int run(int argc, char** argv, const L&... list) {
    constexpr bool fits = (std::is_constructible_v<Listed, const L&> && ...);
    static_assert(fits, "after argc and argv, list your starters and modules. A module is a function: void orders(jumper::Registry& app)");
    if constexpr (fits) return run_list(argc, argv, {Listed(list)...});
    else return 2;
}

}  // namespace jumper
