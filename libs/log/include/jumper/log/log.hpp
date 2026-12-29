// jumper-log: the logging of one application. One include for the module (AG-05).
// Contracts: OPS-04 and OPS-05 need it. The lines themselves are judged with jumper-telemetry and jumper-ops.
//
//     class Billing {
//     public:
//         Billing(Store& store, jumper::Logger& log);                 // app.add<Billing>(jumper::deps<Store, jumper::Logger>{});
//         void bill(long long id) { log_.info("billing order {order} for {}", id, customer); }
//     };
//
// Rules:
//   - A component asks for a `jumper::Logger` in `jumper::deps`, and gets its own. Its name is the name of the class,
//     with dots: `shop::Billing` logs as `shop.Billing`. An unnamed namespace and the arguments of a template are left
//     out of the name. There is no global logger (P-11, TST-03). Code that is no component, such as a free function,
//     takes a `jumper::Logger&` as a parameter from the component that calls it. Code that needs a name of its own
//     takes a `jumper::Logs&` and calls `logger(name)`. A test passes `jumper::Logger::none()`.
//   - `{}` stands for the next value. `{name}` does the same, and the value is also a field of the line with that name,
//     so a JSON line carries it apart from the text. A name starts with a letter, and a message uses it once. There is no
//     `{0}`: the values come in the order of the placeholders. The line itself owns the names `time`, `level`, `logger`,
//     `message`, `thread`, `trace_id` and `span_id`.
//   - A value is a number, a bool, a text, a `std::chrono` duration or an exception. A duration prints as the settings
//     read it: `250ms`. An exception prints what it says, which for a `jumper::Error` is its code and its reason. The
//     line gets no field for the type or the code of an exception: pass `error.code().text()` under a name of its own
//     where a tool must find it. The message is a string literal, and the compiler counts its placeholders.
//   - A log call never throws, and it never waits for a slow output. When the output cannot keep up, lines are dropped
//     and counted (OPS-03), and the log writes one line of its own with the number when the output keeps up again.
//   - Levels are set by name, as in Spring: `logging.level.shop=debug` covers `shop.Billing`, and `logging.level.root`
//     covers what nothing else names.
//   - A line carries the trace identifier of the work that writes it, without any code (OPS-04): of a request, and of
//     any other work that runs under a context with a trace. It does not carry the name of the work. Pass
//     `jumper::Context::current().name()` as a value where a line needs it.
//   - The framework never logs a value that a field list marks as `secret`. A value that you pass yourself is printed.
//   - The lines go to the standard output, one line each, also when the application is a guest in another program.
//     `logging.level.root=off` makes it silent, but for the line that says that a level was changed over HTTP.
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <exception>
#include <optional>
#include <string_view>
#include <type_traits>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

/// From the most detail to the least. `off` writes nothing.
enum class Level : unsigned char { trace, debug, info, warn, error, off };

namespace detail {

void the_message_needs_one_placeholder_for_each_value(); // Never defined. Its name is the compiler's message.
void a_placeholder_is_written_as_two_braces_with_an_optional_name_between_them();
void the_name_in_a_placeholder_starts_with_a_letter_and_there_is_no_placeholder_with_a_number();
void a_message_uses_the_name_of_a_placeholder_once();
void this_name_belongs_to_the_log_line_itself_so_choose_another_name_for_the_placeholder();
void a_message_takes_at_most_sixteen_named_values();

constexpr bool starts_a_name(char letter) noexcept { return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || letter == '_'; }
constexpr bool continues_a_name(char letter) noexcept { return starts_a_name(letter) || (letter >= '0' && letter <= '9') || letter == '.'; }

// How many values the message takes. "{{" and "}}" stand for one brace each.
constexpr std::size_t placeholders_in(std::string_view message) {
    constexpr std::string_view taken[] = {"time", "level", "logger", "message", "thread", "trace_id", "span_id"};
    std::array<std::string_view, 16> names{};
    std::size_t named = 0, count = 0;
    for (std::size_t at = 0; at < message.size(); ++at) {
        const char letter = message[at];
        const bool doubled = at + 1 < message.size() && message[at + 1] == letter;
        if (letter == '{' && doubled) {
            ++at;
        } else if (letter == '{') {
            const std::size_t close = message.find('}', at);
            if (close == std::string_view::npos) a_placeholder_is_written_as_two_braces_with_an_optional_name_between_them();
            const std::string_view name = message.substr(at + 1, close - at - 1);
            for (const char inside : name)
                if (!continues_a_name(inside)) a_placeholder_is_written_as_two_braces_with_an_optional_name_between_them();
            if (!name.empty()) {
                if (!starts_a_name(name.front())) the_name_in_a_placeholder_starts_with_a_letter_and_there_is_no_placeholder_with_a_number();
                for (const std::string_view one : taken)
                    if (one == name) this_name_belongs_to_the_log_line_itself_so_choose_another_name_for_the_placeholder();
                for (std::size_t earlier = 0; earlier < named; ++earlier)
                    if (names[earlier] == name) a_message_uses_the_name_of_a_placeholder_once();
                if (named == names.size()) a_message_takes_at_most_sixteen_named_values();
                names[named++] = name;
            }
            ++count;
            at = close;
        } else if (letter == '}' && doubled) {
            ++at;
        } else if (letter == '}') {
            a_placeholder_is_written_as_two_braces_with_an_optional_name_between_them();
        }
    }
    return count;
}

// The text of a log call, checked while it compiles.
template <class... A> class log_message {
public:
    template <std::size_t N> consteval log_message(const char (&message)[N]) : text_(message, N - 1) {
        if (placeholders_in(text_) != sizeof...(A)) the_message_needs_one_placeholder_for_each_value();
    }
    constexpr std::string_view text() const noexcept { return text_; }

private:
    std::string_view text_;
};

// One value of a log line. A text is only looked at during the call.
struct log_value {
    enum class value_kind : unsigned char { none, whole, natural, real, truth, text, time };
    value_kind kind = value_kind::none;
    long long whole = 0; // time: nanoseconds
    unsigned long long natural = 0;
    double real = 0;
    std::string_view text{};
};
template <class V> inline constexpr bool is_log_duration = false;
template <class R, class P> inline constexpr bool is_log_duration<std::chrono::duration<R, P>> = true;
// A wide or a UTF character is no text here and no number either.
template <class V>
inline constexpr bool is_other_character = std::is_same_v<V, wchar_t> || std::is_same_v<V, char8_t> || std::is_same_v<V, char16_t> || std::is_same_v<V, char32_t>;
template <class V>
inline constexpr bool can_be_logged = (std::is_arithmetic_v<V> && !is_other_character<V>) || is_log_duration<V> || std::is_base_of_v<std::exception, V> ||
                                      (std::is_convertible_v<const V&, std::string_view> && !std::is_null_pointer_v<V>); // `nullptr` is no text.
template <class V> log_value log_value_of(const V& value) noexcept {
    log_value out;
    if constexpr (std::is_same_v<V, bool>) {
        out.kind = log_value::value_kind::truth;
        out.natural = value ? 1 : 0;
    } else if constexpr (std::is_same_v<V, char>) { // One letter, not its number.
        out.kind = log_value::value_kind::text;
        out.text = std::string_view(&value, 1);
    } else if constexpr (std::is_floating_point_v<V>) {
        out.kind = log_value::value_kind::real;
        out.real = static_cast<double>(value);
    } else if constexpr (std::is_integral_v<V> && std::is_signed_v<V>) {
        out.kind = log_value::value_kind::whole;
        out.whole = static_cast<long long>(value);
    } else if constexpr (std::is_integral_v<V>) {
        out.kind = log_value::value_kind::natural;
        out.natural = static_cast<unsigned long long>(value);
    } else if constexpr (is_log_duration<V>) {
        out.kind = log_value::value_kind::time;
        out.whole = static_cast<long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(value).count());
    } else if constexpr (std::is_base_of_v<std::exception, V>) {
        const char* const said = value.what();
        out.kind = log_value::value_kind::text;
        out.text = said ? std::string_view(said) : std::string_view("(null)");
    } else if constexpr (std::is_pointer_v<std::decay_t<V>>) { // A `const char*` may be null.
        const char* const pointed = value;
        out.kind = log_value::value_kind::text;
        out.text = pointed ? std::string_view(pointed) : std::string_view("(null)");
    } else if constexpr (std::is_convertible_v<const V&, std::string_view>) {
        out.kind = log_value::value_kind::text;
        out.text = std::string_view(value);
    }
    return out;
}

struct logger_state; // Only the library sees inside.

} // namespace detail

/// Writes the lines of one component. Ask for it in `jumper::deps<..., jumper::Logger>{}`, take a `jumper::Logger&` in
/// the constructor, and keep the reference. Every call may come from any thread. No call throws, and none waits for the
/// output.
///
///     log.info("placed order {order} with {lines} lines", order.id, order.lines.size());
///     log.error("order {order} was not saved: {}", id, failure);
class Logger {
public:
    template <class... A> void trace(detail::log_message<std::type_identity_t<A>...> message, const A&... values) const noexcept { write(Level::trace, message.text(), values...); }
    template <class... A> void debug(detail::log_message<std::type_identity_t<A>...> message, const A&... values) const noexcept { write(Level::debug, message.text(), values...); }
    template <class... A> void info(detail::log_message<std::type_identity_t<A>...> message, const A&... values) const noexcept { write(Level::info, message.text(), values...); }
    template <class... A> void warn(detail::log_message<std::type_identity_t<A>...> message, const A&... values) const noexcept { write(Level::warn, message.text(), values...); }
    template <class... A> void error(detail::log_message<std::type_identity_t<A>...> message, const A&... values) const noexcept { write(Level::error, message.text(), values...); }

    /// True when a line of this level would be written now. Ask before work that is only done for the line.
    bool enabled(Level level) const noexcept;

    /// A logger that writes nothing, for a unit test that builds a class by hand.
    static Logger& none() noexcept;

    explicit Logger(detail::logger_state& state) noexcept : state_(&state) {} // For the library.
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

private:
    template <class... A> void write(Level level, std::string_view message, const A&... values) const noexcept {
        constexpr bool fit = (detail::can_be_logged<A> && ...);
        static_assert(fit, "jumper: a log value is a number, a bool, a text, a std::chrono duration or an exception. Turn anything else into a text first, "
                           "for example with std::to_string");
        if constexpr (fit) {
            if (!enabled(level)) return;
            const detail::log_value list[] = {detail::log_value_of(values)..., detail::log_value{}};
            write_line(level, message, list, sizeof...(A));
        }
    }
    void write_line(Level level, std::string_view message, const detail::log_value* values, std::size_t count) const noexcept;
    detail::logger_state* state_;
};

/// The level that was set on one logger, if any, and the level that it uses.
struct LoggerLevels {
    std::optional<Level> configured;
    Level effective = Level::info;
};

namespace detail {
struct logs_state; // Only the library sees inside.
} // namespace detail

/// The loggers of one application. It is a component: take a `jumper::Logs&` where code needs a logger with a name of its
/// own, or where levels change while the program runs (OPS-05). Every call is safe from any thread.
class Logs final {
public:
    /// The logger with this name, made on first use. Names form a tree by their dots, and `root` is its top. The
    /// reference is good until the application is destroyed.
    Logger& logger(std::string_view name);

    /// Sets the level of a logger and of everything below it that has no level of its own. `std::nullopt` takes the
    /// level away again, and the logger follows its parent.
    void set_level(std::string_view name, std::optional<Level> level);

    /// The levels of one logger. Nothing, when no logger and no level with this name exists.
    std::optional<LoggerLevels> levels(std::string_view name) const;

    explicit Logs(detail::logs_state& state) noexcept : state_(&state) {} // For the library.
    Logs(const Logs&) = delete;
    Logs& operator=(const Logs&) = delete;

private:
    detail::logs_state* state_;
};

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
