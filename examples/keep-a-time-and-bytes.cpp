// Task: keep a moment in time and raw bytes in a struct (DATA-02, WEB-04, CFG-05, D-83).
//
// A field list holds both. So one struct is a row of the database and the JSON of an answer, and no function of your
// own stands between them:
//
//     GET  /receipts/7                             200 {"id":7,"customer":"ann","createdAt":"2026-12-29T10:15:30.250Z","paidAt":null,"seal":"3q2+7w=="}
//     GET  /receipts?since=2026-12-01T00:00:00Z    200 [ ... ]
//     POST /receipts  {"customer":"ann","paidAt":"2026-12-29T12:15:30+02:00","seal":"3q2+7w=="}      201
//     POST /receipts  {"customer":"ann","paidAt":"2026-12-29 12:15","seal":[222,173,190,239]}        400, and it names both fields
//
// A moment in time is a time of the system clock. As text it is in UTC, and it is read with `Z` or with an offset.
// Bytes are a std::vector<std::byte>. As text they are Base64. <jumper/base/describe.hpp> has both forms.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/sql/sql.hpp>
#include <jumper/web/web.hpp>

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// A moment in microseconds. That is what a database holds, so a row reads back as it was written. It is also the same
// type with every compiler, and it reaches the year 9999: std::chrono::system_clock::time_point counts in the unit of
// the compiler, and with GCC it ends in 2262. A sender's digits below a microsecond are cut off, and never refused.
using Moment = std::chrono::sys_time<std::chrono::microseconds>;

// One row of the table `receipt`. `created_at` and `paid_at` are `timestamptz`, and `seal` is `bytea`.
struct Receipt {
    long long id = 0;
    std::string customer;
    Moment created_at;             // a moment in UTC
    std::optional<Moment> paid_at; // null in the row, and `null` in JSON
    std::vector<std::byte> seal;   // raw bytes
};
constexpr auto describe(jumper::type<Receipt>) {
    using namespace jumper;
    return fields(field<&Receipt::id>(), field<&Receipt::customer>(not_blank), field<&Receipt::created_at>(), field<&Receipt::paid_at>(),
                  field<&Receipt::seal>(size(4, 64))); // from 4 to 64 bytes
}

// The body of POST /receipts. The service sets the id and the time of the receipt itself.
struct NewReceipt {
    std::string customer;
    std::optional<Moment> paid_at;
    std::vector<std::byte> seal;
};
constexpr auto describe(jumper::type<NewReceipt>) {
    using namespace jumper;
    return fields(field<&NewReceipt::customer>(not_blank), field<&NewReceipt::paid_at>(), field<&NewReceipt::seal>(size(4, 64)));
}

// The query of GET /receipts. A query reads a moment in time, and no bytes.
struct Period {
    std::optional<Moment> since;
};
constexpr auto describe(jumper::type<Period>) { return jumper::fields(jumper::field<&Period::since>()); }

// Settings read both too. The key is a secret: no fault, no log line and no dump shows it, and JSON writes "******".
struct ReceiptSettings {
    std::chrono::sys_seconds valid_from;  // receipts.valid-from: "2027-01-01T00:00:00Z". This field counts whole seconds.
    std::vector<std::byte> sealing_key;   // receipts.sealing-key, as Base64. In the environment: RECEIPTS_SEALINGKEY
};
constexpr auto describe(jumper::type<ReceiptSettings>) {
    using namespace jumper;
    return fields(field<&ReceiptSettings::valid_from>("From when a receipt counts."),
                  field<&ReceiptSettings::sealing_key>("The key that seals a receipt.", secret, required, not_empty));
}

class Receipts {
public:
    Receipts(jumper::SqlClient& db, jumper::Clock& clock) : db_(db), clock_(clock) {}

    // The row arrives as the struct: each field from the column with its name. An empty optional is the answer 404.
    std::optional<Receipt> find(long long id) {
        return db_.sql("select id, customer, created_at, paid_at, seal from receipt where id = :id").param("id", id).query<Receipt>().optional();
    }

    std::vector<Receipt> search(jumper::Query<Period> period) {
        return db_.sql(jumper::Sql{"select id, customer, created_at, paid_at, seal from receipt"} +
                       jumper::Sql::when(period->since.has_value(), " where created_at >= :since") + " order by id")
            .param("since", period->since)
            .query<Receipt>()
            .list();
    }

    // The fields go to the statement under their names. The clock gives a std::chrono::system_clock::time_point:
    // `floor` makes it a moment in microseconds, with every compiler.
    jumper::Response add(NewReceipt body) {
        const Moment now = std::chrono::floor<std::chrono::microseconds>(clock_.now());
        const Receipt receipt{0, std::move(body.customer), now, body.paid_at, std::move(body.seal)};
        const long long id = db_.sql("insert into receipt (customer, created_at, paid_at, seal) values (:customer, :created_at, :paid_at, :seal) returning id")
                                 .param_source(receipt)
                                 .query<long long>()
                                 .single();
        return jumper::Response{201}.with_header("location", "/receipts/" + std::to_string(id));
    }

private:
    jumper::SqlClient& db_;
    jumper::Clock& clock_;
};

// A service lists this module in `main`, after the starters `async`, `web`, `sql` and the starter of its driver.
void receipts(jumper::Registry& app) {
    app.settings<ReceiptSettings>("receipts");
    app.add<Receipts>(jumper::deps<jumper::SqlClient, jumper::Clock>{});
    jumper::routes(app, [](jumper::Routes<Receipts>& r) {
        r.route<"GET /receipts/{id}">(&Receipts::find);
        r.route<"GET /receipts">(&Receipts::search);
        r.route<"POST /receipts">(&Receipts::add);
    });
}

// A test: what is written, and that it reads back as the same moment and the same bytes.
bool a_receipt_reads_back() {
    using namespace std::chrono;
    const Receipt receipt{7, "ann", sys_days{2026y / December / 29} + 10h + 15min + 30s + 250ms, std::nullopt,
                          {std::byte{0xde}, std::byte{0xad}, std::byte{0xbe}, std::byte{0xef}}};
    const std::string text = jumper::to_json(receipt);
    const jumper::Result<Receipt> back = jumper::from_json<Receipt>(text);
    return text == R"({"id":7,"customer":"ann","createdAt":"2026-12-29T10:15:30.250Z","paidAt":null,"seal":"3q2+7w=="})" && back &&
           back->created_at == receipt.created_at && back->seal == receipt.seal;
}

// A test of a time with nine digits of a second, as Java on Linux sends it: the field keeps six, and nothing is rounded.
bool a_finer_time_is_cut_off() {
    using namespace std::chrono;
    const jumper::Result<NewReceipt> body = jumper::from_json<NewReceipt>(R"({"customer":"ann","paidAt":"2026-12-29T10:15:30.123456789Z","seal":"3q2+7w=="})");
    return body && body->paid_at == sys_days{2026y / December / 29} + 10h + 15min + 30s + 123456us;
}

// A failure: a time that names no moment, and bytes that are no Base64. The reader goes on after the first, so one
// answer names both fields. A fault holds the field and the rule, and never the value that was sent.
bool both_wrong_fields_are_named() {
    const jumper::Result<NewReceipt> body = jumper::from_json<NewReceipt>(R"({"customer":"ann","paidAt":"2026-12-29 12:15","seal":[222,173,190,239]})");
    if (body) return false;
    //     JUMPER-JSON-0002  field `paidAt`, rule `date_time`     a space for the `T`, no seconds, and no `Z` or offset
    //     JUMPER-JSON-0002  field `seal`,   rule `base64`        a list of numbers is no bytes
    const std::vector<jumper::Fault>& faults = body.error().faults();
    return faults.size() == 2 && faults[0].code == jumper::codes::wrong_kind && faults[0].detail("field")->value == "paidAt" &&
           faults[0].detail("rule")->value == "date_time" && faults[1].detail("field")->value == "seal" && faults[1].detail("rule")->value == "base64";
}

// A test of the settings: an offset is read, and the moment is kept in UTC. A secret is never written.
bool settings_hold_both() {
    using namespace std::chrono;
    const jumper::Config config = jumper::Config::of({{"receipts.valid-from", "2027-01-01T02:00:00+02:00"}, {"receipts.sealing-key", "3q2+7w=="}});
    const ReceiptSettings settings = config.bind<ReceiptSettings>("receipts");
    return settings.valid_from == sys_days{2027y / January / 1} && settings.sealing_key.size() == 4 &&
           jumper::to_json(settings) == R"({"validFrom":"2027-01-01T00:00:00Z","sealingKey":"******"})";
}

int main() {
    int failed = 0;
    if (!a_receipt_reads_back()) ++failed, std::puts("a receipt does not read back");
    if (!a_finer_time_is_cut_off()) ++failed, std::puts("a time with nine digits is not cut off to six");
    if (!both_wrong_fields_are_named()) ++failed, std::puts("not every wrong field is named");
    if (!settings_hold_both()) ++failed, std::puts("the settings do not hold a time and bytes");
    return failed;
}
