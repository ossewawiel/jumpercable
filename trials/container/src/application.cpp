// The registry's own storage, and the life of the components.
#include <jumper/application.hpp>
#include <algorithm>
#include <cstdio>
#include <format>
#include <print>
#include "graph.hpp"

namespace jumper {

Registry::Registry() : nodes_(new Nodes) {}
Registry::~Registry() { delete nodes_; }

std::size_t Registry::record(const detail::component& c) {
    nodes_->all.push_back({c, {c.needs, c.needs + c.count}, {{c.self, [](void* p) { return p; }}}, nullptr, name_of(c.self.id)});
    nodes_->all.back().made.needs = nullptr;  // It pointed into the caller's frame.
    return nodes_->all.size() - 1;
}
void Registry::provide(std::size_t index, detail::type_ref what, void* (*cast)(void*)) {
    auto& as = nodes_->all[index].as;
    if (std::ranges::none_of(as, [&](const Provided& p) { return p.what.id == what.id; })) as.push_back({what, cast});
}
void Registry::mark(std::size_t index, detail::type_id tag) { nodes_->all[index].tag = tag; }

struct Application::Parts {
    Registry registry;
    Graph graph;
    std::vector<void*> objects;       // One for each node of the graph
    std::vector<std::size_t> built;
};

Application::Application(std::initializer_list<Module> modules) : parts_(new Parts) {
    try {
        for (Module add : modules) add(parts_->registry);
        parts_->graph = analyse(parts_->registry.nodes());
    } catch (...) {
        delete parts_;
        throw;
    }
}
Application::~Application() {
    stop();
    delete parts_;
}

std::string Application::faults() const { return as_text(parts_->graph); }
std::string Application::graph() const { return as_json(parts_->graph); }

void Application::start() {
    auto& [registry, graph, objects, built] = *parts_;
    if (!built.empty()) throw StartError("the application is already running");
    if (!graph.faults.empty()) throw StartError(faults());
    objects.assign(graph.nodes.size(), nullptr);
    built.reserve(graph.order.size());
    const auto failed = [&](std::size_t i, std::string_view why) {
        stop();
        return StartError(std::format("{} did not start: {}\n     {}\n", graph.nodes[i]->name, why, place_of(*graph.nodes[i])));
    };
    for (auto i : graph.order) {
        std::vector<void*> needs;
        for (const Source& s : graph.sources[i]) needs.push_back(graph.nodes[s.node]->as[s.as].cast(objects[s.node]));
        try {
            objects[i] = graph.nodes[i]->made.make(needs.data());
        } catch (const std::exception& e) {
            throw failed(i, e.what());
        } catch (...) {
            throw failed(i, "it threw something that is not a std::exception");
        }
        built.push_back(i);
    }
}

void Application::stop() noexcept {
    for (auto& built = parts_->built; !built.empty(); built.pop_back())
        parts_->graph.nodes[built.back()]->made.destroy(parts_->objects[built.back()]);
}

int run_modules(int argc, char** argv, std::initializer_list<Module> modules) try {
    const std::string_view command = argc > 1 ? argv[1] : "";
    Application app(modules);
    if (command == "graph") {
        std::print("{}", app.graph());
        return app.faults().empty() ? 0 : 1;
    }
    if (command == "check") {
        std::print(stderr, "{}", app.faults());
        return app.faults().empty() ? 0 : 1;
    }
    app.start();
    return 0;  // The trial has nothing to serve, so it stops here.
} catch (const std::exception& e) {
    std::print(stderr, "{}", e.what());
    return 1;
}

}  // namespace jumper
