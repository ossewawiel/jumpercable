// Task: check the settings of a starter before anything is built (CLI-02, CTR-05, D-88). The common case, a failure and a test.
//
// A rule of a field list looks at one field. A check of a starter says what no single field can say: two settings that
// must fit together, or an address in a form that the starter does not read. It runs when the settings are bound and
// before any component is built, so `--jumper-check` finds its faults with no port and no connection.
#include "shop/shop.hpp"

#include <jumper/jumper.hpp>

#include <cstdio>
#include <string>
#include <vector>

// ---- The starter. In a real one, this part is the header and the source of a library "shop-starter-mail".

struct MailSettings {
    std::string host = "localhost";
    int port = 25;
    std::string username;
    std::string password;
};
constexpr auto describe(jumper::type<MailSettings>) {
    using namespace jumper;
    return fields(field<&MailSettings::host>("The mail server.", not_blank), field<&MailSettings::port>("Its port.", at_least(1), at_most(65535)),
                  field<&MailSettings::username>("Who logs in. Empty: no login."), field<&MailSettings::password>("The password of that user.", secret));
}

inline constexpr jumper::Code mail_settings_refused{"SHOP-MAIL-0001"};

// 1. The check itself: a plain function from the settings to the faults, so a test can call it alone. It names the key,
// says what to set, and never writes a value of a secret field.
std::vector<jumper::Fault> mail_faults(const MailSettings& mail) {
    std::vector<jumper::Fault> faults;
    if (!mail.username.empty() && mail.password.empty())
        faults.push_back({mail_settings_refused, "mail.username is set and mail.password is not", "set mail.password, or leave mail.username out", "", {{"key", "mail.password", ""}}});
    return faults;
}

class SmtpMailer : public shop::Mailer {
public:
    explicit SmtpMailer(const MailSettings& settings);
    void send(const std::string& to, const std::string& text) override;
};

void mail_parts(jumper::StarterRegistry& starter) {
    starter.settings<MailSettings>("mail");
    // The function is a lambda that captures nothing. It takes each listed settings struct as const T&.
    // Only SmtpMailer reads these settings, so the check asks for it. When an application or a test brings a Mailer of
    // its own, the default steps aside and is not present, and the check does not run. The struct is still bound there,
    // and the rules of its field list still hold.
    starter.check(jumper::deps<MailSettings>{}, [](const MailSettings& mail) { return mail_faults(mail); }).when(jumper::present<SmtpMailer>());
    starter.add_default<shop::Mailer, SmtpMailer>(jumper::deps<MailSettings>{});
}
inline constexpr jumper::Starter mail{"mail", mail_parts};

// ---- The application lists the starter: `int main(int argc, char** argv) { return jumper::run(argc, argv, mail, shop_parts); }`

// 2. A failure: what the operator sees. `shop --jumper-check --mail.username=shop` prints the fault and returns 1, and a
// start with that setting stops before SmtpMailer is built:
//     SHOP-MAIL-0001: mail.username is set and mail.password is not
//       fix: set mail.password, or leave mail.username out
//       key=mail.password
// A value that breaks a rule of the field list, such as mail.port=0, comes first for this struct: the report has the
// fault of the field and not this one, and the check runs after the repair. The checks of other structs still run.

// 3. A test: `check()` builds nothing and opens nothing. The check does not run in a test that replaces the default.
// The struct is still bound there, and the rules of its field list still hold.
class QuietMailer : public shop::Mailer {
public:
    void send(const std::string&, const std::string&) override {}
};
void quiet_parts(jumper::Registry& app) { app.add<QuietMailer>().as<shop::Mailer>(); }

bool a_name_without_a_password_is_found() {
    const jumper::Application app{jumper::Config::of({{"mail.username", "shop"}}), mail};
    const std::vector<jumper::Fault> faults = app.check();
    return faults.size() == 1 && faults.front().code == mail_settings_refused && faults.front().detail("key")->value == "mail.password";
}
bool sound_settings_pass() {
    const jumper::Application app{jumper::Config::of({{"mail.username", "shop"}, {"mail.password", "s3cret"}}), mail};
    return app.check().empty() && mail_faults(MailSettings{}).empty();
}

bool a_mailer_of_the_test_is_not_checked() {
    const jumper::Application app{jumper::Config::of({{"mail.username", "shop"}}), mail, quiet_parts};
    return app.check().empty();
}

int main() {
    int failed = 0;
    if (!a_name_without_a_password_is_found()) ++failed, std::puts("a name without a password is not found");
    if (!sound_settings_pass()) ++failed, std::puts("sound settings have a fault");
    if (!a_mailer_of_the_test_is_not_checked()) ++failed, std::puts("the settings of a default that stepped aside are checked");
    return failed;
}
