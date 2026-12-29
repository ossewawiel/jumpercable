#pragma once
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <type_traits>
#include <cstdio>
// ---- vocabulary (structural types, usable as C++26 annotations) ----
namespace fw {
struct component_t { bool operator==(const component_t&) const = default; };
inline constexpr component_t component{};
struct get { char path[64]{}; 
  consteval get(const char* s){ std::size_t i=0; for(;s[i];++i) path[i]=s[i]; } };
template<class C, class M> struct route { std::string_view path; std::string_view name; M C::* fn; };
template<class C, class M> constexpr route<C,M> make_route(std::string_view p, std::string_view n, M C::* f){ return {p,n,f}; }
template<class T> struct meta;               // THE SEAM
}
// ---- one macro surface, three expansions ----
#if defined(FW_REFLECT)
  #define FW_COMPONENT [[=::fw::component]]
  #define FW_GET(p)    [[=::fw::get(p)]]
#elif defined(FW_SCAN)
  #define FW_COMPONENT [[clang::annotate("fw::component")]]
  #define FW_GET(p)    [[clang::annotate("fw::get", p)]]
#else
  #define FW_COMPONENT
  #define FW_GET(p)
#endif
#if defined(FW_REFLECT)
#include <meta>
namespace fw::detail {
consteval std::meta::info pick_ctor(std::meta::info t){
  std::meta::info r{}; int n=0;
  for (auto m: std::meta::members_of(t, std::meta::access_context::unchecked()))
    if (std::meta::is_constructor(m) && !std::meta::is_copy_constructor(m) && !std::meta::is_move_constructor(m) && std::meta::is_user_declared(m)) { r=m; ++n; }
  if (n>1) throw std::meta::exception(u8"component has more than one constructor", t);
  return r;
}
consteval std::meta::info deps_tuple(std::meta::info t){
  std::vector<std::meta::info> v;
  auto c = pick_ctor(t);
  if (c != std::meta::info{}) for (auto p: std::meta::parameters_of(c)) v.push_back(std::meta::type_of(p));
  return std::meta::substitute(^^std::tuple, v);
}
template<class T> consteval auto routed(){ 
  std::vector<std::meta::info> v;
  for (auto m: std::meta::members_of(^^T, std::meta::access_context::unchecked()))
    if (std::meta::is_function(m) && !std::meta::annotations_of_with_type(m, ^^::fw::get).empty()) v.push_back(m);
  return std::define_static_array(v);
}
}
namespace fw {
template<class T> struct meta {
  using deps = [: detail::deps_tuple(^^T) :];
  static constexpr auto routes(){
    static constexpr auto ms = detail::routed<T>();
    return []<std::size_t... I>(std::index_sequence<I...>){
      return std::tuple{ [] {
        static constexpr auto m = ms[I];
        static constexpr auto a = std::meta::extract<::fw::get>(std::meta::annotations_of_with_type(m, ^^::fw::get)[0]);
        using F = typename [: std::meta::type_of(m) :];
        return route<T, F>{ a.path, std::meta::identifier_of(m), &[:m:] };
      }()... };
    }(std::make_index_sequence<ms.size()>{});
  }
};
}
#endif
// ---- container: consumes only fw::meta<T>; compile-time checked graph ----
namespace fw {
template<class T, class... Ts> inline constexpr bool one_of = (std::is_same_v<T,Ts> || ...);
template<class C, class Dep> consteval void missing_dependency() { static_assert(sizeof(C)==0, "fw: component C needs Dep, but Dep is not in this context"); }
template<class... Cs> struct context {
  std::tuple<Cs*...> p{};
  template<class T> T& get(){ return *std::get<T*>(p); }
  template<class C, class... D> void build(std::tuple<D...>*) {
    ([]{ if constexpr(!one_of<std::remove_cvref_t<D>,Cs...>) missing_dependency<C, std::remove_cvref_t<D>>(); }(), ...);
    if constexpr((one_of<std::remove_cvref_t<D>,Cs...> && ...)) std::get<C*>(p) = new C(get<std::remove_cvref_t<D>>()...);
  }
  context(){ (build<Cs>(static_cast<typename meta<Cs>::deps*>(nullptr)), ...); }
};
}
