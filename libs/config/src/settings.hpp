// The values of one program and where they come from. For the library's own sources only.
#pragma once

#include <jumper/base/describe.hpp>
#include <jumper/base/error.hpp>
#include <jumper/config/config.hpp>

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace jumper::detail {

// One value, as a source gives it.
struct setting {
    std::string key; // As it was written.
    std::string value;
    std::string source; // `application.yaml:7`, `the command line`.
};

// The key as the library compares it: small letters, and no `-` and `_` inside a part. What stands between brackets
// stays. `Orders.max_Lines` is `orders.maxlines`.
std::string plain_key(std::string_view key);

// Every key and value of one file. A nested key is joined with dots, and an item of a list is `tags[0]`.
// Throws JUMPER-CFG-0005 with the file and the line.
std::map<std::string, setting> read_yaml(std::string_view text, const std::string& file);

struct settings_source {
    bool is_environment = false;            // Its keys are names of variables: `ORDERS_MAXLINES`.
    std::map<std::string, setting> values{}; // By the plain key, or by the name of the variable.
    // The plain key as this source writes it.
    std::string spelled(std::string_view plain) const;
    const setting* find(std::string_view plain) const;
};

struct config_state {
    bool standard = false; // Files and the environment too, and not only what the program gave.
    std::vector<std::pair<std::string, std::string>> arguments;
    std::vector<std::vector<std::pair<std::string, std::string>>> given; // `of` and each `with`.
    std::vector<settings_source> sources;                                // The lowest first.
    std::vector<std::string> profiles;

    void read(); // Fills `sources` and `profiles` from the three above.
    // The value of a key, from the highest source that has it.
    const setting* find(std::string_view plain) const;
};

// Fills the object, and adds one fault for each thing that is wrong. It does not look for unknown keys.
void bind_fields(const config_state& config, const shape& fields, void* object, std::string_view prefix, std::vector<Fault>& faults);

// Whether a key belongs to the settings under a prefix. Both are plain keys.
bool is_under(std::string_view key, std::string_view prefix) noexcept;

// Every key that a part of the program knows. It finds the keys that nobody knows (CFG-04).
class known_keys {
public:
    void add(const shape& fields, std::string_view prefix);
    void add(std::string_view key); // Of a condition.
    void find_unknown(const config_state& config, std::vector<Fault>& faults) const;

private:
    void walk(const shape& type, const std::string& key);
    std::set<std::string> prefixes_;
    std::map<std::string, std::string> keys_; // The plain key, and how a fix writes it. Each index is `[]`.
};

} // namespace jumper::detail
