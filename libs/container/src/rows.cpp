#include "rows.hpp"

#include "base/src/fields.hpp"

namespace jumper::detail {

std::size_t writer::component(const component_row& row) {
    rows::item made;
    made.self = row.self;
    made.at = row.at;
    made.image = row.image;
    made.starter = starter_;
    made.needs = row.needs;
    made.need_count = row.need_count;
    made.make = row.make;
    made.destroy = row.destroy;
    made.collected_in = row.collected_in;
    list_->items.push_back(std::move(made));
    return list_->items.size() - 1;
}
std::size_t writer::settings(const settings_row& row) {
    rows::item made;
    made.self = row.self;
    made.at = row.at;
    made.image = row.image;
    made.starter = starter_;
    made.make_settings = row.make;
    made.destroy = row.destroy;
    made.settings = rows::bound{row.fields, row.mark, std::string(row.prefix)};
    list_->items.push_back(std::move(made));
    return list_->items.size() - 1;
}
std::size_t writer::check(const check_row& row) {
    list_->checks.push_back({starter_, row, {}});
    return is_check | (list_->checks.size() - 1);
}
void writer::gives(std::size_t row, type_id interface_type, void* (*cast)(void* object) noexcept) { list_->items.at(row).gives.emplace_back(interface_type, cast); }
void writer::tag(std::size_t row, type_id tag) { list_->items.at(row).tag = tag; }
void writer::when(std::size_t row, const condition_row& condition) {
    if (condition.asks == condition_row::asks_kind::present || condition.asks == condition_row::asks_kind::missing)
        not_in_the_slice("a condition with jumper::present or jumper::missing");
    if (row == whole_starter) list_->starters.at(starter_).conditions.push_back(condition);
    else if ((row & is_check) != 0) list_->checks.at(row & ~is_check).conditions.push_back(condition);
    else list_->items.at(row).conditions.push_back(condition);
}
void writer::phase(std::size_t row, Phase phase) { list_->items.at(row).phase = phase; }
void writer::on_start(std::size_t row, const kept_call& step) { list_->items.at(row).starts.push_back(step); }
void writer::on_stop(std::size_t row, const kept_call& step, std::chrono::milliseconds limit) { list_->items.at(row).stops.emplace_back(step, limit); }
void writer::listens(std::size_t row, type_id event, const kept_call& listener) { list_->items.at(row).listeners.emplace_back(event, listener); }
// `writer::default_for` and `writer::order` are not in the thin slice: a program that needs them does not link.

std::string place_of(const std::source_location& at) {
    const std::string_view file = at.file_name();
    const std::size_t slash = file.find_last_of("/\\");
    return std::string(slash == std::string_view::npos ? file : file.substr(slash + 1)) + ":" + std::to_string(at.line());
}
std::string name_of(const rows::item& item) { return std::string(item.self->name); }

} // namespace jumper::detail
