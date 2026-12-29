// A clock that a test moves, and a database that behaves like PostgreSQL where it matters here: after a failed statement, everything but
// ROLLBACK is refused, and a COMMIT rolls back without an error.
#pragma once

#include <jumper/decorators.hpp>

#include <set>

using namespace std::chrono_literals;
using jumper::Failure;
using jumper::Kind;
using jumper::Task;
using jumper::Transaction;

struct TestClock : jumper::Clock {
    jumper::Moment time{};
    double chance = 0;
    std::vector<jumper::Duration> slept;
    jumper::Moment now() override { return time; }
    void sleep(jumper::Duration d) override {
        slept.push_back(d);
        time += d;
    }
    double random() override { return chance; }
};

struct Shop : jumper::Database {
    std::multiset<std::string> saved;
    std::vector<std::string> log; // "1 BEGIN": the number of the session, and the statement
    std::vector<std::pair<std::string, Kind>> failures; // each hits the next statement with this text, once
    bool commit_arrives = false; // when COMMIT fails, did the database do it all the same?
    std::set<Kind> refusals{Kind::serialization, Kind::deadlock, Kind::duplicate}; // what the database itself says
    bool foreign = false;        // the failures come from the driver, as an exception that is not ours
    std::string silent;          // the answer to this statement never comes, so an awaiting task stays paused
    int sessions = 0, open = 0, broken = 0;
    std::unique_ptr<jumper::Session> take() override;
    std::string all() const {
        std::string text;
        for (auto& line : log) text += (text.empty() ? "" : "; ") + line;
        return text;
    }
};

struct ShopSession : jumper::Session {
    Shop& shop;
    int number;
    bool failed = false, dropped = false;
    std::vector<std::string> changes;
    explicit ShopSession(Shop& s) : shop(s), number(++s.sessions) { ++shop.open; }
    ~ShopSession() override { --shop.open; }
    void broken() noexcept override {
        ++shop.broken;
        dropped = true;
    }
    void run(std::string_view text) override {
        std::string const statement{text};
        shop.log.push_back(std::to_string(number) + " " + statement);
        if (dropped) throw Failure(Kind::lost_connection, "this connection is gone");
        if (failed && statement != "ROLLBACK" && statement != "COMMIT") throw Failure(Kind::other, "the transaction is aborted", Failure::From::database);
        for (auto it = shop.failures.begin(); it != shop.failures.end(); ++it) {
            if (it->first != statement) continue;
            auto const kind = it->second;
            shop.failures.erase(it);
            failed = true;
            if (statement == "COMMIT" && shop.commit_arrives) shop.saved.insert(changes.begin(), changes.end());
            if (shop.foreign) throw std::runtime_error("the driver");
            throw Failure(kind, "planted: " + statement, shop.refusals.contains(kind) ? Failure::From::database : Failure::From::elsewhere);
        }
        if (statement == "BEGIN") return;
        if (statement == "COMMIT" && !failed) shop.saved.insert(changes.begin(), changes.end());
        if (statement == "COMMIT" || statement == "ROLLBACK") {
            changes.clear();
            failed = false;
        } else {
            changes.push_back(statement);
        }
    }
    Task<> run_later(std::string_view text) override {
        std::string const statement{text}; // the text can be gone after the pause
        if (statement == shop.silent) {
            shop.log.push_back(std::to_string(number) + " " + statement);
            co_await std::suspend_always{};
        }
        co_await jumper::Pause{1us};
        run(statement);
    }
};

// Starts a task, and goes on after a time, as a timeout would. The caller then destroys the task while it is paused.
template <class T> struct GiveUpOn {
    Task<T>& task;
    jumper::Duration time;
    bool await_ready() const noexcept { return false; }
    template <class Promise> std::coroutine_handle<> await_suspend(std::coroutine_handle<Promise> self) const {
        jumper::Loop::later(self, self.promise().request, time);
        return std::move(task).operator co_await().await_suspend(self);
    }
    void await_resume() const noexcept {}
};
inline std::unique_ptr<jumper::Session> Shop::take() { return std::make_unique<ShopSession>(*this); }
