// Inside the library only.
#pragma once
#include <jumper/application.hpp>
#include <string>
#include <vector>

namespace jumper {

inline constexpr std::size_t nobody = static_cast<std::size_t>(-1);

struct Asked {  // A condition that owns its text
    Condition::Asks asks;
    std::string text, value;
    bool any_value = true, unset_too = false;
    detail::type_id type = nullptr;
};

// A starter, or one component. Both are decided in the same way.
struct Unit {
    std::string name;
    std::size_t starter = nobody;        // Of a component: its starter. nobody for a user's component
    bool is_starter = false;
    std::vector<detail::type_id> gives;  // The component's own class comes first
    std::vector<detail::type_id> needs;
    std::vector<Asked> conditions;
    std::source_location at;
    void (*describe)(Parts&) = nullptr;
};
struct Order { std::string first, second; };

struct detail::List {
    std::vector<Unit> units;
    std::vector<Order> orders;
};

enum class Answer : unsigned char { no, yes, open };

struct Fault { const char* kind; std::string what; std::vector<std::size_t> at; std::string fix; };
struct Reason { Answer holds; std::string because; };

struct Decision {
    std::vector<Unit> units;  // Sorted, so the order of the list in main is gone. Starters come first
    std::vector<Order> orders;
    Properties properties;
    std::vector<Answer> answers;               // One for each unit
    std::vector<std::vector<Reason>> reasons;  // One for each condition of each unit, checked against the final answers
    std::vector<Fault> faults;
};

Decision decide(detail::List, Properties);
std::string name_of(detail::type_id);
std::string place_of(const Unit&);
std::string label_of(const Decision&, std::size_t unit);
std::string question_of(const Asked&);
std::string as_json(const Decision&);
std::string as_text(const Decision&);

}  // namespace jumper
