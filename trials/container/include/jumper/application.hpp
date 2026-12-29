// What main includes: checks the list, builds the components, and takes them down again.
#pragma once
#include <initializer_list>
#include <jumper/registry.hpp>
#include <stdexcept>
#include <string>

namespace jumper {

using Module = void (*)(Registry&);

struct StartError : std::runtime_error { using std::runtime_error::runtime_error; };

class Application {
public:
    explicit Application(std::initializer_list<Module> modules);
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    std::string faults() const;  // Every fault as text. Empty when the list is good
    std::string graph() const;   // JSON. Builds nothing
    void start();                // Builds everything, or throws StartError and leaves nothing behind
    void stop() noexcept;        // Last built, first destroyed

private:
    struct Parts;
    Parts* parts_;
};

int run_modules(int argc, char** argv, std::initializer_list<Module> modules);

// main returns this. "graph" as the first argument prints the graph, and "check" only reports faults. Neither builds a component.
template <class... M> int run(int argc, char** argv, M... modules) {
    constexpr bool fits = (std::is_convertible_v<M, Module> && ...);
    static_assert(fits, "after argc and argv, list your modules. A module is a function: void orders(jumper::Registry& app)");
    if constexpr (fits) return run_modules(argc, argv, {modules...});
    else return 2;
}

}  // namespace jumper
