#include "application_state.hpp"

#include "base/src/fields.hpp"
#include "config/src/settings.hpp"

#include <algorithm>

namespace jumper {
namespace detail {

application_state::application_state(Config with)
    : config(std::move(with)), logs(&write_to_standard_output, [this](std::string_view name) -> std::optional<Level> {
          const setting* const found = state_of(config).find(plain_key("logging.level." + std::string(name)));
          return found == nullptr ? std::nullopt : read_level(found->value);
      }),
      log(logs.logger("jumper.app")) {}

void application_state::set_life(life next, std::shared_ptr<const Error> with) {
    const std::lock_guard lock(mutex);
    phase = next;
    acting = {};
    if (with) outcome = std::move(with);
    changed.notify_all();
}

void application_state::publish(type_id type, const void* event) {
    for (std::size_t at = 0;; ++at) { // The list grows while the application is built, so each step looks at it anew.
        listener next{};
        {
            const std::lock_guard lock(listening);
            while (delivers && at < listeners.size() && listeners[at].event != type) ++at;
            if (!delivers || at >= listeners.size()) return;
            next = listeners[at];
            inside.push_back(next.row);
        }
        const auto leave = [&] {
            const std::lock_guard lock(listening);
            inside.erase(std::find(inside.begin(), inside.end(), next.row));
            listened.notify_all();
        };
        try {
            next.call.run(objects[next.row], next.call.bytes, event);
        } catch (...) {
            leave();
            throw;
        }
        leave();
    }
}

std::shared_ptr<const Error> incomplete_stop(std::vector<Fault> faults) {
    return std::make_shared<const Error>(codes::stop_incomplete, "the application did not stop in time.", std::move(faults));
}

void keep_for_good(std::unique_ptr<application_state> state) {
    // The list itself is never destroyed: a thread that is stuck may still use what is in it.
    static std::mutex& mutex = *new std::mutex;
    static auto& kept = *new std::vector<std::unique_ptr<application_state>>;
    const std::lock_guard lock(mutex);
    kept.push_back(std::move(state));
}

} // namespace detail

Liveness Availability::liveness() const noexcept { return state_->liveness.load(); }
Readiness Availability::readiness() const noexcept { return state_->readiness.load(); }
void Availability::broken(std::string_view reason) noexcept {
    Liveness was = Liveness::correct;
    if (!state_->liveness.compare_exchange_strong(was, Liveness::broken)) return;
    state_->log.error("the application is broken: {}", reason);
    try {
        state_->publish(LivenessChanged{Liveness::broken});
    } catch (const std::exception& failure) { state_->log.error("a listener of LivenessChanged failed: {}", failure); } catch (...) {
        state_->log.error("a listener of LivenessChanged failed");
    }
}

void Events::send(detail::type_id type, const void* event) { state_->publish(type, event); }

Application::Application(Config config, std::vector<detail::listed> list) : state_(std::make_unique<detail::application_state>(std::move(config))) {
    state_->list = std::move(list);
}
Application::~Application() {
    try {
        stop();
    } catch (const std::exception& failure) {
        state_->log.error("{}", failure);
        for (const Fault& fault : static_cast<const Error&>(failure).faults()) state_->log.error("{}", fault.reason);
        detail::keep_for_good(std::move(state_));
    }
}

bool Application::running() const noexcept {
    const std::lock_guard lock(state_->mutex);
    return state_->phase == detail::application_state::life::running;
}

std::vector<Fault> Application::check() const {
    detail::application_state look(state_->config); // A look of its own, so that a check never disturbs what runs.
    look.list = state_->list;
    look.wire();
    look.destroy({}); // The settings that were bound for the check.
    return std::move(look.order.faults);
}

void* Application::find(detail::type_id type, detail::type_id tag) {
    detail::application_state& all = *state_;
    const std::lock_guard lock(all.mutex);
    std::vector<void*> found;
    if (all.phase == detail::application_state::life::running) {
        if (tag == nullptr && type != &detail::identity<Logger>)
            if (void* const known = all.built_in(type, {})) return known;
        for (std::size_t row = 0; row < all.objects.size(); ++row) {
            const detail::rows::item& item = all.wired.items[row];
            if (all.objects[row] == nullptr || (tag != nullptr && item.tag != tag)) continue;
            if (item.self == type) found.push_back(all.objects[row]);
            for (const auto& [given, cast] : item.gives)
                if (given == type) found.push_back(cast(all.objects[row]));
        }
    }
    if (found.size() == 1) return found.front();
    const std::string name(type->name);
    const char* const why = all.phase != detail::application_state::life::running ? ": the application does not run."
                            : found.empty()                                        ? ": no component gives one."
                                                                                   : ": more than one component gives one.";
    throw Error(codes::no_such_component, "component<" + name + ">()" + why);
}

} // namespace jumper
