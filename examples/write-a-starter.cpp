// Task: write a starter (CTR-08, APP-05, APP-06, D-15, AG-08).
//
// A starter adds one capability with defaults. The application names it in main, so a reader sees it and the linker
// cannot drop it. Its default steps aside when the user adds a component of the same type, and its conditions see every
// module, whatever the order of the list.
#include "shop/shop.hpp"

#include <jumper/jumper.hpp>

#include <string>

// ---- The starter. In a real one, this part is the header and the source of a library "shop-starter-mail".

struct MailSettings {
    std::string host = "localhost";
    int port = 25;
};
constexpr auto describe(jumper::type<MailSettings>) {
    using namespace jumper;
    return fields(field<&MailSettings::host>("The mail server.", not_blank), field<&MailSettings::port>("Its port.", at_least(1), at_most(65535)));
}

class SmtpMailer : public shop::Mailer {
public:
    explicit SmtpMailer(const MailSettings& settings);
    void send(const std::string& to, const std::string& text) override;
};

class OrderMails { // Only useful where there is a Store.
public:
    OrderMails(shop::Store& store, shop::Mailer& mailer);
};

void mail_parts(jumper::StarterRegistry& starter) {
    starter.when(jumper::property("mail.enabled").or_unset());                // on, until somebody sets mail.enabled=false
    starter.settings<MailSettings>("mail");
    starter.add_default<shop::Mailer, SmtpMailer>(jumper::deps<MailSettings>{}); // steps aside for the user's own Mailer
    starter.add<OrderMails>(jumper::deps<shop::Store, shop::Mailer>{}).when(jumper::present<shop::Store>());
}
inline constexpr jumper::Starter mail{"mail", mail_parts};

// ---- The application.

class TestMailer : public shop::Mailer {
public:
    void send(const std::string& to, const std::string& text) override;
};

void shop_parts(jumper::Registry& app) {
    app.add<shop::MemoryStore>().as<shop::Store>();
    app.add<TestMailer>().as<shop::Mailer>().when(jumper::profile("test")); // with the profile "test", SmtpMailer is not built
}

// Without the profile "test", TestMailer is not there at all, and the default of the starter stays.
// "shop --jumper-conditions" prints why each part of a starter is on or off, as JSON. With the profile "test" it says that the
// default Mailer of the starter "mail" stepped aside for TestMailer, and it names the line above.
// "mail.enabled" is a known key, because the condition of the starter names it. It needs no field in MailSettings.
int main(int argc, char** argv) { return jumper::run(argc, argv, mail, shop_parts); }
