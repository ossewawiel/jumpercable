#include <jumper/engine.hpp>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace jumper {
class Pool {
public:
    static thread_local bool may_not_wait;
    Pool(unsigned threads, std::size_t limit, bool may_wait) : limit_(limit) {
        for (unsigned i = 0; i < threads; ++i) threads_.emplace_back([this, may_wait] { may_not_wait = !may_wait; run(); });
    }
    ~Pool() {
        {
            std::lock_guard lock(mutex_);
            closing_ = true;
        }
        changed_.notify_all();
    }
    bool submit(std::function<void()> job, const void* owner = nullptr) {
        {
            std::lock_guard lock(mutex_);
            if (jobs_.size() >= limit_) return false;
            jobs_.emplace_back(std::move(job), owner);
        }
        changed_.notify_one();
        return true;
    }

    void withdraw(const void* owner) { // Those that did not start yet.
        std::lock_guard lock(mutex_);
        std::erase_if(jobs_, [&](const auto& job) { return job.second == owner; });
    }

private:
    void run() {
        for (std::unique_lock lock(mutex_);;) {
            changed_.wait(lock, [&] { return closing_ || !jobs_.empty(); });
            if (jobs_.empty()) return;
            {
                auto job = std::move(jobs_.front().first);
                jobs_.pop_front();
                lock.unlock();
                job();
            }
            lock.lock();
        }
    }
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::pair<std::function<void()>, const void*>> jobs_;
    std::size_t limit_;
    bool closing_ = false;
    std::vector<std::jthread> threads_; // Last, so that they end before the queue does.
};

thread_local bool Pool::may_not_wait = false;

class Loop {
public:
    Loop(Pool& b, Pool& h) : blockers(b), handlers(h), thread_([this] { run(); }) {}
    ~Loop() {
        std::lock_guard lock(mutex_);
        closing_ = true;
        changed_.notify_one();
    }
    static Loop* here() noexcept;

    void post(detail::Promise& p) {
        std::lock_guard lock(mutex_);
        ready_.push_back(&p);
        changed_.notify_one(); // Under the lock: the loop may be gone right after it.
    }
    void next(detail::Promise& p) noexcept { next_ = &p; }
    void add(Sleep& s) {
        std::lock_guard lock(mutex_);
        sleeping_.emplace(s.until_, &s);
    }
    // Whoever takes the sleeper out of the list wakes it, so it wakes once.
    void wake(Sleep& s) {
        std::lock_guard lock(mutex_);
        if (sleeping_.erase({s.until_, &s}) == 0) return;
        ready_.push_back(s.task_);
        changed_.notify_one();
    }

    Pool& blockers;
    Pool& handlers;
    // For the watch. The step is odd while the loop runs somebody's code.
    std::atomic<std::uint64_t> step = 0;
    std::atomic<const std::string*> route = nullptr;

private:
    void run();
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<detail::Promise*> ready_;
    std::set<std::pair<Clock::time_point, Sleep*>> sleeping_;
    bool closing_ = false;
    detail::Promise* next_ = nullptr; // Touched by the loop's own thread only.
    std::jthread thread_;
};

namespace {
thread_local Loop* this_loop = nullptr;
}
#if defined(_MSC_VER)
__declspec(noinline)
#else
[[gnu::noinline]]
#endif
Loop* Loop::here() noexcept { return this_loop; }

void Loop::run() {
    this_loop = this;
    for (;;) {
        detail::Promise* p = nullptr;
        {
            std::unique_lock lock(mutex_);
            for (;;) {
                const auto now = Clock::now();
                while (!sleeping_.empty() && sleeping_.begin()->first <= now) {
                    ready_.push_back(sleeping_.begin()->second->task_);
                    sleeping_.erase(sleeping_.begin());
                }
                if (!ready_.empty()) break;
                if (closing_) return;
                // At most an hour, because a far time point overflows in some standard libraries.
                auto until = now + std::chrono::hours(1);
                if (!sleeping_.empty()) until = std::min(until, sleeping_.begin()->first);
                changed_.wait_until(lock, until);
            }
            p = ready_.front();
            ready_.pop_front();
        }
        route = p->context->state().route;
        ++step;
        // The one door: every line of awaiting code runs inside this resume, under its own task's context.
        // A task that awaits another returns to here first, so a long chain does not grow the stack.
        for (next_ = p; next_;) {
            detail::Promise& task = *std::exchange(next_, nullptr);
            detail::Installed context(*task.context);
            task.self.resume();
        }
        ++step;
    }
}

namespace detail {
void post(Promise& p) { p.home->post(p); }
void resume_next(Promise& p) {
    if (p.home == Loop::here()) p.home->next(p);
    else post(p);
}
void finished(Promise& p) noexcept {
    if (p.continuation) resume_next(*p.continuation);
    else p.done(p.done_argument);
}
void refuse_to_wait() {
    if (Loop::here())
        throw WouldBlock("a call that blocks, inside an awaiting handler of " + current().route() + ". Use co_await, or jumper::blocking");
    if (Pool::may_not_wait) throw WouldBlock("wait() or parallel() inside jumper::blocking, in " + current().route() + ". The pool could wait for itself");
}
void run_and_wait(Promise& p) {
    refuse_to_wait();
    const Context context = current();
    context.check(); // Work that was carried away may outlive the request.
    struct Signal {
        std::mutex mutex;
        std::condition_variable changed;
        bool set = false;
    } signal;
    p.context = &context;
    p.home = context.state().loop;
    p.done_argument = &signal;
    p.done = [](void* argument) {
        auto& s = *static_cast<Signal*>(argument);
        std::lock_guard lock(s.mutex); // The waiter destroys all this as soon as it gets the lock.
        s.set = true;
        s.changed.notify_one();
    };
    post(p);
    std::unique_lock lock(signal.mutex);
    signal.changed.wait(lock, [&] { return signal.set; });
}
void to_pool(const Promise& p, std::function<void()> job) {
    if (!p.context->state().loop->blockers.submit(std::move(job))) throw Overloaded();
}
} // namespace detail

void Sleep::begin(detail::Promise& p) {
    task_ = &p;
    until_ = std::min(until_, p.context->deadline());
    p.home->add(*this); // First, because the callback can run at once.
    on_stop_.emplace(p.context->stop(), Wake{this});
}
void Sleep::Wake::operator()() const noexcept { sleep->task_->home->wake(*sleep); }
void Sleep::await_resume() {
    on_stop_.reset(); // Waits for a callback that is still running on another thread.
    task_->context->check();
}

namespace {
Context with_stop(const Context& c, std::stop_token stop) {
    auto s = c.state();
    s.stop = std::move(stop);
    return Context(std::move(s));
}
} // namespace

Scope::Scope(detail::Promise& owner)
    : outer_(owner.context->stop()), pass_(outer_, Pass{&stop_}), context_(with_stop(*owner.context, stop_.get_token())), home_(owner.home) {}
Task<> Scope::drive(Scope* scope, Task<> child) {
    try {
        co_await std::move(child);
    } catch (...) { scope->fail(std::current_exception()); }
    if (--scope->running_ == 0 && scope->waiting_) detail::post(*scope->waiting_);
}
void Scope::start(Task<> child) {
    if (Loop::here() != home_) throw std::logic_error("a scope starts its children on its own loop");
    children_.push_back(drive(this, std::move(child)));
    auto& p = children_.back().promise();
    p.context = &context_;
    p.home = home_;
    p.done = [](void*) {};
    ++running_;
    detail::post(p);
}
void Scope::fail(std::exception_ptr error) noexcept {
    bool asked_for = false; // The scope cancelled this child itself. That is no failure.
    try {
        std::rethrow_exception(error);
    } catch (const Cancelled&) { asked_for = stop_.stop_requested() && !outer_.stop_requested(); } catch (...) {}
    if (!asked_for && !error_) error_ = std::move(error);
    stop_.request_stop();
}

void parallel(std::vector<std::function<void()>> jobs) {
    detail::refuse_to_wait();
    struct Group {
        std::mutex mutex;
        std::condition_variable changed;
        std::vector<std::function<void()>> jobs;
        std::size_t next = 0, finished = 0;
        std::exception_ptr error;
        std::stop_source stop;
        std::optional<Context> context;
        void work() {
            for (std::unique_lock lock(mutex); next < jobs.size();) {
                auto& job = jobs[next++];
                lock.unlock();
                std::exception_ptr failed;
                try {
                    detail::Installed here(*context);
                    context->check();
                    job();
                } catch (...) { failed = std::current_exception(); }
                lock.lock();
                if (failed && !error) {
                    error = failed;
                    lock.unlock();
                    stop.request_stop();
                    lock.lock();
                }
                if (++finished == jobs.size()) changed.notify_all();
            }
        }
    };
    const Context outer = current();
    const auto group = std::make_shared<Group>(); // A helper that comes late still finds an empty group.
    group->jobs = std::move(jobs);
    group->context = with_stop(outer, group->stop.get_token());
    std::stop_callback pass(outer.stop(), [&] { group->stop.request_stop(); });
    for (std::size_t i = 1; i < group->jobs.size(); ++i)
        if (!outer.state().loop->handlers.submit([group] { group->work(); }, group.get())) break;
    group->work();
    outer.state().loop->handlers.withdraw(group.get()); // Or they keep places in the queue, and another request is refused.
    std::unique_lock lock(group->mutex);
    group->changed.wait(lock, [&] { return group->finished == group->jobs.size(); });
    lock.unlock();
    group->stop.request_stop(); // For work that a job carried away.
    lock.lock();
    group->jobs.clear();
    group->next = group->finished = 0;
    if (group->error) std::rethrow_exception(group->error);
}

struct Engine::Parts {
    explicit Parts(Options o) : options(std::move(o)), handlers(options.handlers, options.queue, true), blockers(options.blockers, options.queue, false) {
        for (unsigned i = 0; i < options.loops; ++i) loops.push_back(std::make_unique<Loop>(blockers, handlers));
        watch = std::jthread([this](std::stop_token stop) { look(stop); });
    }
    std::shared_ptr<detail::Running> arrive(Arrival&&);
    void look(std::stop_token stop) {
        struct Seen {
            std::uint64_t step = 0;
            Clock::time_point since;
            bool told = false;
        };
        std::vector<Seen> seen(loops.size());
        std::mutex unused;
        std::condition_variable_any ticks;
        for (std::unique_lock lock(unused); !stop.stop_requested();) {
            ticks.wait_for(lock, stop, options.stall / 4, [] { return false; });
            for (std::size_t i = 0; i < loops.size(); ++i) {
                const auto step = loops[i]->step.load();
                const auto now = Clock::now();
                if (step != seen[i].step) seen[i] = {step, now, false};
                if (step % 2 == 0 || seen[i].told || now - seen[i].since < options.stall) continue;
                const std::string* route = loops[i]->route;
                if (loops[i]->step != step) continue; // It moved on, so the route may be the next one's.
                seen[i].told = true;
                if (options.stalled) options.stalled(*route, std::chrono::duration_cast<std::chrono::milliseconds>(now - seen[i].since));
            }
        }
    }

    Options options;
    std::mutex mutex;
    std::condition_variable changed;
    std::set<std::string> routes;
    std::map<detail::Running*, std::shared_ptr<detail::Running>> active;
    std::size_t arrived = 0;
    bool closing = false;
    Pool handlers, blockers;
    std::vector<std::unique_ptr<Loop>> loops;
    std::jthread watch;
};

struct detail::Running {
    Engine::Parts& engine;
    std::stop_source stop;
    std::optional<Context> context;
    Handler awaiting;
    std::function<void()> plain;
    std::optional<Task<>> task;
    std::mutex mutex;
    std::condition_variable changed;
    std::optional<Outcome> outcome;
    Outcome result = Outcome::done;

    void failed() noexcept { // Inside a catch.
        try {
            throw;
        } catch (const Cancelled&) { result = Outcome::cancelled; } catch (const DeadlineExceeded&) {
            result = Outcome::late;
        } catch (...) { result = Outcome::failed; }
    }
    static Task<> root(Running* r) {
        try {
            r->context->check();
            co_await r->awaiting();
        } catch (...) { r->failed(); }
    }
    void end() {
        task.reset();
        awaiting = {};
        plain = nullptr;
        stop.request_stop(); // For work that was carried away and is still busy.
        std::shared_ptr<Running> self;
        {
            std::lock_guard lock(mutex);
            outcome = result;
            changed.notify_all();
        }
        std::lock_guard lock(engine.mutex);
        const auto found = engine.active.find(this);
        self = std::move(found->second);
        engine.active.erase(found);
        engine.changed.notify_all();
    }
};

std::shared_ptr<detail::Running> Engine::Parts::arrive(Arrival&& a) {
    auto r = std::make_shared<detail::Running>(*this);
    std::lock_guard lock(mutex);
    Context::State s;
    if (a.identity) s.identity = std::make_shared<const Identity>(std::move(*a.identity));
    s.trace = a.trace;
    s.deadline = a.deadline;
    s.stop = r->stop.get_token();
    s.route = &*routes.insert(std::move(a.route)).first;
    s.loop = loops[arrived++ % loops.size()].get();
    r->context.emplace(std::move(s));
    active.emplace(r.get(), r);
    if (closing) r->stop.request_stop();
    return r;
}

Engine::Engine(Options options) : parts_(std::make_unique<Parts>(std::move(options))) {}
Engine::~Engine() {
    std::vector<std::shared_ptr<detail::Running>> left;
    {
        std::lock_guard lock(parts_->mutex);
        parts_->closing = true;
        for (auto& [_, r] : parts_->active) left.push_back(r);
    }
    for (auto& r : left) r->stop.request_stop();
    std::unique_lock lock(parts_->mutex);
    parts_->changed.wait(lock, [&] { return parts_->active.empty(); });
}
Loop& Engine::loop(unsigned n) { return *parts_->loops.at(n); }

Request Engine::awaiting(Arrival a, Handler handler) {
    auto r = parts_->arrive(std::move(a));
    r->awaiting = std::move(handler);
    auto& p = r->task.emplace(detail::Running::root(r.get())).promise();
    p.context = &*r->context;
    p.home = r->context->state().loop;
    p.done_argument = r.get();
    p.done = [](void* argument) { static_cast<detail::Running*>(argument)->end(); };
    detail::post(p);
    return Request(std::move(r));
}
Request Engine::plain(Arrival a, std::function<void()> handler) {
    auto r = parts_->arrive(std::move(a));
    r->plain = std::move(handler);
    const bool taken = parts_->handlers.submit([r = r.get()] {
        try {
            detail::Installed here(*r->context);
            r->context->check(); // It may have waited in the queue for too long.
            r->plain();
        } catch (...) { r->failed(); }
        r->end();
    });
    if (!taken) {
        r->end();
        throw Overloaded();
    }
    return Request(std::move(r));
}
void Request::disconnect() const { running_->stop.request_stop(); }
Outcome Request::wait() const {
    std::unique_lock lock(running_->mutex);
    running_->changed.wait(lock, [&] { return running_->outcome.has_value(); });
    return *running_->outcome;
}
} // namespace jumper
