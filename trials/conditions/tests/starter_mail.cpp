#include "parts.hpp"
#include "starters.hpp"
void starters::mail_parts(jumper::Parts& it) { it.add_default<Mailer, SmtpMailer>().when(jumper::property("mail.host")); }
