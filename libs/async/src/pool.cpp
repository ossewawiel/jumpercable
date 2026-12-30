#include "engine.hpp"

#include "base/src/text.hpp"

#include <algorithm>
#include <system_error>

namespace jumper::detail {

Error pool::full(const std::string& work) const {
    return failure_of(codes::pool_full, std::string("the ") + name_ + " pool has no thread and no place in its queue left.",
                      {{"pool", name_, {}}, {"threads", std::to_string(most_threads_), {}}, {"queue", std::to_string(places_), {}}, {"work", work, {}}});
}

bool pool::push(const std::shared_ptr<job>& one, bool at_once) {
    {
        const std::lock_guard lock(mutex_);
        if (queue_.size() + active_ >= most_threads_ + (at_once ? 0 : places_)) return false;
        queue_.push_back(one);
        if (queue_.size() + active_ > threads_.size() && threads_.size() < most_threads_) {
            try {
                threads_.emplace_back([this] { run(); });
            } catch (const std::system_error&) { // The machine gives no thread. The ones that there are do the work.
                if (threads_.empty()) {
                    queue_.pop_back();
                    return false;
                }
            }
        }
    }
    wake_.notify_one();
    return true;
}

void pool::take_back(const std::shared_ptr<job>& one) {
    const std::lock_guard lock(mutex_);
    std::erase(queue_, one);
}

void pool::run() {
    set_kind_of_this_thread(kind_);
    name_this_thread(name_);
    std::unique_lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [this] { return closing_ || !queue_.empty(); });
        if (queue_.empty()) return;
        std::shared_ptr<job> one = std::move(queue_.front());
        queue_.pop_front();
        ++active_;
        lock.unlock();
        int in_queue = 0;
        const bool runs = one->state.compare_exchange_strong(in_queue, 1);
        if (runs) {
            use_context(&one->context);
            one->call(one->argument);
            use_context(nullptr);
        }
        lock.lock();
        --active_; // Before the task goes on: it may use the pool again at once, and finds the place free.
        if (runs) {
            lock.unlock();
            home_of(*one->task).post(*one->task);
            one.reset();
            lock.lock();
        }
    }
}

void pool::close() {
    {
        const std::lock_guard lock(mutex_);
        closing_ = true;
    }
    wake_.notify_all();
    for (std::thread& thread : threads_) thread.join();
    threads_.clear();
}

} // namespace jumper::detail
