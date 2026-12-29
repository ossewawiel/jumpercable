#include "token_check.hpp"

#include <memory>
#include <string>
#include <utility>

#include <userver/crypto/exception.hpp>
#include <userver/crypto/jwt.hpp>
#include <userver/crypto/verifiers.hpp>
#include <userver/fs/blocking/read.hpp>
#include <userver/http/common_headers.hpp>
#include <userver/logging/log.hpp>

namespace fruits {

namespace {

namespace auth = userver::server::handlers::auth;

class TokenCheck final : public auth::AuthCheckerBase {
public:
    explicit TokenCheck(const auth::HandlerAuthConfig& config)
        : verifier_(userver::fs::blocking::ReadFileContents(config["public-key-file"].As<std::string>())),
          options_{.issuer = config["issuer"].As<std::string>(),
                   .audiences = {config["audience"].As<std::string>()}} {}

    auth::AuthCheckResult CheckAuth(const userver::server::http::HttpRequest& request,
                                    userver::server::request::RequestContext&) const override {
        constexpr std::string_view kScheme = "Bearer ";
        const std::string_view header = request.GetHeader(userver::http::headers::kAuthorization);
        if (!header.starts_with(kScheme))
            return Refuse(request, "no bearer token");
        try {
            userver::crypto::jwt::Verify(header.substr(kScheme.size()), verifier_, options_);
        } catch (const userver::crypto::VerificationError& error) {
            LOG_WARNING() << "token refused: " << error;
            return Refuse(request, "invalid token");
        }
        return {};
    }

    bool SupportsUserAuth() const noexcept override { return true; }

private:
    static auth::AuthCheckResult Refuse(const userver::server::http::HttpRequest& request,
                                        std::string reason) {
        request.GetHttpResponse().SetHeader(userver::http::headers::kWWWAuthenticate, "Bearer");
        return {.status = auth::AuthCheckResult::Status::kInvalidToken,
                .reason = std::move(reason),
                .code = userver::server::handlers::HandlerErrorCode::kUnauthorized};
    }

    const userver::crypto::VerifierRs256 verifier_;
    const userver::crypto::jwt::VerificationOptions options_;
};

} // namespace

auth::AuthCheckerBasePtr TokenCheckFactory::MakeAuthChecker(const auth::HandlerAuthConfig& config) const {
    return std::make_shared<TokenCheck>(config);
}

} // namespace fruits
