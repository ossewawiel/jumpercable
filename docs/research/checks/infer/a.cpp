// constructor inference without reflection (Boost.DI style), C++20
#include <concepts>
#include <cstdio>
#include <tuple>
#include <type_traits>
#include <utility>
template<class Ctx, class Self> struct resolver { Ctx* c;
  template<class T> requires (!std::same_as<std::remove_cv_t<T>, Self>) operator T&() const { 
    static_assert(Ctx::template has<std::remove_cv_t<T>>, "fw: dependency T of component Self is not in this context");
    return c->template get<std::remove_cv_t<T>>(); } };
template<class X, std::size_t> using rep = X;
template<class C, class R, std::size_t N=0> consteval std::size_t arity(){
  if constexpr ([]<std::size_t... I>(std::index_sequence<I...>){ return std::is_constructible_v<C, rep<R,I>...>; }(std::make_index_sequence<N>{})) return N;
  else { static_assert(N<12, "fw: no usable constructor found (up to 12 references)"); return arity<C,R,N+1>(); } }
template<class... Cs> struct context { std::tuple<Cs*...> p{};
  template<class T> static constexpr bool has = (std::is_same_v<T,Cs>||...);
  template<class T> T& get(){ return *std::get<T*>(p); }
  template<class C> void build(){ using R=resolver<context,C>; [&]<std::size_t... I>(std::index_sequence<I...>){ std::get<C*>(p)=new C(rep<R,I>{this}...); }(std::make_index_sequence<arity<C,R>()>{}); }
  context(){ (build<Cs>(),...); } };
struct Clock{ int now=42; }; struct Repo{ Clock& c; explicit Repo(Clock& c):c(c){} }; struct Ctl{ Repo& r; const Clock& c; Ctl(Repo& r,const Clock& c):r(r),c(c){} };
int main(){
#ifdef BREAK
 context<Repo,Ctl> x;
#else
 context<Clock,Repo,Ctl> x;
#endif
 std::printf("%d\n", x.get<Ctl>().r.c.now+x.get<Ctl>().c.now); }
