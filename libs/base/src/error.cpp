#include <jumper/base/error.hpp>
#include <jumper/base/result.hpp>

#include <utility>

namespace jumper {

struct Error::State {
    Code code;
    std::string reason;
    std::vector<Fault> faults;
    std::string what;
};

Error::Error(Code code, std::string reason) : Error(code, std::move(reason), {}) {}
Error::Error(Code code, std::string reason, std::vector<Fault> faults) {
    std::string what = std::string(code.text()) + " " + reason;
    state_ = std::make_shared<const State>(State{code, std::move(reason), std::move(faults), std::move(what)});
}

Code Error::code() const noexcept { return state_->code; }
const std::string& Error::reason() const& noexcept { return state_->reason; }
std::string Error::reason() && { return state_->reason; }
const std::vector<Fault>& Error::faults() const& noexcept { return state_->faults; }
std::vector<Fault> Error::faults() && { return state_->faults; }
const char* Error::what() const noexcept { return state_->what.c_str(); }

std::string Error::report() const {
    std::string out = state_->what;
    for (const Fault& fault : state_->faults) {
        out += "\n  ";
        out += fault.code.text();
        if (!fault.where.empty()) out += " " + fault.where + ":";
        out += " " + fault.reason;
        if (!fault.fix.empty()) out += "\n    fix: " + fault.fix;
    }
    return out;
}

namespace detail {
void throw_result_without_value() {
    throw Error(codes::result_without_value, "value() was called on a Result that holds an error.");
}
void throw_result_without_error() {
    throw Error(codes::result_without_error, "error() was called on a Result that holds a value.");
}
} // namespace detail

} // namespace jumper
