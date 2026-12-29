// Task: tell the platform whether the service lives and whether it takes traffic, with a check of your own (OPS-01, APP-02).
//
// The starter `ops` serves the probes with no code:
//
//     GET /actuator/health/liveness     200 {"status":"UP"}     the process works. It never asks another system
//     GET /actuator/health/readiness    200 {"status":"UP"}     send traffic here. 503 during a stop
//     GET /actuator/health              200 {"status":"UP","groups":["liveness","readiness"]}
//
// A health check is one question to one thing that the service needs. It shows in `/actuator/health`. It decides
// about traffic only when the settings say so, because a check in readiness takes every pod out at once:
//
//     management:
//       endpoint:
//         health:
//           show-details: always                    # only where no stranger reaches the port
//           group:
//             readiness:
//               include: readinessState,invoices    # the service is of no use without that folder
//       endpoints:
//         web:
//           exposure:
//             include: health,info
//     info:
//       app:
//         name: shop
//         version: 1.4.2
#include <jumper/jumper.hpp>
#include <jumper/ops/ops.hpp>
#include <jumper/web/web.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

struct InvoiceSettings {
    std::string folder = "invoices";
};
constexpr auto describe(jumper::type<InvoiceSettings>) { return jumper::fields(jumper::field<&InvoiceSettings::folder>("Where the invoices are written.")); }

// Is the folder for the invoices there, and is there room in it?
class InvoiceFolder : public jumper::HealthCheck {
public:
    explicit InvoiceFolder(const InvoiceSettings& settings) : folder_(settings.folder) {}

    std::string_view name() const noexcept override { return "invoices"; }

    jumper::Health check() override {
        std::error_code failed;
        const std::filesystem::space_info space = std::filesystem::space(folder_, failed);
        if (failed) return jumper::Health::down().with("why", "folder"); // a word of the program's own, never the text of the fault
        if (space.available < 10 * 1024 * 1024) return jumper::Health::down().with("why", "full").with("free_bytes", space.available);
        return jumper::Health::up().with("free_bytes", space.available);
    }

private:
    std::string folder_;
};

void invoices(jumper::Registry& app) {
    app.settings<InvoiceSettings>("invoices");
    app.add<InvoiceFolder>(jumper::deps<InvoiceSettings>{}).as<jumper::HealthCheck>(); // without .as<...>() nobody would ask it
}

int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::ops, invoices); }
