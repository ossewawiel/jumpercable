// What a field does with a moment that its type cannot hold exactly (D-83). The rule is in <jumper/base/describe.hpp>:
// digits below a microsecond that the type cannot hold are cut off, toward the past, and everything else is refused.
// Every compiler of the build checks these lines, so a change of the rule stops the build here.
#include <jumper/base/describe.hpp>

#include <chrono>
#include <cstdint>
#include <optional>

namespace {

using jumper::detail::moment_parts;

// The count of a field that counts 1 / `in_a_second` seconds, or nothing when the field refuses the moment.
constexpr std::optional<std::int64_t> count_of(std::int64_t in_a_second, moment_parts at) {
    std::int64_t count = 0;
    return jumper::detail::moment_count(at, in_a_second, count) ? std::optional{count} : std::nullopt;
}
constexpr std::int64_t seconds = 1, milliseconds = 1'000, microseconds = 1'000'000, of_visual_studio = 10'000'000, nanoseconds = 1'000'000'000;
constexpr std::int64_t first = INT64_MIN, last = INT64_MAX;

// A type that holds every digit keeps every digit.
static_assert(count_of(nanoseconds, {30, 123'456'789}) == 30'123'456'789);
// Nine digits, as Java and GCC write them: cut off where the type cannot hold them, and never refused for them.
static_assert(count_of(of_visual_studio, {30, 123'456'789}) == 301'234'567);
static_assert(count_of(microseconds, {30, 123'456'789}) == 30'123'456);
static_assert(count_of(microseconds, {30, 999'999'999}) == 30'999'999); // Cut off, and not rounded to the next second.
// A coarser type: what is below a microsecond is cut off, and a microsecond or more that it cannot hold is refused.
static_assert(count_of(milliseconds, {30, 250'000'000}) == 30'250);
static_assert(count_of(milliseconds, {30, 250'000'999}) == 30'250);
static_assert(!count_of(milliseconds, {30, 250'001'000}));
static_assert(!count_of(milliseconds, {30, 250'500'000}));
static_assert(count_of(seconds, {30, 0}) == 30);
static_assert(count_of(seconds, {30, 999}) == 30);
static_assert(!count_of(seconds, {30, 1'000}));
static_assert(!count_of(seconds, {30, 500'000'000})); // Half a second for a field in whole seconds.

// Before 1970 the cut goes toward the past too. One nanosecond before 1970 is the second -1 and 999,999,999 nanoseconds.
static_assert(count_of(nanoseconds, {-1, 999'999'999}) == -1);
static_assert(count_of(of_visual_studio, {-1, 999'999'999}) == -1);
static_assert(count_of(microseconds, {-1, 999'999'999}) == -1);
static_assert(count_of(microseconds, {-1, 999'998'999}) == -2);
static_assert(count_of(milliseconds, {-1, 999'000'999}) == -1);
static_assert(!count_of(milliseconds, {-1, 999'999'999}));
static_assert(count_of(seconds, {-1, 999}) == -1);
static_assert(!count_of(seconds, {-1, 999'999'999}));

// The two ends of each type. The last tick is held, also with digits behind it that are cut off. One tick more is
// refused, and one tick before the first is refused: no cut moves a moment out of the range, and nothing overflows.
static_assert(count_of(nanoseconds, {9'223'372'036, 854'775'807}) == last);
static_assert(!count_of(nanoseconds, {9'223'372'036, 854'775'808}));
static_assert(count_of(nanoseconds, {-9'223'372'037, 145'224'192}) == first);
static_assert(!count_of(nanoseconds, {-9'223'372'037, 145'224'191}));

static_assert(count_of(of_visual_studio, {922'337'203'685, 477'580'700}) == last);
static_assert(count_of(of_visual_studio, {922'337'203'685, 477'580'799}) == last);
static_assert(!count_of(of_visual_studio, {922'337'203'685, 477'580'800}));
static_assert(count_of(of_visual_studio, {-922'337'203'686, 522'419'200}) == first);
static_assert(!count_of(of_visual_studio, {-922'337'203'686, 522'419'199}));

static_assert(count_of(microseconds, {9'223'372'036'854, 775'807'000}) == last);
static_assert(count_of(microseconds, {9'223'372'036'854, 775'807'999}) == last);
static_assert(!count_of(microseconds, {9'223'372'036'854, 775'808'000}));
static_assert(count_of(microseconds, {-9'223'372'036'855, 224'192'000}) == first);
static_assert(!count_of(microseconds, {-9'223'372'036'855, 224'191'999}));

static_assert(count_of(milliseconds, {9'223'372'036'854'775, 807'000'999}) == last);
static_assert(!count_of(milliseconds, {9'223'372'036'854'775, 808'000'000}));
static_assert(count_of(milliseconds, {-9'223'372'036'854'776, 192'000'000}) == first);
static_assert(!count_of(milliseconds, {-9'223'372'036'854'776, 191'000'000}));

static_assert(count_of(seconds, {last, 999}) == last);
static_assert(count_of(seconds, {first, 0}) == first);
static_assert(!count_of(microseconds, {last, 0}));
static_assert(!count_of(microseconds, {first, 0}));
static_assert(!count_of(nanoseconds, {last, 999'999'999}));
static_assert(!count_of(nanoseconds, {first, 0}));

// Parts that are no moment are refused: the nanoseconds go from 0 to 999,999,999.
static_assert(!count_of(nanoseconds, {0, -1}));
static_assert(!count_of(nanoseconds, {0, 1'000'000'000}));

// What <jumper/base/describe.hpp> says of the three standard libraries. With GCC's, the last moment of
// std::chrono::system_clock::time_point is in the year 2262, and the year 9999 does not fit.
#if defined(__GLIBCXX__)
static_assert(std::chrono::system_clock::period::den == nanoseconds);
#elif defined(_LIBCPP_VERSION)
static_assert(std::chrono::system_clock::period::den == microseconds);
#elif defined(_MSVC_STL_VERSION)
static_assert(std::chrono::system_clock::period::den == of_visual_studio);
#endif
constexpr std::int64_t end_of_9999 = 253'402'300'799; // 9999-12-31T23:59:59Z, in seconds since 1970.
static_assert(std::chrono::sys_seconds{std::chrono::sys_days{std::chrono::year{9999} / 12 / 31}}.time_since_epoch().count() + 86'399 == end_of_9999);
static_assert(!count_of(nanoseconds, {end_of_9999, 0}));
static_assert(count_of(of_visual_studio, {end_of_9999, 0}) && count_of(microseconds, {end_of_9999, 0}) && count_of(seconds, {end_of_9999, 0}));
static_assert(std::chrono::year_month_day{std::chrono::floor<std::chrono::days>(std::chrono::sys_time<std::chrono::nanoseconds>::max())}.year() == std::chrono::year{2262});

} // namespace

int a_moment_in_a_field_is_checked() { return 0; }
