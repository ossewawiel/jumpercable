#include "settings.hpp"

#include "base/src/text.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
extern char** environ;
#endif

namespace jumper {

struct Config::State : detail::config_state {};

namespace detail {
namespace {

#if defined(_WIN32)
std::string in_utf8(const wchar_t* text, int size) {
    const int needed = WideCharToMultiByte(CP_UTF8, 0, text, size, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, size, out.data(), needed, nullptr, nullptr);
    return out;
}
#endif

std::map<std::string, setting> read_environment() {
    std::map<std::string, setting> out;
    const auto add = [&out](std::string_view line) {
        const std::size_t sign = line.find('=');
        if (sign == std::string_view::npos || sign == 0) return;
        std::string name(line.substr(0, sign));
        std::string shown = "the environment variable " + name;
        std::string by = name;
#if defined(_WIN32)
        for (char& letter : by) // Windows does not tell capital letters from small ones here.
            if (letter >= 'a' && letter <= 'z') letter = static_cast<char>(letter - 'a' + 'A');
#endif
        out.try_emplace(std::move(by), setting{std::move(name), std::string(line.substr(sign + 1)), std::move(shown)});
    };
#if defined(_WIN32)
    wchar_t* const all = GetEnvironmentStringsW();
    if (all == nullptr) return out;
    for (const wchar_t* line = all; *line != L'\0';) {
        const int size = lstrlenW(line);
        add(in_utf8(line, size));
        line += size + 1;
    }
    FreeEnvironmentStringsW(all);
#else
    for (char** line = environ; line != nullptr && *line != nullptr; ++line) add(*line);
#endif
    return out;
}

std::filesystem::path folder_of_program() {
#if defined(_WIN32)
    std::wstring name(32768, L'\0');
    name.resize(GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size())));
    return std::filesystem::path(name).parent_path();
#else
    std::error_code none;
    return std::filesystem::read_symlink("/proc/self/exe", none).parent_path();
#endif
}

std::vector<std::filesystem::path> folders() {
    std::error_code none;
    const std::filesystem::path here = std::filesystem::current_path(none);
    std::vector<std::filesystem::path> out;
    const std::filesystem::path program = folder_of_program();
    if (!program.empty() && program != here) out.push_back(program);
    out.push_back(here);
    out.push_back(here / "config");
    return out;
}

void add_files(const std::string& name, std::vector<settings_source>& to) {
    for (const std::filesystem::path& folder : folders()) {
        const std::filesystem::path file = folder / name;
        std::error_code none;
        if (!std::filesystem::is_regular_file(file, none)) continue;
        std::ifstream in(file, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::u8string shown = file.generic_u8string();
        const std::string shown_name(shown.begin(), shown.end());
        if (!in) {
            Fault fault{codes::unreadable_file, "the settings file " + shown_name + " cannot be read.", {}, shown_name, {{"source", shown_name, shown_name}}};
            throw Error(codes::unreadable_file, fault.reason, {fault});
        }
        to.push_back({false, read_yaml(text, shown_name)});
    }
}

using pairs = std::vector<std::pair<std::string, std::string>>;
pairs copied(std::initializer_list<std::pair<std::string_view, std::string_view>> values) {
    pairs out;
    for (const auto& [key, value] : values) out.emplace_back(key, value);
    return out;
}
settings_source from_pairs(const pairs& all, const std::string& name) {
    settings_source out;
    for (const auto& [key, value] : all) out.values.insert_or_assign(plain_key(key), setting{key, value, name}); // The last one wins.
    return out;
}

std::string variable_name(std::string_view plain) {
    std::string out;
    for (const char letter : plain) {
        if (letter == ']') continue;
        if (letter == '.' || letter == '[') out += '_';
        else out += letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
    }
    return out;
}

std::vector<std::string> parts_of(std::string_view text) {
    std::vector<std::string> out;
    while (!text.empty()) {
        const std::size_t comma = std::min(text.find(','), text.size());
        std::string_view part = text.substr(0, comma);
        while (part.starts_with(' ')) part.remove_prefix(1);
        while (part.ends_with(' ')) part.remove_suffix(1);
        if (!part.empty()) out.emplace_back(part);
        text.remove_prefix(std::min(comma + 1, text.size()));
    }
    return out;
}

} // namespace

std::string plain_key(std::string_view key) {
    std::string out;
    bool inside = false; // `tags[-1]` is not `tags[1]`.
    for (const char letter : key) {
        if (letter == '[' || letter == ']') inside = letter == '[';
        if (inside || (letter != '-' && letter != '_')) out += lowered(letter);
    }
    return out;
}

std::string settings_source::spelled(std::string_view plain) const { return is_environment ? variable_name(plain) : std::string(plain); }
const setting* settings_source::find(std::string_view plain) const {
    const auto found = values.find(spelled(plain));
    return found != values.end() ? &found->second : nullptr;
}
const setting* config_state::find(std::string_view plain) const {
    for (auto source = sources.rbegin(); source != sources.rend(); ++source)
        if (const setting* const found = source->find(plain)) return found;
    return nullptr;
}

void config_state::read() {
    std::vector<settings_source> above;
    if (standard) {
        above.push_back({true, read_environment()});
        above.push_back(from_pairs(arguments, "the command line"));
    }
    for (const pairs& one : given) above.push_back(from_pairs(one, "a value that the program gives"));

    sources.clear();
    if (standard) add_files("application.yaml", sources);
    const std::size_t files = sources.size();
    sources.insert(sources.end(), above.begin(), above.end());
    const setting* const active = find("jumper.profiles.active");
    profiles = active != nullptr ? parts_of(active->value) : std::vector<std::string>{};
    if (profiles.empty()) profiles = {"default"};
    if (!standard) return;
    std::vector<settings_source> of_profiles;
    for (const std::string& profile : profiles) {
        // The name becomes a part of a file name, so it is one plain word.
        const auto is_plain = [](char letter) { return hex_digit(letter) >= 0 || (lowered(letter) >= 'a' && lowered(letter) <= 'z') || letter == '-' || letter == '_'; };
        if (!std::all_of(profile.begin(), profile.end(), is_plain)) {
            Fault fault{codes::unreadable_value, "the name of a profile is letters, digits, - and _.", {}, active != nullptr ? active->source : std::string{},
                        {{"key", "jumper.profiles.active", {}}, {"value", profile, {}}, {"source", active != nullptr ? active->source : std::string{}, {}}, {"type", "text", {}}}};
            throw Error(codes::settings_refused, fault.reason, {fault});
        }
        add_files("application-" + profile + ".yaml", of_profiles);
    }
    sources.insert(sources.begin() + static_cast<std::ptrdiff_t>(files), of_profiles.begin(), of_profiles.end());
}

// `Config` has no door for the library, and `bind` is no friend of it. A member of a class may be named in an explicit
// instantiation whatever its access is ([temp.spec.general]), so this one line opens it. See thin-slice.md, header faults.
const config_state& through_the_door(const Config& config);
template <auto Member> struct config_door {
    friend const config_state& through_the_door(const Config& config) { return *(config.*Member); }
};

} // namespace detail

template struct detail::config_door<&Config::state_>;
const detail::config_state& detail::state_of(const Config& config) { return through_the_door(config); }

Config::Config(std::shared_ptr<const State> state) noexcept : state_(std::move(state)) {}
Config::Config(const Config&) noexcept = default;
Config::Config(Config&& other) noexcept : state_(other.state_) {} // A copy: a Config is never empty.
Config& Config::operator=(const Config&) noexcept = default;
Config& Config::operator=(Config&& other) noexcept {
    state_ = other.state_;
    return *this;
}
Config::~Config() = default;

Config Config::load(int argc, const char* const* argv) {
    auto made = std::make_shared<State>();
    made->standard = true;
    for (int at = 1; at < argc; ++at) {
        const std::string_view argument = argv[at];
        const std::size_t sign = argument.find('=');
        if (!argument.starts_with("--") || sign == std::string_view::npos || sign == 2) continue;
        made->arguments.emplace_back(argument.substr(2, sign - 2), argument.substr(sign + 1));
    }
    made->read();
    return Config(std::move(made));
}
Config Config::of(std::initializer_list<std::pair<std::string_view, std::string_view>> values) {
    auto made = std::make_shared<State>();
    made->given.push_back(detail::copied(values));
    made->read();
    return Config(std::move(made));
}
Config Config::with(std::initializer_list<std::pair<std::string_view, std::string_view>> values) const {
    auto made = std::make_shared<State>(*state_);
    made->given.push_back(detail::copied(values));
    made->read();
    return Config(std::move(made));
}
std::vector<std::string> Config::active_profiles() const { return state_->profiles; }

} // namespace jumper
