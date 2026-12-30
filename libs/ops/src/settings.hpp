// The settings of the management endpoints. For the library's own sources only.
#pragma once

#include <jumper/base/describe.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace jumper::detail {

struct exposure_settings { // management.endpoints.web.exposure
    std::vector<std::string> include{"health"};
};
constexpr auto describe(type<exposure_settings>) { return fields(field<&exposure_settings::include>("The endpoints that have a route.")); }

struct health_settings { // management.endpoint.health
    struct members {
        std::vector<std::string> include{"readinessState"};
    };
    struct groups {
        members readiness;
    };
    std::string show_details = "never";
    groups group;
};
constexpr auto describe(type<health_settings::members>) { return fields(field<&health_settings::members::include>("What readiness follows: readinessState, and names of checks.")); }
constexpr auto describe(type<health_settings::groups>) { return fields(field<&health_settings::groups::readiness>()); }
constexpr auto describe(type<health_settings>) {
    return fields(field<&health_settings::show_details>("never or always."), field<&health_settings::group>());
}

struct check_settings { // jumper.health
    std::chrono::milliseconds timeout{2000}, cache{1000}, max_age{30000};
};
constexpr auto describe(type<check_settings>) {
    using namespace std::chrono_literals;
    return fields(field<&check_settings::timeout>("The time for one run of a health check.", at_least(1ms)),
                  field<&check_settings::cache>("How long an answer is used again.", at_least(0ms)),
                  field<&check_settings::max_age>("How long the last answer counts while no thread is free.", at_least(0ms)));
}

struct other_port { // management.server: 0.1 has one port, and says so.
    std::optional<std::string> port, address;
};
constexpr auto describe(type<other_port>) { return fields(field<&other_port::port>("Not in 0.1."), field<&other_port::address>("Not in 0.1.")); }

struct database_check_settings { // management.health.db. The line of the check in jumper-sql reads it.
    bool enabled = true;
};
constexpr auto describe(type<database_check_settings>) { return fields(field<&database_check_settings::enabled>("The check `db` of jumper-sql.")); }

} // namespace jumper::detail
