// Trial 6. The smallest application behind the real `jumper/container/container.hpp`: it keeps the rows that a module
// writes, builds the components in the order of their needs, and stops them as D-43 says. Not the library.
#include "trial/app.hpp"

#include <algorithm>
#include <future>
#include <map>
#include <set>
#include <thread>

namespace jumper::detail {

struct rows {
    struct item {
        component_row row;
        std::size_t starter; // The starter that wrote the row, or `no_starter`.
        std::vector<std::pair<type_id, void* (*)(void*) noexcept>> gives;
        std::vector<kept_call> starts;
        std::vector<std::pair<kept_call, std::chrono::milliseconds>> stops;
        std::vector<std::pair<type_id, kept_call>> listeners;
    };
    std::vector<item> items;
};

std::size_t writer::component(const component_row& row) {
    list_->items.push_back({row, starter_, {}, {}, {}, {}});
    return list_->items.size() - 1;
}
std::size_t writer::settings(const settings_row&) { throw std::logic_error("the trial has no settings"); }
void writer::gives(std::size_t row, type_id interface_type, void* (*cast)(void* object) noexcept) { list_->items[row].gives.emplace_back(interface_type, cast); }
void writer::tag(std::size_t, type_id) {}
void writer::default_for(std::size_t, type_id) {}
void writer::when(std::size_t, const condition_row&) {}
void writer::phase(std::size_t, Phase) {} // The order of the needs is enough here: the engine is built first and stopped last.
void writer::on_start(std::size_t row, const kept_call& step) { list_->items[row].starts.push_back(step); }
void writer::on_stop(std::size_t row, const kept_call& step, std::chrono::milliseconds limit) { list_->items[row].stops.emplace_back(step, limit); }
void writer::listens(std::size_t row, type_id event, const kept_call& listener) { list_->items[row].listeners.emplace_back(event, listener); }
void writer::order(const char*, const char*) {}

} // namespace jumper::detail

namespace trial {

namespace {
std::mutex notes_mutex;
std::vector<std::string> all_notes;
} // namespace
void note(std::string line) {
    const std::lock_guard lock(notes_mutex);
    all_notes.push_back(std::move(line));
}
std::vector<std::string> notes() {
    const std::lock_guard lock(notes_mutex);
    return all_notes;
}
bool noted(const std::string& words) {
    const std::lock_guard lock(notes_mutex);
    return std::any_of(all_notes.begin(), all_notes.end(), [&](const std::string& line) { return line.find(words) != std::string::npos; });
}

void Events::open(std::function<void(jumper::detail::type_id, const void*)> to) {
    const std::lock_guard lock(mutex_);
    to_ = std::move(to);
}
void Events::close() {
    const std::lock_guard lock(mutex_);
    to_ = nullptr;
}
void Events::deliver(jumper::detail::type_id type, const void* event) {
    const std::lock_guard lock(mutex_); // A listener that is still running holds `close` back.
    if (to_) to_(type, event);
}

struct App::State {
    using type_id = jumper::detail::type_id;
    Options options;
    Events events;
    std::shared_ptr<jumper::Clock> clock = real_clock();
    jumper::detail::rows rows;
    std::map<type_id, void*> given; // Replaced by the test, or built in.
    std::vector<void*> objects;     // One for each row. Null: not built, or destroyed.
    std::vector<std::vector<std::size_t>> needs;
    std::vector<std::size_t> order; // The rows, as they were built.
    std::set<std::size_t> kept;
    std::vector<std::thread> left_behind;
    bool started = false;

    std::string name_of(std::size_t row) const { return std::string(rows.items[row].row.self->name); }
    // Where a needed type comes from: a given object, or a row.
    void* look_up(type_id type, std::size_t* row) {
        if (const auto at = given.find(type); at != given.end()) return at->second;
        for (std::size_t one = 0; one < rows.items.size(); ++one) {
            if (rows.items[one].row.self == type) return build(one), *row = one, objects[one];
            for (const auto& [gives, cast] : rows.items[one].gives)
                if (gives == type) return build(one), *row = one, cast(objects[one]);
        }
        throw std::logic_error("the trial found no component for a needed type");
    }
    void build(std::size_t row) {
        if (objects[row] != nullptr) return;
        const jumper::detail::component_row& made = rows.items[row].row;
        std::vector<void*> found;
        for (std::size_t at = 0; at < made.need_count; ++at) {
            std::size_t from = rows.items.size();
            found.push_back(look_up(made.needs[at].type, &from));
            if (from != rows.items.size()) needs[row].push_back(from);
        }
        objects[row] = made.make(found.data());
        order.push_back(row);
    }
    void keep(std::size_t row, const std::string& why, std::vector<Kept>& report) {
        if (!kept.insert(row).second) return;
        report.push_back({name_of(row), why});
        for (const std::size_t needed : needs[row]) keep(needed, "needed by " + name_of(row), report); // The stuck function may still use it.
    }
};

App::App(std::initializer_list<jumper::detail::listed> parts, Options options) : state_(std::make_unique<State>()) {
    state_->options = options;
    std::size_t starter = 0;
    for (const jumper::detail::listed& part : parts) {
        if (part.module != nullptr) {
            jumper::Registry registry(state_->rows);
            part.module(registry);
        } else {
            jumper::StarterRegistry registry(state_->rows, starter++);
            part.parts(registry);
        }
    }
    state_->given[&jumper::detail::identity<Options>] = &state_->options;
    state_->given[&jumper::detail::identity<Events>] = &state_->events;
    state_->given[&jumper::detail::identity<jumper::Clock>] = state_->clock.get();
}

App::~App() {
    if (state_->started) stop();
}

void App::replace_with(jumper::detail::type_id type, void* object) { state_->given[type] = object; }

void* App::find(jumper::detail::type_id type) {
    std::size_t row = 0;
    return state_->look_up(type, &row);
}

void App::start() {
    State& all = *state_;
    all.objects.assign(all.rows.items.size(), nullptr);
    all.needs.assign(all.rows.items.size(), {});
    all.started = true;
    for (std::size_t row = 0; row < all.rows.items.size(); ++row) all.build(row);
    all.events.open([&all](jumper::detail::type_id type, const void* event) {
        for (const std::size_t row : all.order)
            for (const auto& [wanted, listener] : all.rows.items[row].listeners)
                if (wanted == type) listener.run(all.objects[row], listener.bytes, event);
    });
    for (const std::size_t row : all.order)
        for (const jumper::detail::kept_call& step : all.rows.items[row].starts) step.run(all.objects[row], step.bytes, nullptr);
}

std::vector<Kept> App::stop() {
    State& all = *state_;
    std::vector<Kept> report;
    if (!all.started) return report;
    all.started = false;
    const auto ends = std::chrono::steady_clock::now() + all.options.stop_timeout;
    for (auto at = all.order.rbegin(); at != all.order.rend(); ++at) {
        const std::size_t row = *at;
        if (all.kept.contains(row)) continue; // Something that is stuck may still use it: no stop call.
        for (const auto& [step, own_limit] : all.rows.items[row].stops) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(ends - std::chrono::steady_clock::now());
            if (left <= std::chrono::milliseconds::zero()) {
                all.keep(row, "not called", report);
                break;
            }
            // The time that this function has: its own limit, or what is left of the whole stop when that is less.
            const std::chrono::milliseconds limit = own_limit > std::chrono::milliseconds::zero() ? std::min(own_limit, left) : left;
            auto returned = std::make_shared<std::promise<void>>();
            std::future<void> waits = returned->get_future();
            // On a thread of its own, so that the stop goes on when the function does not return.
            std::thread runs([step, object = all.objects[row], limit, returned, name = all.name_of(row)] {
                try {
                    step.run(object, step.bytes, &limit);
                } catch (const std::exception& failure) { note("a stop function of " + name + " threw: " + failure.what()); }
                returned->set_value();
            });
            if (waits.wait_for(limit) == std::future_status::ready) {
                runs.join();
                continue;
            }
            note("JUMPER-APP-0003 stuck=" + all.name_of(row));
            all.left_behind.push_back(std::move(runs));
            all.keep(row, "stuck", report);
            break;
        }
    }
    all.events.close(); // After the last stop function, nothing is delivered.
    for (auto at = all.order.rbegin(); at != all.order.rend(); ++at) {
        if (all.kept.contains(*at)) continue;
        all.rows.items[*at].row.destroy(all.objects[*at]);
        all.objects[*at] = nullptr;
    }
    return report;
}

void App::release_kept() {
    State& all = *state_;
    for (std::thread& runs : all.left_behind) runs.join();
    all.left_behind.clear();
    for (auto at = all.order.rbegin(); at != all.order.rend(); ++at) {
        if (!all.kept.contains(*at)) continue;
        all.rows.items[*at].row.destroy(all.objects[*at]);
        all.objects[*at] = nullptr;
    }
    all.kept.clear();
}

} // namespace trial
