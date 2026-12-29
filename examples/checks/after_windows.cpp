// A program for Windows may include <windows.h> before our headers, and without WIN32_LEAN_AND_MEAN. That header makes
// macros of everyday words: `small`, `near`, `far`, `min`, `max`, `interface`, `IN`, `OUT`, `ERROR`. A name in a public
// header that is one of those words stops the user's build, in our line. This file includes every public header of
// every module after <windows.h>, so such a name stops our build first. It is built on Windows only.
#include <windows.h>

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/base/base.hpp>
#include <jumper/base/clock.hpp>
#include <jumper/base/context.hpp>
#include <jumper/base/describe.hpp>
#include <jumper/base/error.hpp>
#include <jumper/base/result.hpp>
#include <jumper/base/type.hpp>
#include <jumper/base/version.hpp>
#include <jumper/config/config.hpp>
#include <jumper/container/container.hpp>
#include <jumper/http/http.hpp>
#include <jumper/json/json.hpp>
#include <jumper/jumper.hpp>
#include <jumper/log/log.hpp>
#include <jumper/migrate/migrate.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>
#include <jumper/web/web.hpp>

int headers_build_after_windows() { return 0; }
