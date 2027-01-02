// Task: leave a field out of JSON when it is empty (WEB-04, D-89). The common case, a failure and a test.
//
// The writer writes every field of a list: an empty std::optional as `null`, an empty text as `""`, an empty list as
// `[]`. An API that leaves such a member out marks the field `omit_empty`. On a text or a list Jackson calls this
// `NON_EMPTY`, and on a std::optional `NON_NULL`. Reading does not look at the mark: a std::optional whose member is
// absent becomes empty, and a text or a list keeps the default of the struct.
#include <jumper/base/base.hpp>
#include <jumper/json/json.hpp>

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

struct Price {
    std::string store;
    long long cents = 0;
};
constexpr auto describe(jumper::type<Price>) { return jumper::fields(jumper::field<&Price::store>(), jumper::field<&Price::cents>()); }

struct Fruit {
    std::string name;
    std::optional<std::string> description;
    std::vector<Price> prices;
    std::string origin;
};
constexpr auto describe(jumper::type<Fruit>) {
    using namespace jumper;
    return fields(field<&Fruit::name>(not_blank), field<&Fruit::description>(omit_empty), field<&Fruit::prices>(omit_empty),
                  field<&Fruit::origin>(omit_empty));
}

// 1. The common case. Only a field that holds something is written, so one struct serves every form of a fruit:
//     {"name":"apple"}
//     {"name":"pear","description":"green","prices":[{"store":"north","cents":0}],"origin":"NL"}
// The mark looks at its own field and no deeper: `cents` has no mark, and a number is always written, also a 0.
std::string bare() { return jumper::to_json(Fruit{"apple", {}, {}, {}}); }
std::string whole() { return jumper::to_json(Fruit{"pear", "green", {{"north", 0}}, "NL"}); }

// A std::optional that holds an empty text holds something, and is written:
//     {"name":"fig","description":""}
std::string with_an_empty_description() { return jumper::to_json(Fruit{"fig", "", {}, {}}); }

// 2. A failure: a field that does not come back as it was. The default of `tags` is not empty. An empty list of tags is
// left out, the reader finds no member, and the field keeps its default: the basket comes back with the tag "new".
// So a field with this mark has an empty default.
struct Basket {
    std::string owner;
    std::vector<std::string> tags{"new"};
};
constexpr auto describe(jumper::type<Basket>) {
    return jumper::fields(jumper::field<&Basket::owner>(), jumper::field<&Basket::tags>(jumper::omit_empty));
}
bool an_emptied_list_comes_back_as_its_default() {
    const std::string text = jumper::to_json(Basket{"ann", {}}); // {"owner":"ann"}
    const jumper::Result<Basket> back = jumper::from_json<Basket>(text);
    return back && back->tags.size() == 1;
}

// 3. A test: what is written reads back as the same fruit, because every marked field of `Fruit` has an empty default.
bool a_fruit_reads_back_as_it_was() {
    const Fruit sent{"apple", {}, {}, {}};
    const jumper::Result<Fruit> back = jumper::from_json<Fruit>(jumper::to_json(sent));
    return back && back->name == "apple" && !back->description && back->prices.empty() && back->origin.empty();
}

int main() {
    int failed = 0;
    if (bare() != R"({"name":"apple"})") ++failed, std::puts("an empty field is written");
    if (whole().find("\"cents\":0") == std::string::npos) ++failed, std::puts("a number is left out");
    if (with_an_empty_description() != R"({"name":"fig","description":""})") ++failed, std::puts("a held empty text is left out");
    if (!an_emptied_list_comes_back_as_its_default()) ++failed, std::puts("the default did not come back");
    if (!a_fruit_reads_back_as_it_was()) ++failed, std::puts("a fruit does not read back");
    return failed;
}
