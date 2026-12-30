#include "engine.hpp"

#include <unordered_map>
#include <utility>

namespace jumper {
namespace detail {

struct scope_state {
    explicit scope_state(loops_state& loops) : engine(loops) {}
    loops_state& engine;
    std::mutex mutex;
    std::condition_variable changed;
    std::stop_source stop;
    bool closed = false; // The tasks were asked to end. No new task starts.
    struct one {
        explicit one(Task<> made) : task(std::move(made)) {}
        Task<> task;
        std::stop_source stop; // Its own, below the scope's: a context that somebody kept is over when this task ends.
        std::optional<std::stop_callback<stop_all>> link;
        std::shared_ptr<work_name> work = std::make_shared<work_name>();
    };
    std::unordered_map<task_base*, std::unique_ptr<one>> tasks;
    std::size_t running = 0;

    static void child_ended(task_base& child, void* owner) noexcept {
        scope_state& scope = *static_cast<scope_state*>(owner);
        const std::exception_ptr failed = static_cast<task_promise<void>&>(child).failure;
        std::unique_ptr<one> gone;
        {
            const std::lock_guard lock(scope.mutex);
            const auto found = scope.tasks.find(&child);
            gone = std::move(found->second);
            scope.tasks.erase(found);
        }
        if (failed && !is_cancelled(failed)) {
            const std::lock_guard look(gone->work->mutex);
            log_failure(scope.engine.log, failed, gone->work->name);
        }
        gone->link.reset();
        ask_to_stop(gone->stop); // A context that somebody kept is over now.
        gone.reset();            // The task is destroyed here, with what it held. Only then does the scope count it as ended.
        const std::lock_guard lock(scope.mutex);
        --scope.running;
        scope.changed.notify_all(); // Under the lock: the scope is gone as soon as its destructor sees no task.
    }
};

namespace {
bool start_on(scope_state& scope, Task<> task, loop& home) {
    task_base& child = task.promise();
    auto mine = std::make_unique<scope_state::one>(std::move(task));
    auto made = std::make_shared<context_state>(); // Nobody asks, no trace, no time limit: the work is the scope's own.
    made->stop = mine->stop.get_token();
    made->scope = &scope;
    made->work = mine->work;
    child.context = Context(std::move(made));
    child.own_context = true;
    child.ended = &scope_state::child_ended;
    child.owner = &scope;
    child.home = &home;
    {
        const std::lock_guard lock(scope.mutex);
        if (scope.closed) return false; // The task is destroyed without a step: nothing runs after the stop.
        mine->link.emplace(scope.stop.get_token(), stop_all{mine->stop});
        scope.tasks.emplace(&child, std::move(mine));
        ++scope.running;
    }
    home.post(child);
    return true;
}

// jumper::TaskScope has no way in for the other modules of the library, as jumper::EventLoops has with `state()`.
// See thin-slice.md, header faults.
scope_state& through_the_door(const TaskScope& scope);
template <auto Member> struct scope_door {
    friend scope_state& through_the_door(const TaskScope& scope) { return *(scope.*Member); }
};
} // namespace

} // namespace detail

template struct detail::scope_door<&TaskScope::state_>;
bool detail::start_in(TaskScope& scope, Task<> task, loop& home) { return start_on(through_the_door(scope), std::move(task), home); }

TaskScope::TaskScope(EventLoops& loops) : state_(nullptr) {
    detail::refuse_to_wait("a new jumper::TaskScope"); // Its destructor waits for the tasks, so it does not live where waiting is refused.
    state_ = new detail::scope_state(loops.state());
}

bool TaskScope::start(Task<> task) { return detail::start_on(*state_, std::move(task), state_->engine.pick()); }

void TaskScope::stop(std::chrono::milliseconds grace) {
    detail::refuse_to_wait("TaskScope::stop");
    if (const Context mine = Context::current(); mine.state() && mine.state()->scope == state_)
        throw detail::failure_of(codes::pool_waits_for_itself, "TaskScope::stop in work of this scope would wait for its own caller.",
                                 {{"call", "TaskScope::stop", {}}, {"work", mine.name(), {}}});
    {
        std::unique_lock lock(state_->mutex);
        if (grace > std::chrono::milliseconds::zero() && !state_->closed) state_->changed.wait_for(lock, grace, [this] { return state_->running == 0; });
        state_->closed = true;
    }
    detail::ask_to_stop(state_->stop);
    std::unique_lock lock(state_->mutex);
    state_->changed.wait(lock, [this] { return state_->running == 0; }); // No limit of its own: see the header.
}

TaskScope::~TaskScope() {
    {
        const std::lock_guard lock(state_->mutex);
        state_->closed = true;
        if (state_->running != 0) {
            std::string names;
            for (const auto& [task, one] : state_->tasks) {
                const std::lock_guard look(one->work->mutex);
                if (!one->work->name.empty()) names += (names.empty() ? "" : ", ") + one->work->name;
            }
            state_->engine.log.warn("{code}: a TaskScope was destroyed while {tasks} of its tasks still ran {work}", codes::scope_not_stopped.text(), state_->running, names);
        }
    }
    detail::ask_to_stop(state_->stop);
    {
        std::unique_lock lock(state_->mutex);
        state_->changed.wait(lock, [this] { return state_->running == 0; });
    }
    delete state_;
}

} // namespace jumper
