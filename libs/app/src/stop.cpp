// The stop of D-43: readiness off, the delay, the stop functions phase by phase under one time limit, and then the
// destructors. What is stuck is left behind, with everything that it needs.
#include "application_state.hpp"

#include <algorithm>
#include <functional>
#include <future>

namespace jumper {
namespace detail {
namespace {

// Runs one stop function on a thread of its own. The thread may outlive the call, so it holds what it uses.
class stop_call {
public:
    stop_call(application_state& all, std::size_t row, const kept_call& step, std::chrono::milliseconds limit) {
        auto done = std::make_shared<std::promise<void>>();
        ended_ = done->get_future();
        thread_ = std::thread([&all, row, step, limit, done] {
            {
                const std::lock_guard lock(all.mutex);
                all.stop_function = std::this_thread::get_id();
            }
            const std::string name = name_of(all.wired.items[row]);
            try {
                step.run(all.objects[row], step.bytes, &limit);
            } catch (const std::exception& failure) { all.log.error("a stop function of {component} failed: {}", name, failure); } catch (...) {
                all.log.error("a stop function of {component} failed", name);
            }
            {
                // The system gives this id to another thread. A stuck function ends late, when the next one may have set its own.
                const std::lock_guard lock(all.mutex);
                if (all.stop_function == std::this_thread::get_id()) all.stop_function = {};
            }
            done->set_value();
        });
    }
    bool wait(std::chrono::milliseconds limit) {
        if (ended_.wait_for(limit) != std::future_status::ready) {
            thread_.detach();
            return false;
        }
        thread_.join();
        return true;
    }

private:
    std::future<void> ended_;
    std::thread thread_;
};

} // namespace

std::vector<Fault> application_state::take_down(bool only_started) {
    using namespace std::chrono;
    std::vector<Fault> faults;
    std::vector<bool> kept(wired.items.size(), false);
    // The component, and everything that it needs, directly or through others.
    const std::function<void(std::size_t, Fault&)> keep = [&](std::size_t row, Fault& fault) {
        kept[row] = true;
        for (const plan::source& source : order.needs[row]) {
            for (const auto& [other, cast] : source.from) {
                if (kept[other] || objects[other] == nullptr) continue;
                fault.details.push_back({"kept", name_of(wired.items[other]), place_of(wired.items[other].at)});
                keep(other, fault);
            }
        }
    };
    const auto give_up = [&](std::size_t row, const char* fact, const std::string& why) {
        const std::string name = name_of(wired.items[row]), where = place_of(wired.items[row].at);
        Fault fault{codes::stop_incomplete, name + " " + why, {}, where, {{fact, name, where}}};
        keep(row, fault);
        faults.push_back(std::move(fault));
    };

    const auto ends = steady_clock::now() + stopping.timeout;
    const auto left = [&] { return duration_cast<milliseconds>(ends - steady_clock::now()); };
    for (auto at = order.start_order.rbegin(); at != order.start_order.rend(); ++at) {
        const std::size_t row = *at;
        const rows::item& item = wired.items[row];
        if (kept[row] || item.stops.empty() || row >= objects.size() || objects[row] == nullptr) continue;
        if (only_started && !started[row] && !item.starts.empty()) continue;
        for (const auto& [step, own_limit] : item.stops) {
            const milliseconds rest = left();
            if (rest <= milliseconds::zero()) {
                give_up(row, "not_called", "was not asked to stop: the time of the whole stop was over.");
                break;
            }
            const milliseconds limit = own_limit > milliseconds::zero() ? std::min(own_limit, rest) : rest;
            if (stop_call(*this, row, step, limit).wait(limit)) continue;
            give_up(row, "stuck", "did not stop in time: a stop function still runs.");
            break;
        }
    }
    {
        const std::lock_guard lock(mutex);
        stop_function = {};
    }
    {
        std::unique_lock lock(listening);
        delivers = false; // After the last stop function, nothing is delivered.
        listened.wait_until(lock, ends, [this] { return inside.empty(); });
        const std::vector<std::size_t> stuck = inside;
        lock.unlock();
        for (const std::size_t row : stuck)
            if (!kept[row]) give_up(row, "stuck", "did not stop in time: a listener still runs.");
    }
    destroy(kept);
    return faults;
}

void application_state::destroy(const std::vector<bool>& kept) {
    const auto end_of = [&](std::size_t row) {
        if (objects[row] == nullptr || (!kept.empty() && kept[row])) return;
        wired.items[row].destroy(std::exchange(objects[row], nullptr));
    };
    for (auto at = order.build_order.rbegin(); at != order.build_order.rend(); ++at) end_of(*at);
    for (std::size_t row = 0; row < objects.size(); ++row) end_of(row); // Settings of a plan that never became an order.
    const bool keeps = std::ranges::contains(kept, true);
    if (keeps) return;
    const std::lock_guard lock(listening);
    listeners.clear();
    list_items.clear();
    collected = {};
}

} // namespace detail

void Application::stop() {
    using life = detail::application_state::life;
    detail::application_state& all = *state_;
    {
        std::unique_lock lock(all.mutex);
        const std::thread::id me = std::this_thread::get_id();
        if (me == all.acting || me == all.stop_function) return; // It cannot wait for itself.
        all.changed.wait(lock, [&] { return all.phase != life::starting && all.phase != life::stopping; });
        if (all.phase == life::incomplete) throw Error(*all.outcome);
        if (all.phase == life::idle) return;
        all.phase = life::stopping;
        all.acting = me;
    }
    all.readiness = Readiness::refusing_traffic;
    try {
        all.publish(ReadinessChanged{Readiness::refusing_traffic});
    } catch (const std::exception& failure) { all.log.error("a listener of ReadinessChanged failed: {}", failure); } catch (...) {
        all.log.error("a listener of ReadinessChanged failed");
    }
    std::this_thread::sleep_for(all.stopping.delay);
    std::vector<Fault> faults = all.take_down(false);
    if (faults.empty()) {
        all.log.info("stopped");
        all.set_life(life::idle);
        return;
    }
    const auto outcome = detail::incomplete_stop(std::move(faults));
    all.set_life(life::incomplete, outcome);
    throw Error(*outcome);
}

} // namespace jumper
