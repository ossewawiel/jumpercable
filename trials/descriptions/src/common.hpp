// Shared by the readers. Never seen by a user.
#pragma once
#include <jumper/readers.hpp>

#include <string>

namespace jumper::detail {

// Calls use with a reference to the number that is really there.
template <class Use> auto with_number(kind what, void* p, Use&& use) {
    switch (what) {
        case kind::short_int: return use(*static_cast<short*>(p));
        case kind::normal_int: return use(*static_cast<int*>(p));
        case kind::long_int: return use(*static_cast<long*>(p));
        case kind::long_long_int: return use(*static_cast<long long*>(p));
        case kind::unsigned_short: return use(*static_cast<unsigned short*>(p));
        case kind::unsigned_int: return use(*static_cast<unsigned*>(p));
        case kind::unsigned_long: return use(*static_cast<unsigned long*>(p));
        case kind::unsigned_long_long: return use(*static_cast<unsigned long long*>(p));
        case kind::float_number: return use(*static_cast<float*>(p));
        default: return use(*static_cast<double*>(p));
    }
}
inline bool is_number(kind what) { return what >= kind::short_int && what <= kind::double_number; }
inline bool is_whole(kind what) { return what >= kind::short_int && what <= kind::unsigned_long_long; }

// One field name, three spellings: time_to_pay in SQL, time-to-pay in settings, timeToPay in JSON.
using spelling = std::string (*)(std::string_view);
constexpr char upper(char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }
inline std::string dashes(std::string_view name) {
    std::string out(name);
    for (char& c : out) if (c == '_') c = '-';
    return out;
}
inline bool is_camel_of(std::string_view key, std::string_view name) {
    std::size_t k = 0;
    for (std::size_t n = 0; n < name.size(); ++n) {
        const bool up = name[n] == '_' && n + 1 < name.size() && n > 0;
        if (up) ++n;
        const char want = up ? upper(name[n]) : name[n];
        if (k == key.size() || key[k++] != want) return false;
    }
    return k == key.size();
}
inline std::string camel(std::string_view name) {
    std::string out;
    for (std::size_t n = 0; n < name.size(); ++n) {
        const bool up = name[n] == '_' && n + 1 < name.size() && n > 0;
        if (up) ++n;
        out += up ? upper(name[n]) : name[n];
    }
    return out;
}

bool parse_text(const shape&, void* p, std::string_view text);  // Any single value. False if it does not fit
std::string print_text(const shape&, const void* p);

// Checks the rules of one field. Gives the first rule that it breaks, in words, or nothing.
std::string broken_rule(const member&, const void* p);

// One step on the way to a value. It lives on the stack, and becomes words only when something is wrong.
struct place {
    const place* above;
    std::string_view name;  // Empty for an item of a list
    std::size_t index = 0;
};
std::string words(const place*, spelling);

// Checks every rule in an object. Inside a secret, every value is hidden.
void check_rules(const shape&, const void* object, const place* here, spelling, std::string_view source, bool hidden, std::vector<fault>&);

}  // namespace jumper::detail
