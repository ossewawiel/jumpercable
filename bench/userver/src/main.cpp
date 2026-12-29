#include <cstdlib>
#include <iostream>
#include <string_view>

#include <userver/clients/dns/component.hpp>
#include <userver/components/component.hpp>
#include <userver/components/component_base.hpp>
#include <userver/components/minimal_server_component_list.hpp>
#include <userver/otlp/logs/component.hpp>
#include <userver/server/handlers/auth/auth_checker_factory.hpp>
#include <userver/storages/postgres/component.hpp>
#include <userver/testsuite/testsuite_support.hpp>
#include <userver/tracing/tracer.hpp>
#include <userver/ugrpc/client/client_factory_component.hpp>
#include <userver/ugrpc/client/component_list.hpp>
#include <userver/utils/daemon_run.hpp>
#include <userver/yaml_config/merge_schemas.hpp>

#include "fruit_service.hpp"
#include "handlers.hpp"
#include "token_check.hpp"

namespace {

namespace components = userver::components;

/// Sets the part of the traces to keep from the environment. The dynamic config for it takes no variables.
class TraceSampling final : public components::ComponentBase {
public:
    static constexpr std::string_view kName = "trace-sampling";

    TraceSampling(const components::ComponentConfig& config, const components::ComponentContext& context)
        : ComponentBase(config, context) {
        userver::tracing::SetTraceSamplingProbability(config["rate"].As<double>());
    }

    static userver::yaml_config::Schema GetStaticConfigSchema() {
        return userver::yaml_config::MergeSchemas<ComponentBase>(R"(
type: object
description: trace sampling
additionalProperties: false
properties:
    rate:
        type: number
        description: the part of the traces to keep, from 0 to 1
)");
    }
};

} // namespace

int main(int argc, char* argv[]) {
    // userver stops by itself when the others are missing. For these two it takes a default without a word.
    for (const char* setting : {"DATABASE_POOL_SIZE", "OTEL_SERVICE_NAME"}) {
        if (!std::getenv(setting)) {
            std::cerr << "setting " << setting << " is missing\n";
            return EXIT_FAILURE;
        }
    }
    userver::server::handlers::auth::RegisterAuthCheckerFactory<fruits::TokenCheckFactory>();
    auto list = components::MinimalServerComponentList()
                    .Append<TraceSampling>()
                    .Append<userver::ugrpc::client::ClientFactoryComponent>("grpc-otlp-factory")
                    .AppendComponentList(userver::ugrpc::client::MinimalComponentList())
                    .Append<userver::otlp::LoggerComponent>()
                    .Append<components::TestsuiteSupport>()
                    .Append<userver::clients::dns::Component>()
                    .Append<components::Postgres>("database")
                    .Append<fruits::FruitService>();
    fruits::AppendHandlers(list);
    return userver::utils::DaemonMain(argc, argv, list);
}
