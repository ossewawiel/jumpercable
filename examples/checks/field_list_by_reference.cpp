// A field list that is a constant of its own: `describe` hands it over by reference, or as a const value. The usual form is
// `constexpr auto describe(...)`, and the headers read every form that gives the list. Each check that a header makes of
// the fields has a line here, so a check that sees only the usual form stops the build.
#include <jumper/sql/sql.hpp>
#include <jumper/web/web.hpp>

#include <string>
#include <vector>

namespace {

struct Row {
    long long id = 0;
    std::string customer;
};
inline constexpr auto row_list = jumper::fields(jumper::field<&Row::id>(), jumper::field<&Row::customer>());
constexpr const auto& describe(jumper::type<Row>) { return row_list; }

struct Search {
    std::string customer;
    std::vector<int> years;
};
inline constexpr auto search_list = jumper::fields(jumper::field<&Search::customer>(), jumper::field<&Search::years>());
constexpr const auto& describe(jumper::type<Search>) { return search_list; }

class RowApi {
public:
    explicit RowApi(jumper::SqlClient& db) : db_(db) {}
    std::vector<Row> search(jumper::Query<Search> search) { return db_.sql("select id, customer from rows where customer = :customer").param_source(search.value).query<Row>().list(); }

private:
    jumper::SqlClient& db_;
};

} // namespace

void rows_api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<RowApi>& r) { r.route<"GET /rows">(&RowApi::search); });
}
