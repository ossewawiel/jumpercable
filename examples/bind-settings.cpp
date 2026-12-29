// Task: bind settings to a struct (CFG-01 to CFG-07, CFG-10, D-04).
//
// The struct is plain C++ and knows no framework. A field list beside it names every field once, with its description
// and its rules. The compiler refuses a list that forgets a field.
#include <jumper/jumper.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

struct MailSettings {
    std::string host = "localhost";         // mail.host, or the environment variable MAIL_HOST
    int port = 25;                          // mail.port
    std::chrono::seconds timeout{10};       // mail.timeout: "10s", "2m" or "PT10S"
    std::string password;                   // mail.password
    std::optional<std::string> reply_to;    // mail.reply-to: may be absent
    std::vector<std::string> copy_to;       // mail.copy-to: a list, or "a,b" in one value
};

constexpr auto describe(jumper::type<MailSettings>) {
    using namespace jumper;
    using namespace std::chrono_literals;
    return fields(field<&MailSettings::host>("The mail server.", not_blank),
                  field<&MailSettings::port>("Its port.", at_least(1), at_most(65535)),
                  field<&MailSettings::timeout>("How long one send may take.", at_least(1s)),
                  field<&MailSettings::password>("The password of the mail account.", secret, required),
                  field<&MailSettings::reply_to>("Where answers go."),
                  field<&MailSettings::copy_to>("Who gets a copy of every mail."));
}

class Mailer {
public:
    explicit Mailer(const MailSettings& settings) : settings_(settings) {}
    void send(const std::string& to, const std::string& text);

private:
    const MailSettings& settings_; // The settings live as long as the application.
};

void mail(jumper::Registry& app) {
    app.settings<MailSettings>("mail");
    app.add<Mailer>(jumper::deps<MailSettings>{});
}

// With "mail.prot=2525" in a file, the program does not start. It prints, among every other fault in the settings:
//
//     JUMPER-CFG-0001  mail.prot is not a setting of MailSettings (application.yaml:3). Did you mean mail.port?
//
// "shop --jumper-schema" prints the schema as JSON: each key with type, default, description and rules.
int main(int argc, char** argv) { return jumper::run(argc, argv, mail); }
