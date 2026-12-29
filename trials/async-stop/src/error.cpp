// Trial 6. jumper::Error and jumper::Identity, as small as the tests need them.
#include <jumper/base/context.hpp>

#include <utility>

namespace jumper {

struct Error::State {
    Code code;
    std::string reason;
    std::vector<Fault> faults;
    std::string first_line;
};

Error::Error(Code code, std::string reason) : Error(code, std::move(reason), {}) {}
Error::Error(Code code, std::string reason, std::vector<Fault> faults) {
    std::string first_line = std::string(code.text()) + "  " + reason;
    state_ = std::make_shared<const State>(State{code, std::move(reason), std::move(faults), std::move(first_line)});
}
Code Error::code() const noexcept { return state_->code; }
const std::string& Error::reason() const& noexcept { return state_->reason; }
const std::vector<Fault>& Error::faults() const& noexcept { return state_->faults; }
std::string Error::reason() && { return state_->reason; }
std::vector<Fault> Error::faults() && { return state_->faults; }
std::string Error::report() const {
    std::string text = state_->first_line + "\n";
    for (const Fault& fault : state_->faults) {
        text += "  " + std::string(fault.code.text()) + "  " + fault.reason;
        for (const Fault::Detail& detail : fault.details) text += "  " + detail.name + "=" + detail.value;
        text += "\n";
    }
    return text;
}
const char* Error::what() const noexcept { return state_->first_line.c_str(); }

struct Identity::State {
    std::string subject;
};
Identity::Identity(std::string subject) : state_(subject.empty() ? nullptr : std::make_shared<const State>(State{std::move(subject)})) {} // An empty subject is nobody.
const std::string& Identity::subject() const& noexcept {
    static const std::string nobody;
    return state_ ? state_->subject : nobody;
}
std::string Identity::subject() && { return state_ ? state_->subject : std::string{}; }

} // namespace jumper
