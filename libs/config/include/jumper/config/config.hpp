// jumper-config: where settings come from, and how they reach a struct. One include for the module (AG-05).
// Contracts: CFG-01 to CFG-07 and CFG-10. CFG-08 and CFG-09 are not in 0.1.
//
// Most of this module is behaviour, and a user writes no code for it:
//   - Sources, lowest first (CFG-01): the defaults in the struct, `application.yaml` beside the program, `application.yaml`
//     in the working folder and in `config/` there, the same for `application-<profile>.yaml`, the environment, the
//     command line as `--key=value`, and the values of a test.
//   - `ORDERS_MAXLINES` in the environment sets `orders.max-lines` (CFG-02). A file may also write `maxLines` or `max_lines`.
//   - A key in a file may be written whole, with its dots: `otel.traces.sampler.arg: 0.1` means the same as the nested
//     form. A key that has a value and also keys below it can only be written whole.
//   - `jumper.profiles.active` names the active profiles. The last one wins (CFG-03). With none, `default` is active.
//   - A duration reads `200ms`, `5s`, `2m`, `1h`, `1d` or `PT1M30S`, and a bare number is milliseconds. A field marked
//     `bytes` reads `512KB` or `10MB`, and a bare number is bytes (CFG-06). A value that the unit of the field cannot hold
//     exactly is refused with JUMPER-CFG-0002: `90m` for a field in hours.
//   - A moment in time reads `2026-12-29T10:15:30Z`, and bytes read Base64, `3q2+7w==`: <jumper/base/describe.hpp> has
//     both forms and what is refused. A file may write either with quotes or without. What is refused has JUMPER-CFG-0002.
//   - A `bool` reads `true`, `on`, `yes` and `1`, and `false`, `off`, `no` and `0`, in small or capital letters. The
//     four words for false also switch off a condition on a property: `jumper::property("mail.enabled")`.
//   - A list reads a YAML list, the keys `tags[0]` and `tags[1]` (`ORDERS_TAGS_0` in the environment), or one value with commas.
//   - A key that nothing knows, under a prefix that a field list knows, stops the start (CFG-04). That holds for a file,
//     for the command line and for the values of a test. A key is known when a field has it, or when a condition names
//     it: `jumper::property("mail.enabled")` beside a struct that is bound to `mail`.
//   - An environment variable that matches no field and no condition is ignored and never stops the start: a platform
//     sets variables of its own, as Kubernetes sets `ORDERS_PORT` for a service with the name `orders`. One that does
//     match is used, whoever set it: `MAIL_ENABLED=false` switches off what asks for `jumper::property("mail.enabled")`.
//   - The settings of a starter or of a component that a condition switched off stay known: a wrong key under their
//     prefix still stops the start, and the schema lists them. Their values are not bound and their rules are not checked.
#pragma once

#include <jumper/base/base.hpp>

#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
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

class Config;

namespace detail {
struct config_state; // The values and their sources. Only the library sees inside.
// Fills `object` through its field list, or throws jumper::Error with every fault.
void bind(const Config& config, const shape& fields, list_mark mark, std::string_view type_name, void* object, std::string_view prefix);
} // namespace detail

/// The settings of one program, read once and never changed. A copy is cheap.
///
///     int main(int argc, char** argv) {
///         const jumper::Config config = jumper::Config::load(argc, argv);
///         const OrderSettings settings = config.bind<OrderSettings>("orders");
///     }
///
/// Inside an application nobody calls `bind`: a module writes `app.settings<OrderSettings>("orders")`, and a component
/// takes `const OrderSettings&` in its constructor.
class Config {
public:
    /// Reads the standard sources in the standard order. `argv` is what `main` received. A file that cannot be read as
    /// YAML throws jumper::Error.
    /// Every argument of the form `--key=value` is a setting, also one that a host meant for itself, and every other
    /// argument is ignored. So a host's own argument is a fault only when its key lies under a prefix that a field list
    /// knows (CFG-04). A host that wants none of that hands over its own pairs with `Config::of`.
    static Config load(int argc = 0, const char* const* argv = nullptr);

    /// Exactly these values and nothing else: no file, no environment, no command line. For a test, so that nothing of
    /// the machine leaks in, and for a host that has its own settings.
    static Config of(std::initializer_list<std::pair<std::string_view, std::string_view>> values);

    /// A copy with these values on top, as the highest source (CFG-01). A profile that they activate loads its files.
    /// `load(argc, argv).with({...})` is for a program that wants its real files and a few values of its own. A test
    /// that needs a second set of values writes `of({...}).with({...})`.
    Config with(std::initializer_list<std::pair<std::string_view, std::string_view>> values) const;

    /// A T with the values under `prefix`. T needs a field list (jumper/base/describe.hpp).
    /// Throws jumper::Error with every fault at once (CFG-05): a value of the wrong type, a broken rule, a missing
    /// required value, and a key under `prefix` that T does not have, with the closest key that it does have (CFG-04).
    /// Each fault names the key, the source and the rule. It shows the value, unless the field is a secret.
    template <class T> T bind(std::string_view prefix, detail::list_mark mark = detail::mark_of<T>()) const {
        constexpr bool has_list = detail::described<T>;
        static_assert(has_list, "jumper: this struct has no field list. Write constexpr auto describe(jumper::type<T>) beside it, "
                                "and include that header here");
        T bound{};
        if constexpr (has_list) detail::bind(*this, detail::shape_of<T>(), mark, detail::type_name<T>(), &bound, prefix);
        return bound;
    }

    /// The active profiles in their order. The last one wins.
    std::vector<std::string> active_profiles() const;

    // The values and their sources as JSON are `jumper::Application::config()`. Only an application knows the field lists,
    // and so which value is a secret (CFG-07).

    /// Not offered. Bind a struct instead: a single key by its name has no type, no rule and no place in the schema.
    template <class... A> std::string get(A&&...) const {
        static_assert(detail::never<A...>, "jumper: settings are not read by key. Describe a struct and write config.bind<T>(\"prefix\"), "
                                           "or app.settings<T>(\"prefix\") in a module");
        return {};
    }

    Config(const Config&) noexcept;
    Config(Config&&) noexcept;
    Config& operator=(const Config&) noexcept;
    Config& operator=(Config&&) noexcept;
    ~Config();

    const detail::config_state& state() const noexcept; // For the library.

private:
    struct State;
    explicit Config(std::shared_ptr<const State> state) noexcept;
    std::shared_ptr<const State> state_;
};

namespace codes {
// Each fault carries its facts as details (jumper::Fault::Detail), so a test reads no text. A secret value is `******`.

/// A key under a known prefix that nothing knows (CFG-04). Details: `key`, `source` (with file and line) and `closest`
/// (the nearest known key, which the fix also names).
inline constexpr Code unknown_key{"JUMPER-CFG-0001"};
/// A value that cannot be read as the type of its field (CFG-05, CFG-06). Details: `key`, `value`, `source` and `type`.
inline constexpr Code unreadable_value{"JUMPER-CFG-0002"};
/// A value that breaks a rule of its field (CFG-05). Details: `key`, `value`, `source` and `rule`, as `at_least(1)`.
inline constexpr Code broken_rule{"JUMPER-CFG-0003"};
/// A required value that no source gives. Details: `key`.
inline constexpr Code missing_value{"JUMPER-CFG-0004"};
/// A settings file that cannot be read as YAML, or a location that was named and does not exist. Details: `source`.
inline constexpr Code unreadable_file{"JUMPER-CFG-0005"};
/// What `Config::bind` throws. Its faults are the codes above.
inline constexpr Code settings_refused{"JUMPER-CFG-0006"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
