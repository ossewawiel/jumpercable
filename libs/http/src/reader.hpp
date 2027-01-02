// Reads one HTTP/1.1 request, as it arrives, by the rules S1 to S7 and the limits L1, L2 and L8 of <jumper/http/http.hpp>.
// It has no socket and no clock, so a test feeds it bytes. For the library's own sources only.
#pragma once

#include "bodies.hpp"
#include "message.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace jumper::detail {

struct request_limits {
    std::size_t header = 8192;  // L1
    std::size_t body = 1 << 20; // L2
};
struct refusal {
    int status = 0;
    const char* detail = "";
    bool is_full = false; // L8: the same request may fit a moment later.
};

class request_reader {
public:
    // Each byte of the body is taken from `share` before it is kept. Without a share there is no L8.
    explicit request_reader(request_limits limits, body_share* share = nullptr) noexcept : limits_(limits), share_(share) {}

    // Reads on, and gives how many of the bytes belong to this request. Fewer than all only when `done()`.
    // How the bytes are cut into pieces never changes the result.
    std::size_t feed(std::string_view given);
    bool begun() const noexcept { return begun_; }                 // More than the one empty line before the first line has come.
    bool head_is_read() const noexcept { return part_ > part::lines; }
    bool done() const noexcept { return part_ == part::complete || refused(); }
    bool refused() const noexcept { return refusal_.status != 0; }
    refusal why() const noexcept { return refusal_; }
    void refuse(int status, const char* detail) noexcept { refusal_ = {status, detail, false}; } // Such as 408.
    bool take_continue() noexcept { return std::exchange(continue_, false); }              // True once: the client waits for a `100 Continue`.

    // Afterwards. For a refusal the path as it was sent, or nothing when it was refused itself or never read whole.
    std::string_view instance() const noexcept { return target_is_good_ ? made_->text(made_->raw_path) : std::string_view{}; }
    bool is_head() const noexcept { return made_ && made_->head.starts_with("HEAD "); } // Also when the first line was refused.
    bool keeps_open() const noexcept { return keep_; }
    void drop_body() noexcept { // Of a refused request: its memory goes now, and not after the answer.
        if (made_) std::string().swap(made_->body);
    }
    std::shared_ptr<request_state> take() noexcept { return std::move(made_); }

private:
    enum class part : unsigned char { lines, length, chunk_size, chunk, chunk_end, trailers, complete };
    std::size_t feed_line(std::string_view given, std::string& into);
    void line_ended(std::string& in);
    void first_line(std::string_view line);
    void header_line(std::string_view line, bool keeps);
    void target(std::string_view text);
    void head_ended();
    void refuse_full() noexcept { refusal_ = {503, "", true}; }
    std::size_t feed_size(std::string_view given);
    std::size_t feed_data(std::string_view given);
    std::size_t feed_chunk_end(std::string_view given);
    request_state::piece piece_of(std::string_view of) const noexcept;

    request_limits limits_;
    body_share* share_;
    refusal refusal_;
    part part_ = part::lines;
    bool begun_ = false, skipped_ = false, target_is_good_ = false, old_version_ = false, keep_ = true, continue_ = false;
    bool asked_to_close_ = false, asked_to_keep_ = false, wrong_length_ = false, wrong_expect_ = false, wants_continue_ = false;
    std::uint8_t hosts_ = 0, lengths_ = 0, codings_ = 0; // How many lines, up to two.
    bool host_is_good_ = false, last_is_chunked_ = false, chunked_twice_ = false, other_coding_ = false, too_long_ = false;
    std::uint64_t left_ = 0; // Of the body or of the chunk.
    std::size_t line_begin_ = 0, counted_before_ = 0;
    std::string small_; // A size line, the end of a chunk, or the lines after the last chunk.
    std::shared_ptr<request_state> made_;
};

} // namespace jumper::detail
