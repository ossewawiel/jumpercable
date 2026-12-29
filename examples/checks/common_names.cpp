// A user's file may have globals and macros with everyday names. Our headers must still build with every warning on
// (trial 3, point 7): a local name in a header that hides one of these stops a build that treats warnings as errors.
#if defined(_MSC_VER)
#define min(a, b) (((a) < (b)) ? (a) : (b)) // As <windows.h> defines them. Only Microsoft's standard library is built to live with these.
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif

int names, name, list, count, size, value, values, type, row, rows, at, to, from, one, other, first, rest, next, out, in, made;
int found, kept, again, added, needs, need, fits, is_plain, is_real, object, text, message, level, mark, tag, item, items, key, keys;
int config, settings, state, result, error, code, reason, fix, where, field, fields, entry, entries, rule, rules, bound, check;
int module, modules, starter, starters, parts, condition, conditions, function, event, events, listener, phase, step, logger;
int changed, wanted, tail, start, stop, letter, word, known, listed, repeated, forgotten, filled, each, both, low, high, inside;
int task, tasks, scope, limit, grace, context, work, pool, call, children, child, promise, self, home, owner, ended, failure, by, here;
int within, inner, identity, trace, subject, before, argument, kind, more, all_of_them, continuation, parent, blocked, timer, loop;
int route, routes, handler, request, response, answer, body, query, path, method, status, header, headers, line, part, braces, letters, facts;
int component, marks, place, taken, last, node, nesting, url, title, detail, errors, refused, problem, order;
int held, column, columns, whole, moment, duration, all, statement, sql, db, connection, driver, session, address;
int password, username, affected, after, said, constraint, sqlstate, marker, opened, version, file, location, fitted, numerator, denominator;
int span, spans, telemetry, counter, histogram, unit, sum, point, points, attribute, attributes, took, pointed, health, details, recorded, passing;

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/migrate/migrate.hpp>
#include <jumper/ops/ops.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>
#include <jumper/telemetry/telemetry.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

int common_names_are_used() { return names + count + size + value + first + next + low + high; }
