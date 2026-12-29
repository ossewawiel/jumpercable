#pragma once

#include <string_view>

#include <userver/server/handlers/auth/auth_checker_factory.hpp>

namespace fruits {

/// Checks the bearer token of a handler with `auth.types: [bearer]`.
class TokenCheckFactory final : public userver::server::handlers::auth::AuthCheckerFactoryBase {
public:
    static constexpr std::string_view kAuthType = "bearer";

    explicit TokenCheckFactory(const userver::components::ComponentContext&) {}

    userver::server::handlers::auth::AuthCheckerBasePtr
    MakeAuthChecker(const userver::server::handlers::auth::HandlerAuthConfig& config) const override;
};

} // namespace fruits
