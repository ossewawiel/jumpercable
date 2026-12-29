// expect: jumper: this struct has no field list
#include <jumper/config/config.hpp>

struct MailSettings {
    int port = 25;
};

MailSettings read(const jumper::Config& config) {
    return config.bind<MailSettings>("mail"); // wrong
}
