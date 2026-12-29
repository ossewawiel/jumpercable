#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>
namespace d {
struct any { template<class T> operator T() const; };
template<class T, std::size_t... I> constexpr bool init(std::index_sequence<I...>) { return requires { T{ (void(I), any{})... }; }; }
// Largest number of initialisers an aggregate accepts. Nested aggregates are taken whole, because `any` converts to them.
template<class T, std::size_t N = 24> constexpr std::size_t count() { if constexpr (init<T>(std::make_index_sequence<N>{})) return N; else if constexpr (N == 0) return 0; else return count<T, N - 1>(); }
template<class S, class M> struct field { std::string_view name; M S::* ptr; std::string_view text; };
template<class S, class M> constexpr field<S, M> f(std::string_view n, M S::* p, std::string_view t = {}) { return {n, p, t}; }
template<class S, class... F> constexpr auto fields(F... x) {
    static_assert(std::is_aggregate_v<S>, "jc: only a plain struct can be described");
    static_assert(sizeof...(F) == count<S>(), "jc: the field list and the struct differ in length. List every field, or mark it as skipped");
    return std::tuple<F...>{x...};
}
}
