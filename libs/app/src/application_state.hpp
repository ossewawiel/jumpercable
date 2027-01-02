// What an application is made from. For the library's own sources only.
#pragma once

#include "base/src/clock_state.hpp"
#include "container/src/rows.hpp"
#include "log/src/logs_state.hpp"

#include <jumper/app/app.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace jumper::detail {

struct stop_settings {
    std::chrono::milliseconds timeout{8000};
    std::chrono::milliseconds delay{0};
};
constexpr auto describe(type<stop_settings>) {
    using namespace std::chrono_literals;
    return fields(field<&stop_settings::timeout>("The time for all stop functions together.", at_least(1ms)),
                  field<&stop_settings::delay>("How long the application still works after it has said \"not ready\".", at_least(0ms)));
}

struct application_state {
    explicit application_state(Config with);

    Config config;
    std::vector<listed> list;
    logs_state logs;
    Logs logs_component{logs};
    Logger& log; // jumper.app
    Events events{*this};
    Availability availability{*this};
    clock_state clock;
    Clock clock_component{clock};

    std::atomic<Liveness> liveness{Liveness::correct};
    std::atomic<Readiness> readiness{Readiness::refusing_traffic};

    // ---- The life of the application. `mutex` guards `phase`, `acting` and `outcome`.
    enum class life : unsigned char { idle, starting, running, stopping, incomplete };
    mutable std::mutex mutex;
    std::condition_variable changed;
    life phase = life::idle;
    std::thread::id acting{};             // The thread that starts or stops the application.
    std::thread::id stop_function{};      // The thread on which a stop function runs.
    std::shared_ptr<const Error> outcome; // Of an incomplete stop.

    // ---- One run. Only the thread that starts or stops touches it, but for the listeners.
    rows wired;
    plan order;
    stop_settings stopping;
    std::vector<void*> objects; // One for each row. Null: not built, or destroyed.
    std::vector<bool> started;  // Its start functions have all returned.
    std::vector<std::vector<all_items>> lists; // What an `All` of the row points at.
    std::vector<std::unique_ptr<std::vector<void*>>> list_items;
    collected_objects collected;

    struct listener {
        type_id event;
        std::size_t row;
        kept_call call;
    };
    std::mutex listening;
    std::condition_variable listened;
    bool delivers = false;
    std::vector<listener> listeners;
    std::vector<std::size_t> inside; // The rows whose listeners run right now.

    void wire(); // Fills `wired` and `order`. Every fault of the settings is in `order.faults` too.
    void run(const plan::check& check, const std::vector<bool>& sound);
    bool holds(const condition_row& condition) const;
    void build(std::size_t row);
    void* built_in(type_id type, const rows::item& wanted_by);
    void publish(type_id type, const void* event);
    template <class E> void publish(const E& event) { publish(&identity<E>, &event); }

    // Stops what runs and destroys what was built. It gives the faults of what did not stop in time.
    std::vector<Fault> take_down(bool only_started);
    void destroy(const std::vector<bool>& kept);
    void set_life(life next, std::shared_ptr<const Error> with = nullptr);
};

std::shared_ptr<const Error> incomplete_stop(std::vector<Fault> faults);
// What must not be destroyed any more lives until the process ends.
void keep_for_good(std::unique_ptr<application_state> state);

} // namespace jumper::detail
