// The health of the application, as a platform asks it. For the library's own sources only.
//
// How it works:
//   - Each check has one `watched`: its last answer, and the run that is on its way. Whoever asks takes the answer when
//     it is young enough, joins the run, or starts one.
//   - A run is a task of this component, and the check itself runs on a thread of the plain pool. A caller waits for
//     the run or for its limit, whichever comes first. So a check that never returns holds up its own thread, and nobody.
#pragma once

#include "settings.hpp"

#include "container/src/rows.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/http/http.hpp>
#include <jumper/log/log.hpp>
#include <jumper/ops/ops.hpp>

#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace jumper::detail {

struct every_health_setting { // One need in place of five.
    const exposure_settings& exposure;
    const health_settings& health;
    const check_settings& checks;
    const other_port& other;
};

class health_board {
public:
    health_board(const every_health_setting& settings, All<HealthCheck> checks, const collected_objects& objects, const Availability& state, EventLoops& loops, Logs& logs);
    void start(); // Throws what is wrong with the checks, and with the names of checks in the settings.
    void stop() { work_.stop(); }

    // The handlers. None waits for a pool, and only a check does.
    Task<Response> all();
    Task<Response> liveness();
    Task<Response> readiness();
    Task<Response> one(std::string name);

private:
    using clock = std::chrono::steady_clock;
    struct answer {
        Health health = Health::down();
        std::string error; // Of a run that gave no answer: a code, or one of the three words.
    };
    struct flight {
        clock::time_point began;
        answer result; // Written before `ended`.
        Completion<> ended;
    };
    struct watched {
        HealthCheck* check;
        std::string name;
        bool counts_for_readiness = false;
        std::mutex mutex; // Guards what follows.
        std::shared_ptr<flight> on_its_way;
        std::optional<answer> last;
        clock::time_point last_at;
        bool was_up = true;
    };
    struct part { // Of an answer.
        std::string name;
        answer is;
    };
    Task<answer> ask(watched& of);
    Task<> fly(watched& of, std::shared_ptr<flight> run);
    void land(watched& of, flight& run, answer got, bool is_new, const std::string& said) noexcept;
    Task<std::vector<part>> ask_all(bool only_readiness);
    Response whole(std::vector<part> parts, bool with_groups) const;
    answer live() const, ready() const;

    const every_health_setting settings_;
    const collected_objects& objects_;
    const Availability& state_;
    Logger& log_;
    std::vector<std::unique_ptr<watched>> checks_;
    TaskScope work_;
};

} // namespace jumper::detail
