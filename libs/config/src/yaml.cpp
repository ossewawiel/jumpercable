// Reads a settings file with libyaml, as events. A settings file holds texts, lists and nested keys. Anchors, tags and
// several documents have no use there and are refused, so a small file cannot unfold into a large one.
#include "settings.hpp"

#include <yaml.h>

#include <memory>

namespace jumper::detail {
namespace {

class reader {
public:
    reader(std::string_view text, const std::string& file) : file_(file) {
        if (yaml_parser_initialize(&parser_) == 0) throw std::bad_alloc();
        yaml_parser_set_input_string(&parser_, reinterpret_cast<const unsigned char*>(text.data()), text.size());
    }
    ~reader() {
        yaml_event_delete(&event_);
        yaml_parser_delete(&parser_);
    }
    reader(const reader&) = delete;
    reader& operator=(const reader&) = delete;

    std::map<std::string, setting> read() {
        next(); // The stream starts.
        next();
        if (event_.type == YAML_STREAM_END_EVENT) return std::move(out_);
        next(); // The document has started.
        const bool is_empty = event_.type == YAML_SCALAR_EVENT && says_nothing();
        if (event_.type != YAML_MAPPING_START_EVENT && !is_empty) refuse("the file does not hold `key: value` lines");
        value("", 0);
        next();
        next();
        if (event_.type != YAML_STREAM_END_EVENT) refuse("the file holds more than one document");
        return std::move(out_);
    }

private:
    static constexpr int most_nested = 64;

    [[noreturn]] void refuse(const std::string& why, std::size_t line) const {
        const std::string where = file_ + ":" + std::to_string(line);
        Fault fault{codes::unreadable_file, "the settings file cannot be read: " + why + ".", {}, where, {}};
        fault.details.push_back({"source", where, where});
        const std::string reason = where + ": " + fault.reason;
        throw Error(codes::unreadable_file, reason, {std::move(fault)});
    }
    [[noreturn]] void refuse(const std::string& why) const { refuse(why, event_.start_mark.line + 1); }

    void next() {
        yaml_event_delete(&event_);
        if (yaml_parser_parse(&parser_, &event_) == 0)
            refuse(parser_.problem != nullptr ? parser_.problem : "it is no YAML", parser_.problem_mark.line + 1);
        if (event_.type == YAML_ALIAS_EVENT) refuse("an alias has no use in a settings file");
    }
    // A key without a value, `~` or `null`: as if the line were not there.
    bool says_nothing() const {
        const auto& scalar = event_.data.scalar;
        const std::string_view text(reinterpret_cast<const char*>(scalar.value), scalar.length);
        return scalar.style == YAML_PLAIN_SCALAR_STYLE && (text.empty() || text == "~" || text == "null");
    }
    static bool is_marked(const yaml_char_t* anchor, const yaml_char_t* tag) { return anchor != nullptr || tag != nullptr; }

    // The event at hand begins a value. Afterwards the event at hand is its last one.
    void value(const std::string& key, int depth) {
        if (depth > most_nested) refuse("the keys are nested too deep");
        if (event_.type == YAML_SCALAR_EVENT) {
            const auto& scalar = event_.data.scalar;
            if (is_marked(scalar.anchor, scalar.tag)) refuse("an anchor or a tag has no use in a settings file");
            if (says_nothing()) return;
            put(key, std::string(reinterpret_cast<const char*>(scalar.value), scalar.length));
        } else if (event_.type == YAML_MAPPING_START_EVENT) {
            if (is_marked(event_.data.mapping_start.anchor, event_.data.mapping_start.tag)) refuse("an anchor or a tag has no use in a settings file");
            for (next(); event_.type != YAML_MAPPING_END_EVENT; next()) {
                if (event_.type != YAML_SCALAR_EVENT) refuse("a key is a text");
                const std::string name(reinterpret_cast<const char*>(event_.data.scalar.value), event_.data.scalar.length);
                if (name.empty()) refuse("a key is empty");
                next();
                value(key.empty() ? name : key + "." + name, depth + 1);
            }
        } else if (event_.type == YAML_SEQUENCE_START_EVENT) {
            if (is_marked(event_.data.sequence_start.anchor, event_.data.sequence_start.tag)) refuse("an anchor or a tag has no use in a settings file");
            std::size_t place = 0;
            for (next(); event_.type != YAML_SEQUENCE_END_EVENT; next()) value(key + "[" + std::to_string(place++) + "]", depth + 1);
        }
    }
    void put(const std::string& key, std::string text) {
        const std::string where = file_ + ":" + std::to_string(event_.start_mark.line + 1);
        if (!out_.try_emplace(plain_key(key), setting{key, std::move(text), where}).second) refuse("the key `" + key + "` is there twice");
    }

    std::string file_;
    yaml_parser_t parser_{};
    yaml_event_t event_{};
    std::map<std::string, setting> out_;
};

} // namespace

std::map<std::string, setting> read_yaml(std::string_view text, const std::string& file) { return reader(text, file).read(); }

} // namespace jumper::detail
