// Trial 5, throwaway code. Retry, transaction and cache as visible wrappers:
//     auto place = jumper::retry(policy, jumper::transaction(db, [](jumper::Transaction& tx, int product) { ... }));
//     place(7);
// Each takes a callable and gives a callable. The transaction hands its function a Transaction&, and that parameter shows the compiler which
// functions work inside a transaction. So a retry or a cache around one of those is refused.
#pragma once

#include "task.hpp"

#include <memory>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace jumper {

// ---- Transactions

// One connection. The three words BEGIN, COMMIT and ROLLBACK are statements like the others.
class Session {
public:
    virtual ~Session() = default;
    virtual void run(std::string_view statement) = 0;
    virtual Task<> run_later(std::string_view statement) = 0;
    virtual void broken() noexcept = 0; // never use this connection again
};
class Database {
public:
    virtual ~Database() = default;
    virtual std::unique_ptr<Session> take() = 0;
};

// The handle that a function receives and passes on (D-22).
class Transaction {
public:
    Transaction(Transaction const&) = delete;
    Transaction& operator=(Transaction const&) = delete;
    void run(std::string_view statement);
    Task<> run_later(std::string_view statement);
    void only_undo() noexcept { only_undo_ = true; } // the commit will fail (TX-03)

    // For the decorator.
    explicit Transaction(Database& db) : db_(&db), session_(db.take()) {}
    ~Transaction();
    bool of(Database const& db) const noexcept { return db_ == &db; }
    // A function that takes part. The commit is refused unless each one that started also ended, so a throw or a given-up task needs no handler.
    void part_starts() noexcept { ++unfinished_; }
    void part_ended() noexcept { --unfinished_; }
    void begin();
    void commit();
    void undo() noexcept;
    Task<> begin_later();
    Task<> commit_later();
    Task<> undo_later();

private:
    void say(std::string_view statement);
    Task<> say_later(std::string_view statement);
    bool can_commit() const noexcept;
    [[noreturn]] static void refuse_busy();
    [[noreturn]] static void refuse_commit();
    [[noreturn]] void commit_failed();
    Database const* db_;
    std::unique_ptr<Session> session_;
    bool open_ = false;
    bool only_undo_ = false;
    bool waiting_ = false; // a statement is on its way, or its answer never came
    int unfinished_ = 0;
};

namespace detail {

template <class T> decltype(auto) give(std::remove_reference_t<T>& a) noexcept { return static_cast<T&&>(a); }
// An argument for one attempt of several: a value is copied, and a reference passed on.
template <class A> decltype(auto) again(std::remove_reference_t<A>& a) noexcept {
    if constexpr (std::is_reference_v<A>) return (a);
    else return std::as_const(a);
}
template <class F> std::vector<std::string> layers_of(std::string own, F const& inner) {
    std::vector<std::string> all{std::move(own)};
    if constexpr (requires { inner.layers(); }) {
        for (auto& layer : inner.layers()) all.push_back(std::move(layer));
    } else {
        all.push_back("function");
    }
    return all;
}

} // namespace detail

template <class S, class F, bool Apart> class Transactional;
template <class R, class... A, class F, bool Apart> class Transactional<R(A...), F, Apart> {
public:
    using signature = R(A...);
    static constexpr bool refused_inside_transaction = !Apart;
    Transactional(Database& db, F f) : db_(&db), f_(std::move(f)) {}

    // Starts a transaction, and ends it.
    JUMPER_CORO_WRAPPER R operator()(A... a) const& {
        if constexpr (task_value<R>::is_task) return later<Transactional const&>(*this, detail::give<A>(a)...);
        else return plain(detail::give<A>(a)...);
    }
    JUMPER_MOVES_ITSELF R operator()(A... a JUMPER_KEEPS_ALIVE) && {
        if constexpr (task_value<R>::is_task) return later<Transactional>(std::move(*this), detail::give<A>(a)...);
        else return plain(detail::give<A>(a)...);
    }
    // Takes part in the caller's transaction, which ends it.
    JUMPER_CORO_WRAPPER R operator()(Transaction& tx, A... a) const&
        requires(!Apart)
    {
        if constexpr (task_value<R>::is_task) return join_later<Transactional const&>(*this, tx, detail::give<A>(a)...);
        else return join(tx, detail::give<A>(a)...);
    }
    JUMPER_MOVES_ITSELF R operator()(Transaction& tx JUMPER_KEEPS_ALIVE, A... a JUMPER_KEEPS_ALIVE) &&
        requires(!Apart)
    {
        if constexpr (task_value<R>::is_task) return join_later<Transactional>(std::move(*this), tx, detail::give<A>(a)...);
        else return join(tx, detail::give<A>(a)...);
    }
    template <class... B> R operator()(Transaction&, B&&...) const
        requires Apart
    {
        static_assert(detail::never<F>, "jumper: requires_new never takes part in a transaction. Call it without the handle, or use transaction(db, function)");
    }
    std::vector<std::string> layers() const { return detail::layers_of(Apart ? "transaction of its own" : "transaction", f_); }

private:
    static void check() {
        if (!Apart && here().open) detail::refuse_transaction();
    }
    static Request inside(Transaction const& tx) {
        Request request = here();
        request.open = &tx;
        return request;
    }
    R plain(A... a) const {
        check();
        Transaction tx{*db_};
        tx.begin();
        detail::Inside mark{inside(tx)};
        try {
            if constexpr (std::is_void_v<R>) {
                f_(tx, detail::give<A>(a)...);
                tx.commit();
            } else {
                R result = f_(tx, detail::give<A>(a)...);
                if (detail::failure_of(result)) tx.undo();
                else tx.commit();
                return static_cast<R&&>(result); // cannot throw: see make_transaction
            }
        } catch (...) {
            tx.undo();
            throw;
        }
    }
    void same_database(Transaction const& tx) const {
        if (!tx.of(*db_)) detail::refuse_database();
    }
    R join(Transaction& tx, A... a) const {
        tx.part_starts();
        same_database(tx);
        if constexpr (std::is_void_v<R>) {
            f_(tx, detail::give<A>(a)...);
            tx.part_ended();
        } else {
            R result = f_(tx, detail::give<A>(a)...);
            if (!detail::failure_of(result)) tx.part_ended();
            return static_cast<R&&>(result);
        }
    }
    template <class Self> static R later(Self self, A... a) {
        check();
        Transaction tx{*self.db_};
        co_await tx.begin_later();
        Request const request = inside(tx);
        std::exception_ptr error;
        using T = typename task_value<R>::type;
        if constexpr (std::is_void_v<T>) {
            try {
                co_await self.f_(tx, detail::give<A>(a)...).under(request);
            } catch (...) {
                error = std::current_exception();
            }
            // A handler cannot wait, so the end of the transaction stands outside it (TL-14).
            if (error) co_await tx.undo_later();
            else co_await tx.commit_later();
            if (error) std::rethrow_exception(error);
        } else {
            std::optional<T> result;
            try {
                result.emplace(co_await self.f_(tx, detail::give<A>(a)...).under(request));
            } catch (...) {
                error = std::current_exception();
            }
            if (error || detail::failure_of(*result)) co_await tx.undo_later();
            else co_await tx.commit_later();
            if (error) std::rethrow_exception(error);
            co_return std::move(*result);
        }
    }
    template <class Self> static R join_later(Self self, Transaction& tx, A... a) {
        tx.part_starts();
        self.same_database(tx);
        using T = typename task_value<R>::type;
        if constexpr (std::is_void_v<T>) {
            co_await self.f_(tx, detail::give<A>(a)...);
            tx.part_ended();
        } else {
            T result = co_await self.f_(tx, detail::give<A>(a)...);
            if (!detail::failure_of(result)) tx.part_ended();
            co_return std::move(result);
        }
    }
    Database* db_;
    F f_;
};

// ---- Retry

template <class T> struct Needed { // a field without a default: leaving it out does not compile
    template <std::convertible_to<T> U> Needed(U&& u) : value(std::forward<U>(u)) {}
    T value;
};
struct Covered {
    Covered(Kind k) : kind(k) {}
    Covered(std::string n, bool (*test)(std::exception_ptr const&)) : name(std::move(n)), is(test) {}
    Kind kind = Kind::other;
    std::string name;
    bool (*is)(std::exception_ptr const&) = nullptr;
};
// Covers an exception of the user. A Failure is only ever covered by its kind.
template <class E> Covered thrown(std::string name) {
    static_assert(!std::is_base_of_v<Failure, E>, "jumper: a retry covers a Failure by its kind. Write Kind::deadlock, for example");
    return {std::move(name), [](std::exception_ptr const& error) {
                try {
                    std::rethrow_exception(error);
                } catch (E const&) {
                    return true;
                } catch (...) {
                    return false;
                }
            }};
}
struct On {
    template <std::convertible_to<Covered>... C>
        requires(sizeof...(C) > 0)
    On(C... c) : all{Covered(std::move(c))...} {}
    std::vector<Covered> all;
};
struct RetryPolicy {
    Needed<int> attempts; // all of them, with the first
    Needed<Duration> delay;
    Needed<Duration> jitter;
    On on;
    double multiplier = 1;
    Duration max_delay = std::chrono::hours(1);
};

namespace detail {

void check(RetryPolicy const&); // throws std::invalid_argument
std::string words(RetryPolicy const&);

// The attempts of one call.
class Attempts {
public:
    explicit Attempts(RetryPolicy const& policy) : policy_(policy), delay_(policy.delay.value) {
        if (here().open) refuse_retry();
    }
    // How long to wait before the next attempt. Nothing: this failure is the answer.
    std::optional<Duration> after(Failure const*);
    std::optional<Duration> after(std::exception_ptr const&);

private:
    std::optional<Duration> next();
    RetryPolicy const& policy_;
    Duration delay_;
    int done_ = 0;
};

} // namespace detail

template <class S, class F> class Retry;
template <class R, class... A, class F> class Retry<R(A...), F> {
public:
    using signature = R(A...);
    static constexpr bool refused_inside_transaction = true;
    Retry(RetryPolicy policy, F f) : policy_(std::move(policy)), f_(std::move(f)) { detail::check(policy_); }

    JUMPER_CORO_WRAPPER R operator()(A... a) const& {
        if constexpr (task_value<R>::is_task) return later<Retry const&>(*this, detail::give<A>(a)...);
        else return plain(detail::give<A>(a)...);
    }
    JUMPER_MOVES_ITSELF R operator()(A... a JUMPER_KEEPS_ALIVE) && {
        if constexpr (task_value<R>::is_task) return later<Retry>(std::move(*this), detail::give<A>(a)...);
        else return plain(detail::give<A>(a)...);
    }
    template <class... B> R operator()(Transaction&, B&&...) const {
        static_assert(detail::never<F>, "jumper: a retry cannot take part in a transaction. Put the retry outside: retry(policy, transaction(db, function))");
    }
    std::vector<std::string> layers() const { return detail::layers_of(detail::words(policy_), f_); }

private:
    R plain(A... a) const {
        detail::Attempts attempts{policy_};
        for (;;) {
            std::optional<Duration> pause;
            try {
                if constexpr (std::is_void_v<R>) {
                    f_(detail::again<A>(a)...);
                    return;
                } else {
                    R result = f_(detail::again<A>(a)...);
                    pause = attempts.after(detail::failure_of(result));
                    if (!pause) return static_cast<R&&>(result);
                }
            } catch (...) {
                pause = attempts.after(std::current_exception());
                if (!pause) throw;
            }
            here().clock->sleep(*pause);
        }
    }
    template <class Self> static R later(Self self, A... a) {
        detail::Attempts attempts{self.policy_};
        using T = typename task_value<R>::type;
        for (;;) {
            std::optional<Duration> pause;
            try {
                if constexpr (std::is_void_v<T>) {
                    co_await self.f_(detail::again<A>(a)...);
                    co_return;
                } else {
                    T result = co_await self.f_(detail::again<A>(a)...);
                    pause = attempts.after(detail::failure_of(result));
                    if (!pause) co_return std::move(result);
                }
            } catch (...) {
                pause = attempts.after(std::current_exception());
                if (!pause) throw;
            }
            co_await Pause{*pause};
        }
    }
    RetryPolicy policy_;
    F f_;
};

// ---- Cache

template <class K, class V> class Cache {
public:
    explicit Cache(std::string name) : name_(std::move(name)) {}
    std::optional<V> find(K const& key) const {
        std::lock_guard lock{mutex_};
        auto it = values_.find(key);
        return it == values_.end() ? std::nullopt : std::optional<V>{it->second};
    }
    void put(K const& key, V value) {
        std::lock_guard lock{mutex_};
        values_.erase(key); // an assignment that throws would leave half a value
        values_.emplace(key, std::move(value));
    }
    void forget(K const& key) {
        std::lock_guard lock{mutex_};
        values_.erase(key);
    }
    std::string const& name() const noexcept { return name_; }

private:
    std::string name_;
    mutable std::mutex mutex_;
    std::unordered_map<K, V> values_;
};

namespace detail {

template <class T> struct kept { using type = T; };
template <class T> struct kept<Result<T>> { using type = T; };
template <class R> using kept_t = typename kept<typename task_value<R>::type>::type;

template <class T> T const& value_in(T const& value) { return value; }
template <class T> T const& value_in(Result<T> const& result) { return result.value(); }

struct Itself {
    template <class A> std::remove_cvref_t<A> operator()(A const& a) const { return a; }
};

} // namespace detail

template <class S, class F, class K, class V, class Key> class Cached;
template <class R, class... A, class F, class K, class V, class Key> class Cached<R(A...), F, K, V, Key> {
public:
    using signature = R(A...);
    // Otherwise the call would work as long as the value is in the cache, and fail on the day that it is not.
    static constexpr bool refused_inside_transaction = detail::refused_inside<F>();
    Cached(Cache<K, V>& cache, Key key, F f) : cache_(&cache), key_(std::move(key)), f_(std::move(f)) {}

    JUMPER_CORO_WRAPPER R operator()(A... a) const& {
        if constexpr (task_value<R>::is_task) return later<Cached const&>(*this, detail::give<A>(a)...);
        else return plain(detail::give<A>(a)...);
    }
    JUMPER_MOVES_ITSELF R operator()(A... a JUMPER_KEEPS_ALIVE) && {
        if constexpr (task_value<R>::is_task) return later<Cached>(std::move(*this), detail::give<A>(a)...);
        else return plain(detail::give<A>(a)...);
    }
    std::vector<std::string> layers() const { return detail::layers_of("cache " + cache_->name(), f_); }

private:
    static void check() {
        if (refused_inside_transaction && here().open) detail::refuse_transaction();
    }
    template <class T> void keep(K const& key, T const& result) const {
        // A function can read through a transaction that it captured, and that may still be undone.
        if (detail::failure_of(result) || here().open) return;
        auto const& value = detail::value_in(result); // outside the try, which is only for a cache that fails
        try {
            cache_->put(key, value);
        } catch (...) { // the work is done, so a value that cannot be kept must not make the call fail. A retry would do the work again
        }
    }
    R plain(A... a) const {
        check();
        K const key = key_(std::as_const(a)...);
        if (auto found = cache_->find(key)) return R(std::move(*found));
        R result = f_(detail::give<A>(a)...);
        keep(key, result);
        return result;
    }
    template <class Self> static R later(Self self, A... a) {
        check();
        K const key = self.key_(std::as_const(a)...);
        if (auto found = self.cache_->find(key)) co_return std::move(*found);
        auto result = co_await self.f_(detail::give<A>(a)...);
        self.keep(key, result);
        co_return std::move(result);
    }
    Cache<K, V>* cache_;
    Key key_;
    F f_;
};

// ---- The three words

namespace detail {

template <class F> consteval bool has_one_signature() {
    constexpr bool known = parts<signature_t<F>>::known;
    static_assert(known, "jumper: write the types of the parameters. A callable with 'auto' parameters, with several forms, or a pointer to a member has no single signature to keep");
    if constexpr (known) {
        constexpr bool constant = parts<signature_t<F>>::template callable_when_const<F>;
        static_assert(constant, "jumper: many threads call a decorated function at once, so it must be callable when const. Drop 'mutable'");
        return constant;
    }
    return known;
}

template <class S> struct first_is_handle : std::false_type {};
template <class R, class... A> struct first_is_handle<R(Transaction&, A...)> : std::bool_constant<!(is_transaction<A> || ...)> {
    using rest = R(A...);
};
// The result is handed over after the commit.
template <class S> inline constexpr bool safe_result = false;
template <class R, class... A> inline constexpr bool safe_result<R(A...)> =
    std::is_void_v<typename task_value<R>::type> || std::is_nothrow_move_constructible_v<typename task_value<R>::type>;
template <class F> inline constexpr bool is_retry = false;
template <class S, class F> inline constexpr bool is_retry<Retry<S, F>> = true;
template <class S, class F, class K, class V, class Key> inline constexpr bool is_retry<Cached<S, F, K, V, Key>> = is_retry<F>;

template <bool Apart, class F> auto make_transaction(Database& db, F f) {
    if constexpr (refused<F>) {
        return Refused{};
    } else if constexpr (is_retry<F>) {
        static_assert(never<F>, "jumper: a retry inside a transaction repeats work that can only be undone. Put the retry outside: retry(policy, transaction(db, function))");
        return Refused{};
    } else if constexpr (!has_one_signature<F>()) {
        return Refused{};
    } else if constexpr (!first_is_handle<signature_t<F>>::value) {
        static_assert(never<F>, "jumper: the function inside a transaction takes jumper::Transaction& as its first parameter, and works through it");
        return Refused{};
    } else if constexpr (!safe_result<signature_t<F>>) {
        static_assert(never<F>, "jumper: moving the result of a transaction must be noexcept. A throw after the commit would look like a failure, and a retry would do the work again");
        return Refused{};
    } else {
        return Transactional<typename first_is_handle<signature_t<F>>::rest, F, Apart>{db, std::move(f)};
    }
}

} // namespace detail

// Starts a transaction, calls the function with it, and commits. An exception or a returned failure undoes it (TX-02). Called with an open
// transaction as first argument, it takes part in that one.
template <class F> auto transaction(Database& db, F f) { return detail::make_transaction<false>(db, std::move(f)); }
// Always a transaction of its own, also while another is open.
template <class F> auto requires_new(Database& db, F f) { return detail::make_transaction<true>(db, std::move(f)); }

template <class F> auto retry(RetryPolicy policy, F f) {
    if constexpr (detail::refused<F>) {
        return detail::Refused{};
    } else if constexpr (!detail::has_one_signature<F>()) {
        return detail::Refused{};
    } else {
        using P = detail::parts<detail::signature_t<F>>;
        static_assert(!P::has_transaction, "jumper: a retry inside a transaction repeats work that can only be undone. Put the retry outside: retry(policy, transaction(db, function))");
        static_assert(P::has_transaction || P::can_repeat, "jumper: a retry calls the function again, so a parameter cannot be moved from. Take it by const&");
        if constexpr (P::has_transaction || !P::can_repeat) return detail::Refused{};
        else return Retry<detail::signature_t<F>, F>{std::move(policy), std::move(f)};
    }
}

// Keeps what the function returns. The key comes from a function of the same arguments.
template <class K, class V, class Key, class F> auto cached(Cache<K, V>& cache, Key key, F f) {
    if constexpr (detail::refused<F>) {
        return detail::Refused{};
    } else if constexpr (!detail::has_one_signature<F>()) {
        return detail::Refused{};
    } else {
        using S = detail::signature_t<F>;
        using P = detail::parts<S>;
        constexpr bool outside = !P::has_transaction;
        constexpr bool same_value = !outside || std::is_same_v<detail::kept_t<typename P::result>, V>;
        constexpr bool typed_key = !outside || !same_value || []<class R, class... A>(std::type_identity<R(A...)>) {
            if constexpr (std::is_invocable_v<Key const&, std::remove_reference_t<A> const&...>)
                return std::is_same_v<std::remove_cvref_t<std::invoke_result_t<Key const&, std::remove_reference_t<A> const&...>>, K>;
            else return false;
        }(std::type_identity<S>{});
        static_assert(outside, "jumper: a cache inside a transaction keeps a value that can still be undone. Put the cache outside: cached(cache, transaction(db, function))");
        static_assert(same_value, "jumper: the function does not return the type of value that this cache holds");
        static_assert(typed_key, "jumper: the key must have exactly the key type of this cache. Without a key function, the only argument is the key");
        if constexpr (outside && same_value && typed_key) return Cached<S, F, K, V, Key>{cache, std::move(key), std::move(f)};
        else return detail::Refused{};
    }
}
template <class K, class V, class F> auto cached(Cache<K, V>& cache, F f) { return cached(cache, detail::Itself{}, std::move(f)); }

} // namespace jumper
