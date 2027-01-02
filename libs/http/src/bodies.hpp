// The bodies of all requests together: limit L8 of <jumper/http/http.hpp>. For the library's own sources only.
#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>

namespace jumper::detail {

// How many bytes of bodies the server holds. The connections of every event loop share it.
class body_total {
public:
    explicit body_total(std::size_t limit) noexcept : limit_(limit) {}
    std::size_t limit() const noexcept { return limit_; }
    std::size_t held() const noexcept { return held_.load(std::memory_order_relaxed); }

private:
    friend class body_share; // Nobody else takes or gives back.
    bool take(std::size_t count) noexcept {
        std::size_t now = held();
        do {
            if (count > limit_ - now) return false;
        } while (!held_.compare_exchange_weak(now, now + count, std::memory_order_relaxed));
        return true;
    }
    void give_back(std::size_t count) noexcept { held_.fetch_sub(count, std::memory_order_relaxed); }
    const std::size_t limit_;
    std::atomic<std::size_t> held_{0};
};

// What one request has of it. Whatever way the request ends, its bytes are given back once: at `give_back`, or with this object.
class body_share {
public:
    explicit body_share(body_total& of) noexcept : of_(of) {}
    ~body_share() { give_back(); }
    body_share(const body_share&) = delete;
    body_share& operator=(const body_share&) = delete;
    bool would_fit(std::uint64_t count) const noexcept { return count <= of_.limit() - of_.held(); }
    bool take(std::size_t count) noexcept {
        if (!of_.take(count)) return false;
        mine_ += count;
        return true;
    }
    void give_back() noexcept {
        if (const std::size_t all = std::exchange(mine_, 0); all != 0) of_.give_back(all);
    }

private:
    body_total& of_;
    std::size_t mine_ = 0;
};

// When the log hears of the refusals: at the first one, and then at most once in ten seconds.
class refusal_lines {
public:
    using time = std::chrono::system_clock::time_point; // Of the clock of the application.
    // One more request was refused. It gives how many there are since the line before, when a line is due.
    std::optional<std::uint64_t> refused(time now) {
        const std::lock_guard lock(mutex_);
        ++count_;
        // The time of day can be set back. That must not silence the log.
        if (last_ && now >= *last_ && now - *last_ < std::chrono::seconds{10}) return std::nullopt;
        last_ = now;
        return std::exchange(count_, 0);
    }

private:
    std::mutex mutex_;
    std::optional<time> last_;
    std::uint64_t count_ = 0;
};

} // namespace jumper::detail
