// The classes. They do not know the framework.
#pragma once
struct Store { virtual ~Store() = default; };
struct Mailer { virtual ~Mailer() = default; };
struct Pool {};
struct Metrics {};
struct Server {};
struct SqlStore : Store { explicit SqlStore(Pool&) {} };
struct NetStore : Store {};
struct FileStore : Store {};
struct MemoryStore : Store {};
struct SmtpMailer : Mailer {};
struct Timing { Timing(Server&, Metrics&) {} };
struct MetricsPage { MetricsPage(Server&, Metrics&) {} };
struct StoreCheck { explicit StoreCheck(Store&) {} };
struct Orders { Orders(Store&, Mailer&) {} };
