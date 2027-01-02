#include "server.hpp"

#include "base/src/text.hpp"

#include <jumper/config/config.hpp>

#include <algorithm>
#include <cstdio>
#include <optional>
#include <utility>

namespace jumper {
namespace detail {
namespace {
using std::chrono::steady_clock;
constexpr std::chrono::milliseconds linger_time{2000}, before_cancel{1000}, before_close{500};

// Its place among `server.max-connections`. It goes with the task of the connection.
struct seat {
    explicit seat(server_state& of) : server(of) {}
    ~seat();
    seat(const seat&) = delete;
    seat& operator=(const seat&) = delete;
    server_state& server;
    std::shared_ptr<listener> wakes;
};
seat::~seat() {
    bool go_on = false;
    {
        const std::lock_guard lock(server.mutex);
        --server.open;
        go_on = std::exchange(server.paused, false);
        server.closed_one.notify_all();
    }
    if (go_on && wakes) wakes->go_on();
}

const std::string& date_of(loop_share& share) {
    using namespace std::chrono;
    const sys_seconds now = floor<seconds>(system_clock::now());
    if (now == share.date_is_from && !share.date.empty()) return share.date;
    static constexpr const char* days_of_week[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static constexpr const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const sys_days day = floor<days>(now);
    const year_month_day date(day);
    const hh_mm_ss time(now - day);
    char text[48];
    std::snprintf(text, sizeof text, "%s, %02u %s %04d %02d:%02d:%02d GMT", days_of_week[weekday(day).c_encoding()], static_cast<unsigned>(date.day()),
                  months[static_cast<unsigned>(date.month()) - 1], static_cast<int>(date.year()), static_cast<int>(time.hours().count()),
                  static_cast<int>(time.minutes().count()), static_cast<int>(time.seconds().count()));
    share.date = text;
    share.date_is_from = now;
    return share.date;
}
} // namespace

// One connection. Only the thread of its loop touches it.
class connection final : public stream_watcher {
public:
    enum class phase : unsigned char { reading, working, answering };
    connection(server_state& server, std::shared_ptr<loop_share> share, std::shared_ptr<stream> line) : server_(server), share_(std::move(share)), line_(std::move(line)) {
        share_->open.insert(this);
    }
    ~connection() {
        share_->open.erase(this);
        line_->watch(nullptr);
        line_->close();
    }
    connection(const connection&) = delete;
    connection& operator=(const connection&) = delete;

    static Task<> serve(std::unique_ptr<seat> place, server_state* server, std::shared_ptr<loop_share> share, std::shared_ptr<stream> line) {
        static_cast<void>(place);
        connection self(*server, std::move(share), std::move(line));
        while (co_await self.one_request()) {}
    }

    // ---- What the stop asks of a connection.
    static void close_without_request(connection& one) {
        if (one.phase_ == phase::reading) one.close();
    }
    static void cancel_request(connection& one) {
        if (one.phase_ == phase::working) ask_to_stop(one.work_);
    }
    static void close_at_once(connection& one) { one.close(); }

    // While the application works on a request.
    void changed() noexcept override {
        if (line_->ended()) {
            gone_ = true;
            ask_to_stop(work_);
            return;
        }
        look_for_the_end();
        if (line_->late() && !out_of_time_) { // Once: later bytes bring it here again.
            line_->no_limit();
            out_of_time_ = true;
            const Context named = context_;
            server_.log.warn("a request took longer than {limit}, and was asked to end {route}", server_.settings.request_timeout, named.name());
            ask_to_stop(work_);
        }
    }

private:
    // While a request is in flight it reads no further than the first byte of a next one. An empty line is none (S1), so
    // behind it the end of the connection can still come.
    void look_for_the_end() {
        const std::string_view next = line_->arrived();
        if (next.empty() || next == "\r" || next == "\r\n") line_->want();
    }
    void close() {
        const std::shared_ptr<stream> line = line_; // The wake may destroy this object.
        line->close();
        line->wake();
    }

    // False: the connection ends.
    Task<bool> one_request() {
        body_share counted(server_.bodies); // Before the reader, so that the body goes first, whatever ends this function.
        request_reader reader({static_cast<std::size_t>(server_.settings.max_http_request_header_size), static_cast<std::size_t>(server_.settings.max_request_body_size)}, &counted);
        phase_ = phase::reading;
        line_->limit(server_.settings.idle_timeout);
        for (bool in_head = false, in_body = false; !reader.done();) {
            if (server_.stopping.load(std::memory_order_relaxed)) co_return false;
            line_->take(reader.feed(line_->arrived()));
            if (reader.done()) break;
            if (reader.take_continue()) {
                std::string_view ask = "HTTP/1.1 100 Continue\r\n\r\n";
                if (line_->send_now(ask) != ask.size()) co_return false; // Nothing else was sent, so there is room, or the client is gone.
            }
            if (reader.head_is_read() && !std::exchange(in_body, true)) line_->limit(server_.settings.body_timeout);
            else if (reader.begun() && !in_body && !std::exchange(in_head, true)) line_->limit(server_.settings.header_timeout);
            if (line_->ended()) co_return false; // Half a request, or none.
            if (line_->late()) {
                if (!reader.begun()) co_return false;
                reader.refuse(408, "The request did not arrive in time.");
                break;
            }
            line_->want();
            co_await line_->change();
        }
        if (reader.refused()) {
            const refusal why = reader.why();
            if (why.is_full) tell_that_it_is_full();
            reader.drop_body();
            counted.give_back();
            Response answer = problem_answer(why.status, why.detail);
            if (why.is_full) answer = answer.with_header("retry-after", "1");
            begin_answer(*answer.state(), reader.instance(), false, reader.is_head());
            if (co_await send_rest()) co_await linger();
            co_return false;
        }

        const std::string instance(reader.instance());
        bool keep = reader.keeps_open();
        std::shared_ptr<request_state> request = reader.take();
        const bool is_head = request->text(request->method) == "HEAD";
        std::optional<Response> answer;
        co_await work_on(std::move(request), &answer); // Nothing here keeps the body while the answer is sent.
        counted.give_back();
        if (gone_) co_return false;
        if (!answer) answer = problem_answer(503); // The work ended without an answer: its time was over, or the server stops.
        keep = keep && !server_.stopping;
        begin_answer(*answer->state(), instance, keep, is_head);
        answer.reset();
        if (!co_await send_rest()) co_return false;
        if (!keep) co_await linger();
        co_return keep;
    }

    void tell_that_it_is_full() {
        const std::size_t held = server_.bodies.held();
        if (const auto refused = server_.refusals.refused(server_.clock.now()))
            server_.log.warn("{code}: the request bodies together are over server.max-total-request-body-size {limit} {held} {refused}", codes::bodies_over_limit.text(),
                             server_.bodies.limit(), held, *refused);
    }

    Task<> work_on(std::shared_ptr<request_state> request, std::optional<Response>* answer) {
        phase_ = phase::working;
        work_ = std::stop_source{};
        out_of_time_ = false;
        const auto over = steady_clock::now() + server_.settings.request_timeout;
        line_->limit(server_.settings.request_timeout);
        auto made = copy_of(Context::current());
        made->stop = work_.get_token();
        made->deadline = over;
        server_.handler.prepare(*request, *made);
        for (request_observer& one : server_.observers) one.begins(*request, *made);
        context_ = Context(std::move(made));
        line_->watch(this);
        look_for_the_end();
        try {
            Task<Response> task = server_.handler.answer(Request(std::move(request)));
            run_under(task.promise(), context_);
            *answer = co_await std::move(task);
        } catch (const Cancelled&) { answer->reset(); }
        line_->watch(nullptr);
        if (line_->ended()) gone_ = true;
        const request_end how = answer->has_value() ? request_end::answered : gone_ ? request_end::client_gone : out_of_time_ ? request_end::out_of_time : request_end::stopped;
        for (request_observer& one : server_.observers) one.ended(context_, how, answer->has_value() ? (*answer)->status() : 0);
        ask_to_stop(work_); // A context that somebody kept is over now.
        context_ = Context{};
    }

    // Writes the answer into `out_`, and sends what the system takes at once.
    void begin_answer(const response_state& answer, std::string_view instance, bool keep, bool is_head) {
        phase_ = phase::answering;
        line_->limit(server_.settings.answer_timeout);
        std::string problem;
        if (answer.problem) problem = write_problem(*answer.problem, instance);
        const std::string_view body = answer.problem ? std::string_view(problem) : std::string_view(answer.body);
        const bool has_no_body = answer.status == 204 || answer.status == 205 || answer.status == 304;
        out_.clear();
        sent_ = 0;
        out_.reserve(256 + body.size());
        out_ += "HTTP/1.1 ";
        append_number(out_, std::int64_t{answer.status});
        out_ += ' ';
        out_ += reason_of(answer.status);
        out_ += "\r\n";
        bool has_date = false;
        for (const auto& [name, value] : answer.headers) {
            has_date = has_date || name == "date";
            out_ += name;
            out_ += ": ";
            out_ += value;
            out_ += "\r\n";
        }
        if (answer.status != 204) {
            out_ += "content-length: ";
            append_number(out_, std::uint64_t{answer.status == 205 ? 0 : body.size()});
            out_ += "\r\n";
        }
        if (!has_date) {
            out_ += "date: ";
            out_ += date_of(*share_);
            out_ += "\r\n";
        }
        if (!keep) out_ += "connection: close\r\n";
        out_ += "\r\n";
        if (!has_no_body && !is_head) out_ += body;
        sent_ = line_->send_now(out_);
    }
    // False: the client is gone, or reads too slowly.
    Task<bool> send_rest() {
        while (sent_ < out_.size()) {
            if (line_->ended() || line_->late()) co_return false;
            line_->want_room();
            co_await line_->change();
            sent_ += line_->send_now(std::string_view(out_).substr(sent_));
        }
        if (out_.capacity() > 16384) out_ = std::string{}; // An idle connection keeps no large answer.
        co_return true;
    }
    // Closes the sending side, and drops what still arrives, so that no reset destroys the answer on its way (D-64).
    Task<> linger() {
        line_->end_sending();
        line_->limit(linger_time);
        while (!line_->ended() && !line_->late()) {
            line_->take(line_->arrived().size());
            line_->want();
            co_await line_->change();
        }
    }

    server_state& server_;
    const std::shared_ptr<loop_share> share_;
    const std::shared_ptr<stream> line_;
    phase phase_ = phase::reading;
    bool gone_ = false, out_of_time_ = false;
    std::stop_source work_{std::nostopstate};
    Context context_; // Of the request that runs.
    std::string out_;
    std::size_t sent_ = 0;
};

namespace {
// A body of the size that L2 allows must fit in a server that holds no other one.
std::vector<Fault> server_faults(const server_settings& wanted) {
    if (wanted.max_total_request_body_size >= wanted.max_request_body_size) return {};
    const std::string total = std::to_string(wanted.max_total_request_body_size), one = std::to_string(wanted.max_request_body_size);
    const std::string reason = "server.max-total-request-body-size is " + total + " bytes, and server.max-request-body-size is " + one + " bytes: no body of that size would ever fit.";
    return {{codes::broken_rule, reason, "set server.max-total-request-body-size to " + one + "B or more, or make server.max-request-body-size smaller.", {},
             {{"key", "server.max-total-request-body-size", {}}, {"value", total, {}}, {"rule", "at_least(" + one + ")", {}}}}};
}
} // namespace

server_state::server_state(const server_settings& wanted, EventLoops& loops, request_handler& behind, All<request_observer> all, Logs& logs, Clock& time)
    : settings(wanted), engine(loops.state()), handler(behind), observers(all), log(logs.logger("jumper.http")), clock(time),
      bodies(static_cast<std::size_t>(wanted.max_total_request_body_size)),
      shortest(std::min({wanted.header_timeout, wanted.body_timeout, wanted.request_timeout, wanted.idle_timeout, wanted.answer_timeout})), connections_(loops) {
    for (const std::unique_ptr<loop>& one : engine.loops) shares_.push_back(std::make_shared<loop_share>(*one));
}

void server_state::start() {
    stopping = false;
    listener_ = std::make_shared<listener>(
        *engine.loops.front(), log, [this]() -> loop& { return engine.pick(); }, [this](loop& home, asio::ip::tcp::socket socket) { return accepted(home, std::move(socket)); });
    try {
        listener_->open(settings.address, static_cast<unsigned short>(settings.port));
    } catch (const std::system_error& failed) {
        const std::string where = std::to_string(settings.port), said = failed.code().message();
        throw Error(codes::cannot_listen, "the server cannot listen on port " + where + ": " + said,
                    {{codes::cannot_listen, "the server cannot listen on port " + where + ".", "stop the program that has it, or set server.port.", {},
                      {{"address", settings.address, {}}, {"port", where, {}}, {"said", said, {}}}}});
    }
    port = listener_->port();
    listener_->start();
    log.info("listening on port {port}", port.load());
}

bool server_state::accepted(loop& home, asio::ip::tcp::socket socket) {
    bool more = true;
    {
        const std::lock_guard lock(mutex);
        more = ++open < settings.max_connections;
        paused = !more;
    }
    auto place = std::make_unique<seat>(*this);
    place->wakes = listener_;
    const auto share = std::find_if(shares_.begin(), shares_.end(), [&home](const auto& one) { return &one->home == &home; });
    auto line = std::make_shared<stream>(home, std::move(socket), shortest);
    start_in(connections_, connection::serve(std::move(place), this, *share, std::move(line)), home);
    return more;
}

void server_state::on_each_loop(void (*what)(connection& one)) {
    for (const std::shared_ptr<loop_share>& share : shares_) {
        asio::post(share->home.io, [share, what] { // The share, and not the server: a loop that is held up runs this late.
            const std::vector<connection*> all(share->open.begin(), share->open.end());
            for (connection* const one : all)
                if (share->open.contains(one)) what(*one);
        });
    }
}
void server_state::wait_until_empty(steady_clock::time_point until) {
    std::unique_lock lock(mutex);
    closed_one.wait_until(lock, until, [this] { return open == 0; });
}

void server_state::stop(std::chrono::milliseconds limit) {
    const auto ends = steady_clock::now() + limit;
    stopping = true;
    port = 0;
    if (listener_) listener_->close();
    on_each_loop(&connection::close_without_request);
    wait_until_empty(ends - before_cancel);
    on_each_loop(&connection::cancel_request);
    wait_until_empty(ends - before_close);
    on_each_loop(&connection::close_at_once);
    connections_.stop();
}

void server_parts(StarterRegistry& starter) {
    starter.settings<server_settings>("server");
    starter.check(deps<server_settings>{}, [](const server_settings& wanted) { return server_faults(wanted); });
    starter.add<server_state>(deps<server_settings, EventLoops, request_handler, All<request_observer>, Logs, Clock>{}).phase(Phase::serving).on_start(&server_state::start).on_stop(&server_state::stop);
    starter.add<HttpServer>(deps<server_state>{}).phase(Phase::serving);
}

} // namespace detail

int HttpServer::port() const noexcept { return state_->port; }

} // namespace jumper
