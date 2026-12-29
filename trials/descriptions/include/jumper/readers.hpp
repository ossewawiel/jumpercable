// What a user calls. C++20. Each function hands the table over to code in src/.
#pragma once
#include <jumper/describe.hpp>

namespace jumper {

// Where it went wrong, what stood there, where that came from, and what was expected. A secret value is never kept.
struct fault { std::string where, value, source, expected; };

struct setting { std::string key, value, source; };
struct column { std::string name, type; };  // The type by its PostgreSQL name
using cells = std::vector<std::optional<std::string_view>>;

namespace detail {
std::vector<fault> read_json(const shape&, void* object, const std::string& body);
std::string write_json(const shape&, const void* object);
std::vector<fault> bind(const shape&, void* object, std::string_view prefix, std::span<const setting>);
std::vector<fault> check_columns(const shape&, std::span<const column>);
std::vector<fault> read_row(const shape&, void* object, std::span<const column>, const cells&);
}  // namespace detail

template <class T> std::vector<fault> read_json(T& object, const std::string& body) { return detail::read_json(shape_of<T>(), &object, body); }
template <class T> std::string write_json(const T& object) { return detail::write_json(shape_of<T>(), &object); }
template <class T> std::vector<fault> bind(T& object, std::string_view prefix, std::span<const setting> settings) {
    return detail::bind(shape_of<T>(), &object, prefix, settings);
}
template <class T> std::vector<fault> check_columns(std::span<const column> columns) { return detail::check_columns(shape_of<T>(), columns); }
template <class T> std::vector<fault> read_row(T& object, std::span<const column> columns, const cells& row) {
    return detail::read_row(shape_of<T>(), &object, columns, row);
}

}  // namespace jumper
