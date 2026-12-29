// jumper-base: everything of the module in one include (AG-05).
//
//   jumper::Error, jumper::Fault, jumper::Code     what the framework throws and reports     error.hpp
//   jumper::Result<T, E>                           a returned outcome, when the caller decides   result.hpp
//   jumper::fields, jumper::field, jumper::skip    the field list beside a struct             describe.hpp
//   jumper::version()                              the version of the linked library          version.hpp
//   jumper::Context, jumper::Identity, jumper::Trace   who asks, the trace, the time limit, the cancellation   context.hpp
//   jumper::Clock, jumper::TestClock               the time of day, and a clock that a test moves   clock.hpp
#pragma once

#include <jumper/base/clock.hpp>
#include <jumper/base/context.hpp>
#include <jumper/base/describe.hpp>
#include <jumper/base/error.hpp>
#include <jumper/base/result.hpp>
#include <jumper/base/type.hpp>
#include <jumper/base/version.hpp>
