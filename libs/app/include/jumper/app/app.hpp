// jumper-app: starting, running and stopping an application. One include for the module, and it brings the other four
// foundation modules along (AG-05). `<jumper/jumper.hpp>` is the same include under a shorter name.
// Contracts: APP-01 to APP-07, CTR-06, CTR-07, CTR-10, CFG-10, CLI-02, TST-03.
//
// A new program gives `main` to the framework:
//
//     int main(int argc, char** argv) { return jumper::run(argc, argv, orders); }
//
// A program with its own `main` keeps it, and holds a `jumper::Application` (D-31):
//
//     jumper::Application app{jumper::Config::load(argc, argv), orders};
//     app.start();                // throws jumper::StartupFailed with every fault, after it has taken down what it built
//     ...
//     app.stop();                 // throws jumper::Error when a stop function did not return in time
//
// Settings of this module:
//   - `jumper.stop.timeout`, 8s: the time for all stop functions together (APP-03, CN-06).
//   - `jumper.stop.delay`, 0s: how long the application still works after it has said "not ready" (APP-02, CN-05).
// They are settings like any other: a program that wants its own values puts them into the `application.yaml` beside it.
// A limit for one stop function is written in code: `.on_stop(&T::stop, std::chrono::seconds{2})`.
#pragma once

#include <jumper/base/base.hpp>
#include <jumper/config/config.hpp>
#include <jumper/container/container.hpp>
#include <jumper/log/log.hpp>

#include <initializer_list>
#include <memory>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

/// The application did not start. `faults()` holds every wiring and settings fault at once (P-04, CTR-05, CFG-05), or the
/// one constructor or start function that threw (CTR-07). `report()` is the text that `jumper::run` prints: one line for
/// each fault with code, cause and fix, and no stack trace (APP-04).
class StartupFailed : public Error {
public:
    using Error::Error;
};

// ---- Availability, with Spring's two states and their names.

/// Whether the program's own state is sound. `broken` asks the platform for a restart. It never depends on another system (OPS-01).
enum class Liveness : unsigned char { correct, broken };
/// Whether the application takes traffic.
enum class Readiness : unsigned char { accepting_traffic, refusing_traffic };

/// Published when readiness changes. Listen with `.listens<jumper::ReadinessChanged>(&T::function)`.
///   - `accepting_traffic` comes after every component is built and every start function has returned (APP-01), on the
///     thread that starts the application, and before `start()` returns. A listener that throws fails the start.
///   - `refusing_traffic` is the first step of a stop (APP-02), on the thread that stops the application. A listener that
///     throws is logged, and the stop goes on. No time limit covers these listeners, so each one returns quickly: work
///     that can take long belongs in a stop function.
struct ReadinessChanged {
    Readiness state;
};
/// Published once, when a component calls `jumper::Availability::broken`, on the thread of that call.
struct LivenessChanged {
    Liveness state;
};

namespace detail {
struct application_state; // What an application is made from. Only the library sees inside.
} // namespace detail

/// A component that every application has. Take a `jumper::Availability&` to answer a probe, or to report that the
/// program cannot go on. Every call is safe from any thread.
class Availability final {
public:
    Liveness liveness() const noexcept;
    Readiness readiness() const noexcept;

    /// Says that this program can no longer do its work and cannot repair itself: its own thread ended, for example.
    /// Liveness turns to `broken` and stays so, `LivenessChanged` is published, and the reason is logged as an error.
    /// The platform restarts the program when it asks the liveness probe, which the starter of `jumper-ops` serves. A
    /// second call changes nothing. The state belongs to one run: after a stop, the next `start()` begins as `correct`.
    void broken(std::string_view reason) noexcept;

    explicit Availability(detail::application_state& state) noexcept : state_(&state) {} // For the library.
    Availability(const Availability&) = delete;
    Availability& operator=(const Availability&) = delete;

private:
    detail::application_state* state_;
};

/// A component that every application has. Take a `jumper::Events&` to publish.
///
///     events.publish(OrderPlaced{id});
///
/// Every listener for exactly this type runs before `publish` returns, on the caller's thread, in the order in which the
/// components of the listeners were built. A listener that throws ends the call: the exception reaches the publisher, and
/// the listeners after it do not run (APP-07). An event is any type that can be copied. No base class is needed.
///
/// A component hears events from the moment it is built until the last stop function has ended. So an event that a
/// constructor publishes reaches only the components that were built before it, and an event that a destructor
/// publishes reaches nobody. `publish` is safe from any thread, and two threads can be inside one listener at the same
/// time. No component is destroyed while a call is inside one of its listeners: see `jumper::Application::stop`.
class Events final {
public:
    template <class E> void publish(const E& event) { send(&detail::identity<E>, &event); }

    explicit Events(detail::application_state& state) noexcept : state_(&state) {} // For the library.
    Events(const Events&) = delete;
    Events& operator=(const Events&) = delete;

private:
    void send(detail::type_id type, const void* event);
    detail::application_state* state_;
};

namespace detail {

struct given_row {
    type_id type;
    type_id tag; // Null: no tag.
    void* object;
    bool replaces;
    std::source_location at;
    const void* image;
    collected_finder collected_in;
};

int run(int argc, const char* const* argv, std::initializer_list<listed> list);

} // namespace detail

/// One application: its settings, its components, and their life. Two applications in one process share nothing (TST-03).
/// It takes no signal, keeps no global state and never ends the process (P-11). `jumper::run` does those things.
///
/// The calls come in this order: `provide` and `replace`, then `start`, then `component`, then `stop`. After a `stop` that
/// returned, or after a `start` that threw, `start` may be called again. It may not when a component was left behind:
/// see `stop`.
///
/// Threads: `stop()`, `running()` and `component()` are safe from any thread. Every other call comes from one thread at
/// a time. Constructors and start functions run on the thread that calls `start()`. Stop functions run on a thread of the
/// library. Destructors run on the thread that calls `stop()`, or `start()` when the start fails.
/// Do not call `stop()` from work that a stop function waits for, such as a request or an awaiting function: the stop
/// would wait for its caller.
class Application {
public:
    /// The settings, then the starters and the modules in any order.
    template <class... L> explicit Application(Config config, const L&... list) : Application(std::move(config), listed_from(list...)) {}

    /// Stops the application if it still runs, as `stop()` does. It never throws: a component that was left behind is
    /// logged. Call `stop()` yourself where the outcome matters. A host that gave objects with `provide` always does,
    /// because only the outcome says whether it may destroy them.
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    /// Adds an object that the caller owns as a component: a connection that the host already has. Write what other
    /// components ask for in the brackets: `app.provide<Store>(legacy)`, or `app.provide<jumper::tagged<Archive, Store>>(old)`.
    /// The application uses the object and never destroys it. It must live until the application has stopped.
    /// A starter's default for the same type steps aside for the object, as it does for a component that a module adds.
    /// The file that calls it includes the header of the class in the brackets. When that class has a virtual function, the
    /// start asks the object for its whole class (JUMPER-WEB-0003). That needs run-time type information, the default of
    /// every compiler. With GCC and Clang, a class whose virtual table is in a library that was built with -fno-rtti
    /// may not link: "undefined reference to typeinfo". Give an object of your own that holds it.
    template <class I> Application& provide(std::type_identity_t<detail::object_of<I>>& object, std::source_location at = std::source_location::current()) {
        give<I>(&object, false, at);
        return *this;
    }

    /// As `provide`, and the object takes the place of the components that give an I. A test replaces a component with its
    /// own object, and looks at that object afterwards. The graph and the condition report say what was replaced (P-03).
    ///   - `replace<Store>(fake)` leaves out every component that gives a `Store` without a tag: the user's own, and the
    ///     default of a starter. `replace<jumper::tagged<Archive, Store>>(fake)` leaves out those with that tag, and the
    ///     object carries the tag.
    ///   - A component that is left out is not built at all. When it also gave another interface, that one is gone too,
    ///     and whoever needs it gets a fault that names this replacement.
    ///   - When no module and no starter lists a component that gives an I, there is nothing to replace. `check()` and
    ///     `start()` report JUMPER-APP-0006. Use `provide` for an object that is new. A listed component whose condition
    ///     does not hold still counts as listed: it was left out already, the object is given, and there is no fault.
    ///     A component that every application has, such as `jumper::Clock`, counts as listed too.
    template <class I> Application& replace(std::type_identity_t<detail::object_of<I>>& object, std::source_location at = std::source_location::current()) {
        give<I>(&object, true, at);
        return *this;
    }

    // Two mistakes, each with a sentence in place of the compiler's own. A temporary would be gone before `start`. And
    // without a type in the brackets, the object would be known by its own class, which no other component asks for.
    template <class I> Application& provide(const std::type_identity_t<detail::object_of<I>>&&) { return refuse_temporary<I>(); }
    template <class I> Application& replace(const std::type_identity_t<detail::object_of<I>>&&) { return refuse_temporary<I>(); }
    template <class... None, class T>
        requires(sizeof...(None) == 0)
    Application& provide(T&&) {
        static_assert(detail::never<T>, "jumper: say what the object is given as: app.provide<Store>(object). The type in the brackets is what other components ask for");
        return *this;
    }
    template <class... None, class T>
        requires(sizeof...(None) == 0)
    Application& replace(T&&) {
        static_assert(detail::never<T>, "jumper: say what the object replaces: app.replace<Store>(object). The type in the brackets is what other components ask for");
        return *this;
    }

    // ---- The questions of a tool (P-09). Each answer is JSON. None of them builds a component or opens a port or a
    // connection (CLI-02), and each one also works when the others find faults. They are safe before and after `start`.

    /// Every fault in the wiring and in the settings, in a fixed order. Empty when there is none. A fault that hides
    /// behind another one shows after the first repair (CTR-05).
    std::vector<Fault> check() const;

    /// The components, what each one needs and gives, where it was added, and what was replaced (CTR-10).
    std::string graph() const;

    /// Each starter and each component with a condition: used or not, and why (APP-06). It never prints the value of a setting.
    std::string conditions() const;

    /// Every setting that a module, a starter or a condition knows: key, type, default, description and rules (CFG-10).
    std::string schema() const;

    /// Every key under a known prefix that a source sets, with its value and its source (P-09). A secret prints as `******`.
    /// So does a value that no field list owns, because nothing says that it is no secret (CFG-07).
    std::string config() const;

    // ---- Start and stop.

    /// Checks everything, builds the components in the order of their needs, runs the start functions phase by phase, and
    /// then turns readiness on (APP-01).
    /// Throws jumper::StartupFailed. Before the exception leaves, whatever was started is stopped within the time of a
    /// stop, and whatever was built is destroyed in reverse order (CTR-07). So a failed start leaves nothing behind, with
    /// one exception: a stop function that does not return in that time. Its component is left behind as `stop()`
    /// describes, and the exception also holds the faults JUMPER-APP-0003 (`jumper::codes::stop_incomplete`). The
    /// application can then not start again, and the objects given with `provide` and `replace` must live until the
    /// process ends.
    /// Throws jumper::Error with JUMPER-APP-0005 when the application already runs.
    /// Throws jumper::Error with JUMPER-APP-0003 when a component was left behind earlier.
    void start();

    /// Stops the application in this order (APP-02):
    ///   1. Readiness turns to `refusing_traffic`, and the listeners of `ReadinessChanged` run.
    ///   2. The application goes on working for `jumper.stop.delay`. Set it where a load balancer needs time to hear "not ready".
    ///   3. The stop functions run, phase by phase from `serving` back to `infrastructure`. Inside a phase, a component
    ///      stops before the components that it needs. After the last one, `Events::publish` delivers nothing more.
    ///   4. The components are destroyed in reverse order of construction (CTR-06).
    /// It returns at once when the application does not run, except after an incomplete stop: see the last points
    /// below. A second caller waits for the first, and gets the same outcome. A call from another thread while `start()` runs waits until the start has ended, and then stops the
    /// application. A call from inside the start or the stop itself, such as from a stop function, returns at once and
    /// changes nothing, because it cannot wait for itself.
    ///
    /// Step 3 has one time limit for all stop functions together: `jumper.stop.timeout`. No limit covers a listener in
    /// step 1 or a destructor in step 4, so work that can take long belongs in a stop function. When a stop function is
    /// still running at its own limit, or the time of step 3 is over (APP-03):
    ///   - A stop function that is still running is left behind on its thread. A call that is still inside a listener
    ///     after the last stop function is waited for until the time is over, and then it counts as stuck too.
    ///   - The component of a stuck function is kept: it is not destroyed. Every component that it needs, directly or
    ///     through others, is kept too, and gets no stop call, because the stuck function may still use it.
    ///   - The stop functions that have not begun when the time is over are not called, and their components are kept in
    ///     the same way. So one stuck function without a limit of its own costs every later component its stop call.
    ///   - A component is only ever destroyed after its stop functions have returned, and when no call is inside one of
    ///     its listeners. So a stuck function reaches nothing that was destroyed through the needs of its component or
    ///     through `publish`: the needs are kept, and a `publish` from it delivers nothing.
    ///   - The library knows stop functions and listeners, and no other call. A host ends its own calls into components
    ///     before it calls `stop()`, and a component ends the work of its own threads in its stop function.
    ///   - Every other component stops and is destroyed as usual.
    ///   - After that, `stop()` throws jumper::Error with JUMPER-APP-0003, and it throws nothing else. The error holds one
    ///     fault for each function that was stuck, and one for each stop function that was not called. The details name
    ///     what was kept. After an incomplete stop, also one inside a failed start, every later `stop()` throws the same
    ///     error again.
    ///   - What was kept lives until the process ends. The objects that were given with `provide` and `replace` must then
    ///     live as long, so a host lets go of them and never destroys them:
    ///
    ///         try { app.stop(); }
    ///         catch (const jumper::Error&) { static_cast<void>(legacy.release()); }      // `legacy` is a std::unique_ptr
    ///
    ///     The host may still use those objects, with the care that it took while the application ran: a stuck function
    ///     may call them at the same moment.
    ///   - A stuck thread may also use static objects, and a return from `main` destroys those. So a host that goes on
    ///     after an incomplete stop ends its process with `std::_Exit`, which runs no destructor, as `jumper::run` does.
    ///     It also writes no open file to the end, so the host flushes its own files first.
    ///   - The Application object may be destroyed. It cannot start again: `start()` throws JUMPER-APP-0003.
    void stop();

    /// True between a `start` that returned and the next `stop`.
    bool running() const noexcept;

    /// A component of the running application, for a host and for a test. Business code never calls this: it takes what
    /// it needs in its constructor (P-01). T is a plain type, or `jumper::tagged<Tag, T>`.
    /// Throws jumper::Error with JUMPER-APP-0004 when the application does not run, or when nothing or more than one
    /// component gives a T.
    template <class T> detail::object_of<T>& component() {
        constexpr bool is_one = !detail::is_all<T>;
        static_assert(is_one, "jumper: component<...>() returns one component. Take a jumper::All<T> in the constructor of a component");
        static_assert(detail::plain<detail::object_of<T>>, "jumper: write the plain type in component<...>(), without &, * or const");
        const detail::need_row wanted = detail::need<T>::row();
        return *static_cast<detail::object_of<T>*>(find(wanted.type, wanted.tag));
    }

private:
    friend int detail::run(int argc, const char* const* argv, std::initializer_list<detail::listed> list); // For `jumper::run`.
    template <class... L> static std::vector<detail::listed> listed_from(const L&... list) {
        constexpr bool fits = detail::can_be_listed<L...>;
        static_assert(fits, "jumper: after the settings, list your starters and modules. A module is a function: void orders(jumper::Registry& app). "
                            "A starter is a jumper::Starter");
        if constexpr (fits) return {detail::listed(list)...};
        else return {};
    }
    template <class I> void give(void* object, bool replaces, std::source_location at) {
        constexpr bool is_one = !detail::is_all<I>;
        static_assert(is_one, "jumper: give one object at a time. For several of one type, call provide once for each");
        using T = detail::object_of<I>;
        static_assert(detail::plain<T>, "jumper: write the plain type in the brackets, without &, * or const");
        constexpr bool is_whole = requires { sizeof(T); };
        static_assert(is_whole, "jumper: include the header of the class in the brackets. A declaration is not enough, because the start looks at the whole object");
        if constexpr (is_one && detail::plain<T> && is_whole) {
            constexpr bool is_open = !detail::hides_collected<detail::class_of<T>>();
            static_assert(is_open, "jumper: derive from this class of the library once, and as a public base class, such as: class Login : public jumper::Middleware");
            const detail::need_row given = detail::need<I>::row();
            if constexpr (is_open) give({given.type, given.tag, object, replaces, at, &detail::image_mark, detail::find_collected<T, true>()});
        }
    }
    template <class I> Application& refuse_temporary() {
        static_assert(detail::never<I>, "jumper: the application keeps a reference to this object. Pass an object that lives until the application has stopped, not a temporary");
        return *this;
    }
    Application(Config config, std::vector<detail::listed> list);
    void give(const detail::given_row& row);
    void* find(detail::type_id type, detail::type_id tag);
    std::unique_ptr<detail::application_state> state_;
};

/// The whole of `main` for a program that the framework runs.
///
///     int main(int argc, char** argv) { return jumper::run(argc, argv, storage, orders); }
///
/// It reads the settings (`jumper::Config::load`), starts the application, waits for a stop request, and stops in order
/// (APP-02). The stop request is SIGTERM or SIGINT, and Ctrl+C or Ctrl+Break on Windows. A request that arrives while the
/// application starts waits: the start goes to its end, and the stop follows at once. A second request ends the process
/// at once with status 1 (CN-06).
///
/// It returns 0 after a stop. After a failed start it prints the report and returns 1 (APP-04). When a stop left a
/// component behind, also the stop inside a failed start, `run` names each one in a report that it writes straight to
/// the standard error output, and not through the log. It gives the log at most one second to write the lines that it
/// still holds, and ends the process at once with status 1 (APP-03). It does not return then, and no destructor of a
/// static object runs, because the thread that is stuck may still use them.
///
/// With one of these as the first argument, it prints JSON to the standard output, starts nothing and opens no port
/// (P-09, CLI-02). Each is a function of `jumper::Application` with the same name:
///
///     --jumper-check        every fault in the wiring and in the settings, as `check()` finds them. It returns 1 when there is one
///     --jumper-graph        the components
///     --jumper-conditions   the starters and the conditions
///     --jumper-schema       every setting that the program knows
///     --jumper-config       the values and where each one comes from
///
/// Every other argument of the form `--key=value` is a setting (CFG-01).
template <class... L> int run(int argc, char** argv, const L&... list) {
    constexpr bool fits = detail::can_be_listed<L...>;
    static_assert(fits, "jumper: after argc and argv, list your starters and modules. A module is a function: void orders(jumper::Registry& app). "
                        "A starter is a jumper::Starter");
    if constexpr (fits) return detail::run(argc, argv, {detail::listed(list)...});
    else return 2;
}

namespace codes {
/// What `Application::start` throws. Its faults say why.
inline constexpr Code startup_failed{"JUMPER-APP-0001"};
/// A start function threw. Details: `component` with its line, and `said` with the text of the exception.
inline constexpr Code start_function_failed{"JUMPER-APP-0002"};
/// A stop did not end in time (APP-03). A fault for a stop function or a listener that was still running has the details
/// `stuck` (the component, with its line) and one `kept` for each component that was left alive for it. A fault for a stop
/// function that was never called has `not_called` in place of `stuck`.
inline constexpr Code stop_incomplete{"JUMPER-APP-0003"};
/// `component<T>()` on an application that does not run, or for a type that nothing or more than one component gives.
inline constexpr Code no_such_component{"JUMPER-APP-0004"};
/// `provide`, `replace` or `start` on an application that already runs. It arrives as a jumper::Error.
inline constexpr Code already_running{"JUMPER-APP-0005"};
/// `replace<I>` for an I that no listed component gives. Details: `wanted`. The fix says to use `provide`.
inline constexpr Code nothing_replaced{"JUMPER-APP-0006"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
