#include "handlers.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include <boost/algorithm/string/replace.hpp>
#include <schemas/fruits.hpp>
#include <userver/components/component.hpp>
#include <userver/formats/json/serialize.hpp>
#include <userver/formats/json/string_builder.hpp>
#include <userver/formats/serialize/common_containers.hpp>
#include <userver/http/common_headers.hpp>
#include <userver/http/content_type.hpp>
#include <userver/http/parser/http_request_parse_args.hpp>
#include <userver/logging/log.hpp>
#include <userver/server/handlers/http_handler_base.hpp>
#include <userver/storages/postgres/exceptions.hpp>
#include <userver/utils/text_light.hpp>

#include "fruit_service.hpp"

namespace fruits {

namespace {

namespace handlers = userver::server::handlers;
using userver::server::http::HttpRequest;
using userver::server::http::HttpStatus;
using userver::server::request::RequestContext;

class Handler : public handlers::HttpHandlerBase {
public:
    Handler(const userver::components::ComponentConfig& config,
            const userver::components::ComponentContext& context)
        : HttpHandlerBase(config, context), service_(context.FindComponent<FruitService>()) {}

protected:
    template <typename T> static std::string Json(HttpRequest& request, const T& value) {
        request.GetHttpResponse().SetContentType(userver::http::content_type::kApplicationJson);
        userver::formats::json::StringBuilder json;
        WriteToStream(value, json);
        return json.GetString();
    }

    template <typename T> static T Body(const HttpRequest& request) {
        const std::string_view type = request.GetHeader(userver::http::headers::kContentType);
        if (!userver::utils::text::ICaseStartsWith(type, "application/json")) {
            throw handlers::ExceptionWithCode<handlers::HandlerErrorCode::kUnsupportedMediaType>{};
        }
        try {
            return userver::formats::json::FromString(request.RequestBody()).As<T>();
        } catch (const std::exception& error) {
            throw handlers::RequestParseError{handlers::InternalMessage{error.what()}};
        }
    }

    /// userver hands over a path as it came. Its decoder is meant for queries, where a plus is a space. In a
    /// path it is a plus.
    static std::string Name(const HttpRequest& request) {
        const auto& name = request.GetPathArg("name");
        if (name.find('%') == std::string::npos)
            return name;
        try {
            return userver::http::parser::UrlDecode(boost::algorithm::replace_all_copy(name, "+", "%2B"));
        } catch (const std::exception& error) {
            throw handlers::ClientError{handlers::InternalMessage{error.what()}};
        }
    }

    static std::string NotFound(HttpRequest& request) {
        request.SetResponseStatus(HttpStatus::kNotFound);
        return {};
    }

    const FruitService& service_;
};

class GetFruits final : public Handler {
public:
    static constexpr std::string_view kName = "handler-get-fruits";
    using Handler::Handler;

    std::string HandleRequest(HttpRequest& request, RequestContext&) const override {
        return Json(request, service_.GetAllFruits());
    }
};

class GetFruit final : public Handler {
public:
    static constexpr std::string_view kName = "handler-get-fruit";
    using Handler::Handler;

    std::string HandleRequest(HttpRequest& request, RequestContext&) const override {
        const auto fruit = service_.GetFruitByName(Name(request));
        return fruit ? Json(request, *fruit) : NotFound(request);
    }
};

class CreateFruit final : public Handler {
public:
    static constexpr std::string_view kName = "handler-create-fruit";
    using Handler::Handler;

    std::string HandleRequest(HttpRequest& request, RequestContext&) const override {
        auto fruit = Body<NewFruit>(request);
        if (userver::utils::text::Trim(fruit.name).empty())
            throw handlers::ClientError{};
        try {
            return Json(request, service_.CreateFruit(std::move(fruit)));
        } catch (const userver::storages::postgres::UniqueViolation&) {
            throw handlers::ConflictError{};
        }
    }
};

class ReplacePrices final : public Handler {
public:
    static constexpr std::string_view kName = "handler-replace-prices";
    using Handler::Handler;

    std::string HandleRequest(HttpRequest& request, RequestContext&) const override {
        const auto prices = Body<std::vector<NewPrice>>(request);
        try {
            const auto fruit = service_.ReplacePrices(Name(request), prices);
            return fruit ? Json(request, *fruit) : NotFound(request);
        } catch (const userver::storages::postgres::ForeignKeyViolation&) {
            throw handlers::ConflictError{};
        } catch (const userver::storages::postgres::UniqueViolation&) {
            throw handlers::ConflictError{};
        }
    }
};

class Live final : public handlers::HttpHandlerBase {
public:
    static constexpr std::string_view kName = "handler-live";
    using HttpHandlerBase::HttpHandlerBase;

    std::string HandleRequest(HttpRequest&, RequestContext&) const override { return {}; }
};

class Ready final : public Handler {
public:
    static constexpr std::string_view kName = "handler-ready";
    using Handler::Handler;

    std::string HandleRequest(HttpRequest& request, RequestContext&) const override {
        try {
            service_.CheckDatabase();
        } catch (const userver::storages::postgres::Error& error) {
            LOG_WARNING() << "not ready: " << error;
            request.SetResponseStatus(HttpStatus::kServiceUnavailable);
        }
        return {};
    }
};

} // namespace

void AppendHandlers(userver::components::ComponentList& components) {
    components.Append<GetFruits>()
        .Append<GetFruit>()
        .Append<CreateFruit>()
        .Append<ReplacePrices>()
        .Append<Live>()
        .Append<Ready>();
}

} // namespace fruits
