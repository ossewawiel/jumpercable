// expect: jumper: this struct has no field list
#include <jumper/container/container.hpp>

struct MailSettings {
    int port = 25;
};

void mail(jumper::Registry& app) {
    app.settings<MailSettings>("mail"); // wrong
}
