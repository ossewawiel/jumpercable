#include "check.hpp"
#include "container/src/rows.hpp"

#include <jumper/base/describe.hpp>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace jumper;
namespace inner = jumper::detail;

namespace shop {
struct Store {
    virtual ~Store() = default;
};
struct Clock {};
struct SqlStore : Store {
    explicit SqlStore(Clock&) {}
};
struct OtherStore : Store {};
struct Orders {
    explicit Orders(Store&) {}
};
struct Early {
    explicit Early(Orders&) {}
};
struct Everything {
    explicit Everything(All<Store>) {}
};
struct Hen;
struct Egg {
    explicit Egg(Hen&) {}
};
struct Hen {
    explicit Hen(Egg&) {}
};
struct Spare;
struct Limits {
    int most = 1;
};
constexpr auto describe(jumper::type<Limits>) { return fields(field<&Limits::most>()); }
struct Limited {
    explicit Limited(const Limits&) {}
};
} // namespace shop

namespace {

struct result {
    inner::rows list;
    inner::plan plan;
    std::string order(const std::vector<std::size_t>& rows) const {
        std::string out;
        for (const std::size_t row : rows) out += (out.empty() ? "" : " ") + inner::name_of(list.items[row]).substr(6);
        return out;
    }
    std::string faults() const {
        std::string out;
        for (const Fault& fault : plan.faults) out += (out.empty() ? "" : " ") + std::string(fault.code.text());
        return out;
    }
};
result planned(const std::function<void(Registry&)>& module, const std::map<std::string, bool>& holds = {}) {
    result out;
    Registry registry(out.list);
    module(registry);
    out.plan = inner::make_plan(out.list, {}, [&holds](const inner::condition_row& one) { return holds.at(one.text) != one.negated; });
    return out;
}

void the_order_follows_the_needs() {
    // The order of the lines changes nothing.
    const auto one = planned([](Registry& app) {
        app.add<shop::Orders>(deps<shop::Store>{});
        app.add<shop::SqlStore>(deps<shop::Clock>{}).as<shop::Store>();
        app.add<shop::Clock>();
    });
    const auto other = planned([](Registry& app) {
        app.add<shop::Clock>();
        app.add<shop::SqlStore>(deps<shop::Clock>{}).as<shop::Store>();
        app.add<shop::Orders>(deps<shop::Store>{});
    });
    CHECK_EQ(one.faults(), "");
    CHECK_EQ(one.order(one.plan.build_order), "Clock SqlStore Orders");
    CHECK_EQ(other.order(other.plan.build_order), "Clock SqlStore Orders");
}

void a_phase_never_beats_a_need() {
    const auto made = planned([](Registry& app) {
        app.add<shop::Clock>().phase(Phase::serving);
        app.add<shop::OtherStore>().as<shop::Store>().phase(Phase::resources);
        app.add<shop::Orders>(deps<shop::Store>{});
        app.add<shop::Early>(deps<shop::Orders>{}).phase(Phase::infrastructure);
    });
    CHECK_EQ(made.order(made.plan.start_order), "OtherStore Orders Early Clock");
}

void every_fault_at_once() {
    const auto made = planned([](Registry& app) {
        app.add<shop::Orders>(deps<shop::Store>{});
        app.add<shop::OtherStore>().as<shop::Store>();
        app.add<shop::SqlStore>(deps<shop::Clock>{}).as<shop::Store>();
        app.add<shop::Hen>(deps<shop::Egg>{});
        app.add<shop::Egg>(deps<shop::Hen>{});
    });
    CHECK_EQ(made.faults(), "JUMPER-CTR-0002 JUMPER-CTR-0001 JUMPER-CTR-0003");
    CHECK_EQ(made.plan.faults[0].details.size(), 4u);
    CHECK_EQ(made.plan.faults[1].detail("wanted")->value, "shop::Clock");
    CHECK(made.plan.faults[1].detail("wanted_by")->where.starts_with("container_test.cpp:"));
    CHECK_EQ(made.plan.faults[2].details.size(), 2u);
}

void a_tag_chooses() {
    struct chosen {
        explicit chosen(shop::Store&) {}
    };
    const auto made = planned([](Registry& app) {
        app.add<shop::OtherStore>().as<shop::Store>().tag<shop::Spare>();
        app.add<shop::SqlStore>(deps<shop::Clock>{}).as<shop::Store>();
        app.add<shop::Clock>();
        app.add<chosen>(deps<tagged<shop::Spare, shop::Store>>{});
        app.add<shop::Everything>(deps<All<shop::Store>>{});
    });
    CHECK_EQ(made.faults(), "");
    CHECK_EQ(made.plan.needs[3][0].from.size(), 1u);
    CHECK_EQ(made.plan.needs[3][0].from[0].first, 0u);
    CHECK_EQ(made.plan.needs[4][0].from.size(), 2u);
}

void a_condition_keeps_a_component_away() {
    const auto module = [](Registry& app) {
        app.add<shop::OtherStore>().as<shop::Store>().when(property("spare"));
        app.add<shop::SqlStore>(deps<shop::Clock>{}).as<shop::Store>().when(!profile("dev"));
        app.add<shop::Clock>();
        app.add<shop::Orders>(deps<shop::Store>{});
    };
    CHECK_EQ(planned(module, {{"spare", false}, {"dev", false}}).faults(), "");
    CHECK_EQ(planned(module, {{"spare", true}, {"dev", true}}).faults(), "");
    const auto none = planned(module, {{"spare", false}, {"dev", true}});
    CHECK_EQ(none.faults(), "JUMPER-CTR-0001");
    CHECK_EQ(none.plan.faults[0].detail("related")->value, "shop::OtherStore");
}

void starters() {
    static constexpr auto parts = [](StarterRegistry& starter) {
        starter.when(property("on"));
        starter.add<shop::Clock>().when(jumper::starter("other"));
    };
    for (const bool on : {true, false}) {
        for (const bool with_other : {true, false}) {
            inner::rows list;
            list.starters.push_back({"one", {}, {}});
            if (with_other) list.starters.push_back({"other", {}, {}});
            StarterRegistry registry(list, 0);
            parts(registry);
            const inner::plan plan = inner::make_plan(list, {}, [on](const inner::condition_row&) { return on; });
            CHECK_EQ(plan.used[0], on && with_other);
        }
    }
}

void checks_of_starters() {
    inner::rows list;
    for (const char* const name : {"b", "a", "c"}) {
        list.starters.push_back({name, {}, {}});
        StarterRegistry starter(list, list.starters.size() - 1);
        if (name[0] == 'b') starter.settings<shop::Limits>("shop");
        if (name[0] == 'c') starter.when(property("off"));
        starter.check(deps<shop::Limits>{}, [](const shop::Limits&) { return std::vector<Fault>{}; });
        starter.check(deps<shop::Limits>{}, [](const shop::Limits&) { return std::vector<Fault>{}; }).when(property("off"));
        starter.check(deps<shop::Limits>{}, [](const shop::Limits&) { return std::vector<Fault>{}; }).when(!property("off"));
    }
    const inner::plan plan = inner::make_plan(list, {}, [](const inner::condition_row& one) { return one.negated; });
    std::string order;
    for (const inner::plan::check& one : plan.checks) order += std::to_string(one.number) + " ";
    CHECK_EQ(order, "3 5 0 2 ");
    CHECK(plan.checks.front().settings == std::vector<std::size_t>{0});

    list.checks.front().row.image = nullptr; // As a check in a shared library has it.
    const std::vector<Fault> faults = inner::make_plan(list, {}, [](const inner::condition_row& one) { return one.negated; }).faults;
    CHECK(faults.size() == 1 && faults.front().code == codes::shared_library && faults.front().detail("component")->value == "the starter b");
}

void settings() {
    const auto made = planned([](Registry& app) {
        app.settings<shop::Limits>("shop");
        app.add<shop::Limited>(deps<shop::Limits>{});
    });
    CHECK_EQ(made.faults(), "");
    CHECK_EQ(made.list.items[0].settings->prefix, "shop");
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"the_order_follows_the_needs", the_order_follows_the_needs}, {"a_phase_never_beats_a_need", a_phase_never_beats_a_need},
                                   {"every_fault_at_once", every_fault_at_once}, {"a_tag_chooses", a_tag_chooses},
                                   {"a_condition_keeps_a_component_away", a_condition_keeps_a_component_away}, {"starters", starters}, {"checks_of_starters", checks_of_starters}, {"settings", settings}});
}
