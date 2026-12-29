// The two additions as a user would write them. See additions.py.
#include <jumper/web/web.hpp>

#include <chrono>
#include <string>

struct Report {
    std::string text;
};
constexpr auto describe(jumper::type<Report>) { return jumper::fields(jumper::field<&Report::text>()); }

class ReportApi {
public:
    Report slow();
    Report add(long long id) {
        if (id == 7) throw jumper::Problem{409, "the report is there already"}.with_member("existing", "/reports/7");
        return {};
    }
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<ReportApi>& r) {
        r.route<"GET /reports/slow">(&ReportApi::slow).time_limit(std::chrono::seconds{25});
        r.route<"PUT /reports/{id}">(&ReportApi::add);
    });
}
