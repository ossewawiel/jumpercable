"""Writes one file with N routes, to measure what a route costs to compile. Usage: make.py <routes> <file> [shared]

Every fifth route has a struct of its own for the body and one for the query, so their field lists are compiled too.
With `shared`, every route uses the same two structs: that shows the cost of the routes alone.
With 0 routes the file only includes the header: that is the cost of the include.
"""
import sys

count, target, shared = int(sys.argv[1]), sys.argv[2], len(sys.argv) > 3
out = ["#include <jumper/web/web.hpp>", "#include <optional>", "#include <string>", "#include <vector>", ""]
for at in range(1 if shared and count else (count + 4) // 5):
    out += [f"struct Item{at} {{ long long id = 0; std::string name; std::vector<std::string> tags; int count = 1; }};",
            f"constexpr auto describe(jumper::type<Item{at}>) {{ using namespace jumper; return fields(field<&Item{at}::id>(), field<&Item{at}::name>(not_empty), field<&Item{at}::tags>(), field<&Item{at}::count>(at_least(1))); }}",
            f"struct Search{at} {{ std::optional<std::string> name; int page_size = 20; }};",
            f"constexpr auto describe(jumper::type<Search{at}>) {{ using namespace jumper; return fields(field<&Search{at}::name>(), field<&Search{at}::page_size>(at_least(1))); }}"]
out += ["class Api {", "public:"]
for at in range(count):
    kind, item = at % 5, 0 if shared else at // 5
    out.append({0: f"    std::optional<Item{item}> find{at}(long long id);",
                1: f"    jumper::Response place{at}(Item{item} item);",
                2: f"    std::vector<Item{item}> search{at}(jumper::Query<Search{item}> search);",
                3: f"    void remove{at}(long long id, const std::string& tag);",
                4: f"    jumper::Task<Item{item}> later{at}(long long id);"}[kind])
out += ["};", "void api(jumper::Registry& app) {", "    app.add<Api>();"]
if count:
    out.append("    jumper::routes(app, [](jumper::Routes<Api>& r) {")
    for at in range(count):
        kind = at % 5
        out.append({0: f'        r.route<"GET /items{at}/{{id}}">(&Api::find{at});',
                    1: f'        r.route<"POST /items{at}">(&Api::place{at});',
                    2: f'        r.route<"GET /items{at}">(&Api::search{at});',
                    3: f'        r.route<"DELETE /items{at}/{{id}}/tags/{{tag}}">(&Api::remove{at});',
                    4: f'        r.route<"GET /later{at}/{{id}}">(&Api::later{at});'}[kind])
    out.append("    });")
out.append("}")
open(target, "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
